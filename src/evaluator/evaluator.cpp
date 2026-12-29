#include "evaluator/evaluator.h"

#include "runtime/builtin_registry.h"
#include "runtime/environment.h"
#include "runtime/error_message.h"
#include "runtime/import_reader.h"
#include "runtime/path_utils.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_match.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/generator.h"
#include "syntax/ast/literals.h"
#include "syntax/source.h"
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <utility>

using namespace std;

Evaluator::Evaluator(IOContext* ioCtx, ExecutionLimiter* limiter)
    : ioCtx(ioCtx), limiter(limiter) {
    environment = make_shared<Environment>();
    builtins = BuiltinRegistry::build(ioCtx);
}

// 함수·클래스는 자기가 정의된 환경을 shared_ptr로 잡고, 그 환경은 다시 함수를 변수로 잡는다
// (Environment ↔ Function 순환). 참조 카운트만으로는 풀리지 않으므로, 함수가 잡은 환경을 모두
// 기록해 두었다가 소멸자에서 비워 순환을 끊는다. 실행 중에는 회수하지 않는다 (GC 없음).
Evaluator::~Evaluator() {
    environment->store.clear();
    for (auto& weak : capturedEnvs) {
        if (auto env = weak.lock()) env->store.clear();
    }
}

shared_ptr<Environment> Evaluator::captureEnvironment(Environment* env) {
    auto shared = env->shared_from_this();
    if (env == environment.get()) return shared; // 전역 환경은 소멸자에서 따로 비운다
    // 루프 안에서 클로저를 계속 만들어도 목록이 무한히 자라지 않도록 이미 해제된 항목을 가끔 걷어낸다.
    if (capturedEnvs.size() >= capturedEnvsPruneAt) {
        std::erase_if(capturedEnvs, [](const std::weak_ptr<Environment>& w) { return w.expired(); });
        capturedEnvsPruneAt = std::max<size_t>(64, capturedEnvs.size() * 2);
    }
    capturedEnvs.push_back(shared);
    return shared;
}

void Evaluator::checkLimits() {
    if (limiter && limiter->isTimeoutExceededOnSample()) {
        throw RuntimeException("실행 시간 제한을 초과했습니다.", current_line);
    }
}

shared_ptr<Object> Evaluator::Evaluate(shared_ptr<Program> program) {
    return eval(program.get(), environment.get());
}

shared_ptr<Object> Evaluator::eval(Node* node, Environment* environment) {
    // 샌드박스 제한 체크 (시간 초과)
    checkLimits();

    // 재귀 깊이 제한 확인
    if (++recursionDepth > MAX_RECURSION_DEPTH) {
        recursionDepth--;
        throw RuntimeException(kTooManyCallsMessage, current_line);
    }
    // 나갈 때 깊이와 줄 번호를 되돌린다. 함수를 부르고 돌아온 뒤의 오류가 함수 안쪽 줄을 가리키지 않게 한다.
    struct EvalScope {
        int& depth;
        long long& line;
        const long long outerLine;
        ~EvalScope() {
            depth--;
            line = outerLine;
        }
    } scope{recursionDepth, current_line, current_line};

    if (node->line > 0) {
        current_line = node->line;
    }

    // program
    if (auto* program = dynamic_cast<Program*>(node)) {
        // 비소유 shared_ptr: Program은 호출자가 소유하며 eval 호출 동안 유효함
        return evalProgram(shared_ptr<Program>(shared_ptr<Program>{}, program), environment);
    }
    if (auto* statement = dynamic_cast<Statement*>(node)) {
        return evalStatement(statement, environment);
    }
    if (auto* expression = dynamic_cast<Expression*>(node)) {
        return evalExpression(expression, environment);
    }
    throw RuntimeException(node->String() + " 알 수 없는 구문입니다.", current_line);
}

shared_ptr<Object> Evaluator::evalProgram(const shared_ptr<Program>& program, Environment* environment) {
    shared_ptr<Object> result = nullptr;
    for (const auto& statement : program->statements) {
        result = eval(statement.get(), environment);
        if (dynamic_cast<ReturnValue*>(result.get())) {
            return unwrapReturnValue(result);
        }
    }
    return result;
}

shared_ptr<Object> Evaluator::evalBlockStatement(const std::vector<std::shared_ptr<Statement>>& statements, Environment* environment) {
    shared_ptr<Object> result = nullptr;
    for (const auto& statement : statements) {
        result = eval(statement.get(), environment);
        if (result != nullptr) {
            if (dynamic_cast<ReturnValue*>(result.get()) || dynamic_cast<BreakSignal*>(result.get()) || dynamic_cast<ContinueSignal*>(result.get())) {
                return result;
            }
        }
    }
    return result;
}

// name은 부를 수 없는 값일 때 오류 문장에 쓴다.
shared_ptr<Object> Evaluator::applyFunction(
    shared_ptr<Object> function, std::vector<shared_ptr<Object>> arguments, const string& name) {
    if (auto* fn = dynamic_cast<Function*>(function.get())) {
        checkArguments("함수", functionLabel(fn->name), fn->parameterTypes, fn->parameters, fn->parameterOptionals,
            fn->defaultValues, fn->env.get(), fn->source, arguments);

        auto extended_env = extendFunctionEnvironment(fn, arguments);

        return runFunctionBody(fn, extended_env.get());
    }

    if (auto* builtin_object = dynamic_cast<Builtin*>(function.get())) {
        // builtin은 항상 non-null Object를 반환한다 (void 의미는 Null 객체로 표현).
        auto evaluated = callBuiltin(*builtin_object, arguments);
        if (builtin_object->returnType != nullptr) {
            if (typeCheck(builtin_object->returnType.get(), evaluated)) return evaluated;
            throw RuntimeException("함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다.", current_line);
        }
        return evaluated;
    }

    if (function->type == ObjectType::CLASS_DEF) {
        return instantiateClass(function, std::move(arguments));
    }

    throw RuntimeException(notCallableMessage(name, function->type), current_line);
}

// 다른 파일에서 온 코드를 실행하는 동안 오류에 그 파일의 이름이 붙게 한다.
shared_ptr<Object> Evaluator::runInSource(const string& source, const function<shared_ptr<Object>()>& run) {
    struct SourceScope {
        string& current;
        string outer;
        ~SourceScope() {
            current = outer;
        }
    } scope{current_source, std::exchange(current_source, source)};
    try {
        return run();
    } catch (RuntimeException& e) {
        e.setSource(source);
        throw;
    }
}

// 내장 함수의 오류에는 줄 번호가 없으므로 부른 줄을 붙인다.
shared_ptr<Object> Evaluator::callBuiltin(Builtin& builtin, const vector<shared_ptr<Object>>& arguments) {
    try {
        return builtin.function(arguments);
    } catch (const RuntimeException&) {
        throw;
    } catch (const std::exception& e) {
        throw RuntimeException(e, current_line);
    }
}

// 함수와 메서드의 본문을 실행하고 반환 타입을 확인한다.
shared_ptr<Object> Evaluator::runFunctionBody(Function* fn, Environment* environment) {
    auto generator = containsYield(fn->body.get()) ? make_shared<Array>() : nullptr;
    struct YieldScope {
        Array*& active;
        Array* outer;
        YieldScope(Array*& active, Array* inner) : active(active), outer(active) {
            active = inner;
        }
        ~YieldScope() {
            active = outer;
        }
    } yieldScope(activeGenerator, generator.get());

    auto evaluated = runInSource(fn->source, [&] { return eval(fn->body.get(), environment); });
    if (generator) {
        return generator;
    }
    if (fn->returnType == nullptr) {
        // 반환 타입을 쓰지 않은 함수는 '리턴'한 값만 돌려준다. 마지막 문장의 값은 반환값이 아니다.
        return dynamic_cast<ReturnValue*>(evaluated.get()) ? unwrapReturnValue(evaluated) : make_shared<Null>();
    }
    // '리턴'으로 돌려준 값만 반환값이다. 끝까지 내려오면 '없음'을 돌려준 것과 같다.
    auto* returned = dynamic_cast<ReturnValue*>(evaluated.get());
    auto value     = returned ? returned->value : make_shared<Null>();
    const bool matches =
        value->type == ObjectType::NULL_OBJ ? fn->returnTypeOptional : typeCheck(fn->returnType.get(), value);
    if (!matches) {
        const auto& body = fn->body->statements;
        RuntimeException error(returnTypeMessage(fn->name, fn->returnType->text, value->type),
            returned ? returned->line : (body.empty() ? current_line : body.back()->line));
        error.setSource(fn->source);
        throw error;
    }
    return value;
}

shared_ptr<Environment> Evaluator::extendFunctionEnvironment(Function* function, std::vector<shared_ptr<Object>> arguments) {
    auto env = make_shared<Environment>(function->env);
    for (size_t i = 0; i < function->parameters.size(); i++) {
        const bool optional = i < function->parameterOptionals.size() && function->parameterOptionals[i];
        const auto& name    = function->parameters[i]->name;
        if (const auto& type = function->parameterTypes[i]) {
            env->Declare(name, arguments[i], type->text, optional);
        } else {
            env->Set(name, arguments[i]);
        }
    }
    return env;
}

shared_ptr<Object> Evaluator::unwrapReturnValue(shared_ptr<Object> object) {
    if (auto* rv = dynamic_cast<ReturnValue*>(object.get())) return rv->value;
    return object;
}

bool Evaluator::typeCheck(Token* type, const shared_ptr<Object>& value) {
    if (type == nullptr) return false;
    if (value == nullptr) return false;
    if (dynamic_cast<Null*>(value.get())) return true;

    auto* rv = dynamic_cast<ReturnValue*>(value.get());
    Object* target = rv ? rv->value.get() : value.get();
    if (target == nullptr) return false;
    if (dynamic_cast<Null*>(target)) return true;

    return matchesTypeName(*target, type->text);
}

bool Evaluator::typeCheck(ObjectType type, const shared_ptr<Object>& value) {
    if (dynamic_cast<Null*>(value.get())) return true;
    return type == value->type;
}

shared_ptr<Object> Evaluator::evalImport(const string& filename, Environment* environment) {
    // 경로 탐색 방지: VM::opImport / FileRead·FileWrite와 동일한 정책을 적용해
    // 트리워킹 경로(및 WASM 기본 경로)에서도 호스트 파일시스템에 임의 접근이 일어나지 않도록 한다.
    if (const char* pathError = path_utils::userPathError(filename)) {
        throw RuntimeException(pathError, current_line);
    }

    if (importedFiles.contains(filename)) return nullptr;

    string fileContent;

    // IOContext가 있으면 콜백을 사용 (WASM 환경에서 MemoryFileSystem 연동)
    if (ioCtx && ioCtx->fileRead) {
        try {
            fileContent = ioCtx->fileRead(filename);
        } catch (...) {
            throw RuntimeException("파일을 열 수 없습니다: " + filename, current_line);
        }
    } else {
        // 기본 파일시스템 I/O
        // 경로 정규화: 동일 파일의 중복 임포트를 방지
        string canonicalPath = filename;
        try {
            auto p = std::filesystem::weakly_canonical(filename);
            canonicalPath = p.string();
        } catch (...) {
            // 경로 정규화 실패 시 원본 경로 사용
        }

        // 정규화된 경로로 중복 체크
        if (canonicalPath != filename && importedFiles.contains(canonicalPath)) return nullptr;
        ifstream file(filename);
        if (!file.is_open() || std::filesystem::is_directory(filename)) {
            throw RuntimeException("파일을 열 수 없습니다: " + filename, current_line);
        }

        ostringstream oss;
        oss << file.rdbuf();
        fileContent = oss.str();
        importedFiles.insert(canonicalPath);
    }

    importedFiles.insert(filename); // 읽은 뒤에 적는다. 못 읽은 파일은 다시 시도할 수 있어야 한다
    auto parsed = parseSource(fileContent, importReader(ioCtx));
    if (!parsed.errors.empty()) {
        throw RuntimeException(
            "가져온 파일 " + filename + "에 문법 오류가 있습니다: " + parsed.errors.front(), current_line);
    }
    auto program = parsed.program;

    return runInSource(filename, [&] { return evalProgram(program, environment); });
}

// ===== 클래스 관련 =====

shared_ptr<Object> Evaluator::instantiateClass(shared_ptr<Object> classDefObj, vector<shared_ptr<Object>> arguments) {
    auto classDefPtr = dynamic_pointer_cast<ClassDef>(classDefObj);
    auto* classDef = classDefPtr.get();
    auto instance = make_shared<Instance>();
    instance->classDef = classDefPtr;
    instance->fields = make_shared<Environment>();

    // 부모 클래스 체인의 필드도 초기화
    auto parentDef = classDef->parent;
    while (parentDef) {
        for (size_t i = 0; i < parentDef->fieldNames.size(); i++) {
            instance->fields->Set(parentDef->fieldNames[i], make_shared<Null>());
        }
        parentDef = parentDef->parent;
    }
    for (size_t i = 0; i < classDef->fieldNames.size(); i++) {
        instance->fields->Set(classDef->fieldNames[i], make_shared<Null>());
    }
    fillFieldDefaults(instance);

    if (classDef->constructorBody) {
        runConstructor(*classDef, instance, std::move(arguments));
    } else if (!arguments.empty()) {
        throw RuntimeException(kNoConstructorMessage, current_line);
    }
    return instance;
}

void Evaluator::fillFieldDefaults(const shared_ptr<Instance>& instance) {
    const long long callLine = current_line;
    for (const auto& [field, expression, line, source, owner] : instance->classDef->fieldDefaults) {
        if (!expression) {
            continue;
        }
        auto scope = make_shared<Environment>(owner->env);
        scope->Set("자기", instance);
        bindParent(scope.get(), instance, owner);

        current_line     = line;
        const auto& type = instance->classDef->declaredFields.at(field);
        instance->fields->Set(field, runInSource(source, [&] {
            auto value = eval(expression.get(), scope.get());
            checkDeclaredType(*value, type.typeName, type.optional, field, valueSourceOf(expression.get()));
            return value;
        }));
    }
    current_line = callLine;
}

// 새 인스턴스를 만들 때와 '부모.생성(…)'이 함께 쓴다. classDef는 생성자를 찾을 클래스, self는 채울 객체다.
void Evaluator::runConstructor(
    const ClassDef& classDef, const shared_ptr<Instance>& self, vector<shared_ptr<Object>> arguments) {
    auto constructorEnv = make_shared<Environment>(classDef.env);
    constructorEnv->Set("자기", self);
    const ClassDef* definingClass = &classDef;
    while (definingClass->parent && definingClass->parent->constructorBody == classDef.constructorBody) {
        definingClass = definingClass->parent.get();
    }
    bindParent(constructorEnv.get(), self, definingClass);
    checkArguments("생성자", "'" + classDef.name + "' 생성자", classDef.constructorParamTypes,
        classDef.constructorParams, classDef.constructorParamOptionals, classDef.constructorDefaults,
        constructorEnv.get(), classDef.source, arguments);
    for (size_t i = 0; i < arguments.size(); i++) {
        constructorEnv->Declare(classDef.constructorParams[i]->name, arguments[i],
            classDef.constructorParamTypes[i]->text, classDef.constructorParamOptionals[i]);
    }

    struct YieldPause {
        Array*& active;
        Array* outer;
        explicit YieldPause(Array*& active) : active(active), outer(active) {
            active = nullptr;
        }
        ~YieldPause() {
            active = outer;
        }
    } yieldPause(activeGenerator);
    runInSource(classDef.source, [&] { return eval(classDef.constructorBody.get(), constructorEnv.get()); });
}

// 넘긴 인자의 개수와 타입을 확인하고 빠진 인자를 기본값으로 채운다.
void Evaluator::checkArguments(const string& callee, const string& label, const vector<shared_ptr<Token>>& types,
    const vector<shared_ptr<IdentifierExpression>>& names, const vector<bool>& optionals,
    const vector<shared_ptr<Expression>>& defaults, Environment* definitionEnv, const string& source,
    vector<shared_ptr<Object>>& arguments) {
    const size_t given  = arguments.size();
    const auto required = static_cast<size_t>(
        ranges::find(defaults.rbegin(), defaults.rend(), nullptr).base() - defaults.begin())
                        + types.size() - defaults.size();
    if (given < required || given > types.size()) {
        throw RuntimeException(argumentCountMessage(label, required, types.size(), given), current_line);
    }
    for (size_t i = 0; i < given; i++) {
        if (types[i] == nullptr) {
            continue; // 타입을 적지 않은 '고른 값'
        }
        const bool matches = arguments[i]->type == ObjectType::NULL_OBJ
                               ? i < optionals.size() && optionals[i]
                               : matchesTypeName(*arguments[i], types[i]->text);
        if (!matches) {
            throw RuntimeException(
                argumentTypeMessage(callee, i + 1, types[i]->text, arguments[i]->type), current_line);
        }
    }
    if (given == types.size()) {
        return;
    }

    // 기본값은 바깥 변수와 앞에 적은 매개변수를 쓸 수 있다.
    const long long callLine = current_line;
    auto scope               = make_shared<Environment>(definitionEnv->shared_from_this());
    for (size_t i = 0; i < given; i++) {
        scope->Set(names[i]->name, arguments[i]);
    }
    for (size_t i = given; i < types.size(); i++) {
        current_line = defaults[i]->line;
        arguments.push_back(runInSource(source, [&] {
            auto value = eval(defaults[i].get(), scope.get());
            checkDeclaredType(*value, types[i]->text, i < optionals.size() && optionals[i], names[i]->name,
                valueSourceOf(defaults[i].get()));
            return value;
        }));
        scope->Set(names[i]->name, arguments[i]);
    }
    current_line = callLine;
}
