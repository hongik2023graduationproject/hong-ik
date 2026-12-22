#include "evaluator/evaluator.h"

#include "runtime/builtin_registry.h"
#include "runtime/environment.h"
#include "runtime/path_utils.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_names.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/literals.h"
#include "syntax/source.h"
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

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

long long Evaluator::getLineFromNode(Node* node) {
    // 토큰을 가진 Expression들에서 줄 번호 추출
    if (auto* e = dynamic_cast<InfixExpression*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<PrefixExpression*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<PostfixExpression*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<IntegerLiteral*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<FloatLiteral*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<BooleanLiteral*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<StringLiteral*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<InterpolatedStringLiteral*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<NullLiteral*>(node)) return e->token ? e->token->line : 0;
    if (auto* e = dynamic_cast<ArrayLiteral*>(node)) return e->token ? e->token->line : 0;
    // Statement들에서 토큰 기반 줄 번호 추출
    if (auto* s = dynamic_cast<InitializationStatement*>(node)) return s->type ? s->type->line : 0;
    if (auto* s = dynamic_cast<CompoundAssignmentStatement*>(node)) return s->op ? s->op->line : 0;
    if (auto* s = dynamic_cast<FunctionStatement*>(node)) return s->returnType ? s->returnType->line : 0;
    return 0;
}

shared_ptr<Object> Evaluator::eval(Node* node, Environment* environment) {
    // 샌드박스 제한 체크 (시간 초과)
    checkLimits();

    // 재귀 깊이 제한 확인
    if (++recursionDepth > MAX_RECURSION_DEPTH) {
        recursionDepth--;
        throw RuntimeException("최대 재귀 깊이(" + to_string(MAX_RECURSION_DEPTH) + ")를 초과했습니다.", current_line);
    }
    struct RecursionGuard {
        int& depth;
        ~RecursionGuard() { depth--; }
    } guard{recursionDepth};

    // 노드에서 줄 번호 추출 (0이 아닌 경우에만 갱신)
    long long nodeLine = getLineFromNode(node);
    if (nodeLine > 0) current_line = nodeLine;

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

shared_ptr<Object> Evaluator::applyFunction(shared_ptr<Object> function, std::vector<shared_ptr<Object>> arguments) {
    if (auto* fn = dynamic_cast<Function*>(function.get())) {
        // 기본값으로 부족한 인자 채우기
        if (arguments.size() < fn->parameterTypes.size() && !fn->defaultValues.empty()) {
            for (size_t i = arguments.size(); i < fn->parameterTypes.size(); i++) {
                if (i < fn->defaultValues.size() && fn->defaultValues[i] != nullptr) {
                    auto defaultVal = eval(fn->defaultValues[i].get(), fn->env.get());
                    arguments.push_back(defaultVal);
                }
            }
        }

        if (fn->parameterTypes.size() != arguments.size()) {
            throw RuntimeException("함수가 필요한 인자 개수와 입력된 인자 개수가 다릅니다. (필요: "
                                   + to_string(fn->parameterTypes.size()) + ", 입력: "
                                   + to_string(arguments.size()) + ")", current_line);
        }

        for (size_t i = 0; i < fn->parameterTypes.size(); i++) {
            bool isParamOptional = i < fn->parameterOptionals.size() && fn->parameterOptionals[i];
            if (dynamic_cast<Null*>(arguments[i].get())) {
                if (!isParamOptional) {
                    throw RuntimeException("함수 인자 타입 오류: " + to_string(i + 1) + "번째 인자 (선택적 타입이 아닌 매개변수에 '없음' 전달)", current_line);
                }
            } else if (!typeCheck(fn->parameterTypes[i].get(), arguments[i])) {
                throw RuntimeException("함수 인자 타입 오류: " + to_string(i + 1) + "번째 인자", current_line);
            }
        }

        auto extended_env = extendFunctionEnvironment(fn, arguments);

        return runFunctionBody(fn, extended_env.get());
    }

    if (auto* builtin_object = dynamic_cast<Builtin*>(function.get())) {
        // builtin은 항상 non-null Object를 반환한다 (void 의미는 Null 객체로 표현).
        auto evaluated = builtin_object->function(arguments);
        if (builtin_object->returnType != nullptr) {
            if (typeCheck(builtin_object->returnType.get(), evaluated)) return evaluated;
            throw RuntimeException("함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다.", current_line);
        }
        return evaluated;
    }

    throw RuntimeException("함수가 존재하지 않습니다.", current_line);
}

// 함수와 메서드의 본문을 실행하고 반환 타입을 확인한다.
shared_ptr<Object> Evaluator::runFunctionBody(Function* fn, Environment* environment) {
    if (containsYield(fn->body.get())) {
        auto generator = make_shared<GeneratorObject>();
        evalGeneratorBody(fn->body.get(), environment, generator->values);
        return generator;
    }

    auto evaluated = eval(fn->body.get(), environment);
    if (fn->returnType == nullptr) {
        // 반환 타입을 쓰지 않은 함수는 '리턴'한 값만 돌려준다. 마지막 문장의 값은 반환값이 아니다.
        return dynamic_cast<ReturnValue*>(evaluated.get()) ? unwrapReturnValue(evaluated) : make_shared<Null>();
    }
    if (fn->returnTypeOptional && evaluated != nullptr && dynamic_cast<Null*>(unwrapReturnValue(evaluated).get())) {
        return unwrapReturnValue(evaluated);
    }
    if (typeCheck(fn->returnType.get(), evaluated)) {
        return unwrapReturnValue(evaluated);
    }
    throw RuntimeException("함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다.", current_line);
}

shared_ptr<Environment> Evaluator::extendFunctionEnvironment(Function* function, std::vector<shared_ptr<Object>> arguments) {
    auto env = make_shared<Environment>(function->env);
    for (size_t i = 0; i < function->parameters.size(); i++) {
        env->Set(function->parameters[i]->name, arguments[i]);
        if (i < function->parameterOptionals.size() && function->parameterOptionals[i]) {
            env->SetOptional(function->parameters[i]->name);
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

    if (type->type == TokenType::정수) return dynamic_cast<Integer*>(target) != nullptr;
    if (type->type == TokenType::실수) return dynamic_cast<Float*>(target) != nullptr;
    if (type->type == TokenType::문자) return dynamic_cast<String*>(target) != nullptr;
    if (type->type == TokenType::논리) return dynamic_cast<Boolean*>(target) != nullptr;
    if (type->type == TokenType::배열) return dynamic_cast<Array*>(target) != nullptr;
    if (type->type == TokenType::사전) return dynamic_cast<HashMap*>(target) != nullptr;
    if (type->type == TokenType::함수) return dynamic_cast<Function*>(target) != nullptr || dynamic_cast<Builtin*>(target) != nullptr;

    // 키워드가 아닌 타입 이름: 클래스(자손 인스턴스 포함)나 튜플
    if (type->type == TokenType::IDENTIFIER) {
        if (auto* inst = dynamic_cast<Instance*>(target)) {
            return inst->isA(type->text);
        }
        return declTypeMatches(type->text, target->type);
    }

    return true;
}

bool Evaluator::typeCheck(ObjectType type, const shared_ptr<Object>& value) {
    if (dynamic_cast<Null*>(value.get())) return true;
    return type == value->type;
}

bool Evaluator::containsYield(BlockStatement* block) {
    if (!block) return false;
    for (auto& stmt : block->statements) {
        if (dynamic_cast<YieldStatement*>(stmt.get())) return true;
        if (auto* whileStmt = dynamic_cast<WhileStatement*>(stmt.get())) {
            if (containsYield(whileStmt->body.get())) return true;
        }
        if (auto* ifStmt = dynamic_cast<IfStatement*>(stmt.get())) {
            if (containsYield(ifStmt->consequence.get())) return true;
            if (containsYield(ifStmt->then.get())) return true;
        }
        if (auto* forEachStmt = dynamic_cast<ForEachStatement*>(stmt.get())) {
            if (containsYield(forEachStmt->body.get())) return true;
        }
        if (auto* forRangeStmt = dynamic_cast<ForRangeStatement*>(stmt.get())) {
            if (containsYield(forRangeStmt->body.get())) return true;
        }
    }
    return false;
}

shared_ptr<Object> Evaluator::evalGeneratorBody(Node* node, Environment* environment, vector<shared_ptr<Object>>& yieldValues) {
    checkLimits();

    if (++recursionDepth > MAX_RECURSION_DEPTH) {
        recursionDepth--;
        throw RuntimeException("최대 재귀 깊이(" + to_string(MAX_RECURSION_DEPTH) + ")를 초과했습니다.", current_line);
    }
    struct RecursionGuard {
        int& depth;
        ~RecursionGuard() { depth--; }
    } guard{recursionDepth};

    long long nodeLine = getLineFromNode(node);
    if (nodeLine > 0) current_line = nodeLine;

    if (auto* block_statement = dynamic_cast<BlockStatement*>(node)) {
        return evalGeneratorBlockStatement(block_statement->statements, environment, yieldValues);
    }
    if (auto* yield_statement = dynamic_cast<YieldStatement*>(node)) {
        auto value = eval(yield_statement->expression.get(), environment);
        yieldValues.push_back(value);
        return nullptr;
    }
    if (auto* if_statement = dynamic_cast<IfStatement*>(node)) {
        auto condition = eval(if_statement->condition.get(), environment);
        if (auto* boolean = dynamic_cast<Boolean*>(condition.get())) {
            if (boolean->value) {
                return evalGeneratorBody(if_statement->consequence.get(), environment, yieldValues);
            } else if (if_statement->then != nullptr) {
                return evalGeneratorBody(if_statement->then.get(), environment, yieldValues);
            }
        }
        return nullptr;
    }
    if (auto* while_statement = dynamic_cast<WhileStatement*>(node)) {
        shared_ptr<Object> result = nullptr;
        while (true) {
            if (limiter) limiter->incrementLoopCounter();
            auto condition = eval(while_statement->condition.get(), environment);
            auto* boolean = dynamic_cast<Boolean*>(condition.get());
            if (!boolean) {
                throw RuntimeException("반복문의 조건은 참/거짓 값이어야 합니다.", current_line);
            }
            if (!boolean->value) break;
            auto loopEnv = make_shared<Environment>(environment->shared_from_this());
            result = evalGeneratorBody(while_statement->body.get(), loopEnv.get(), yieldValues);
            if (dynamic_cast<ContinueSignal*>(result.get())) continue;
            if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
            if (dynamic_cast<ReturnValue*>(result.get())) return result;
        }
        return result;
    }
    if (auto* for_range = dynamic_cast<ForRangeStatement*>(node)) {
        auto startVal = eval(for_range->startExpr.get(), environment);
        auto endVal = eval(for_range->endExpr.get(), environment);
        auto* startInt = dynamic_cast<Integer*>(startVal.get());
        auto* endInt = dynamic_cast<Integer*>(endVal.get());
        if (!startInt || !endInt) {
            throw RuntimeException("반복 범위의 시작과 끝은 정수이어야 합니다.", current_line);
        }
        shared_ptr<Object> result = nullptr;
        for (long long i = startInt->value; i < endInt->value; i++) {
            if (limiter) limiter->incrementLoopCounter();
            auto loopEnv = make_shared<Environment>(environment->shared_from_this());
            loopEnv->Set(for_range->varName, make_shared<Integer>(i));
            result = evalGeneratorBody(for_range->body.get(), loopEnv.get(), yieldValues);
            if (dynamic_cast<ContinueSignal*>(result.get())) continue;
            if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
            if (dynamic_cast<ReturnValue*>(result.get())) return result;
        }
        return result;
    }
    if (auto* foreach_statement = dynamic_cast<ForEachStatement*>(node)) {
        auto iterable = eval(foreach_statement->iterable.get(), environment);
        shared_ptr<Object> result = nullptr;
        if (auto* array = dynamic_cast<Array*>(iterable.get())) {
            for (auto& element : array->elements) {
                if (limiter) limiter->incrementLoopCounter();
                auto loopEnv = make_shared<Environment>(environment->shared_from_this());
                loopEnv->Set(foreach_statement->elementName, element);
                result = evalGeneratorBody(foreach_statement->body.get(), loopEnv.get(), yieldValues);
                if (dynamic_cast<ContinueSignal*>(result.get())) continue;
                if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
                if (dynamic_cast<ReturnValue*>(result.get())) return result;
            }
        }
        return result;
    }
    // For all other nodes, delegate to normal eval
    return eval(node, environment);
}

shared_ptr<Object> Evaluator::evalGeneratorBlockStatement(const vector<shared_ptr<Statement>>& statements, Environment* environment, vector<shared_ptr<Object>>& yieldValues) {
    shared_ptr<Object> result = nullptr;
    for (const auto& statement : statements) {
        result = evalGeneratorBody(statement.get(), environment, yieldValues);
        if (result != nullptr) {
            if (dynamic_cast<ReturnValue*>(result.get()) || dynamic_cast<BreakSignal*>(result.get()) || dynamic_cast<ContinueSignal*>(result.get())) {
                return result;
            }
        }
    }
    return result;
}

shared_ptr<Object> Evaluator::evalImport(const string& filename, Environment* environment) {
    // 경로 탐색 방지: VM::opImport / FileRead·FileWrite와 동일한 정책을 적용해
    // 트리워킹 경로(및 WASM 기본 경로)에서도 호스트 파일시스템에 임의 접근이 일어나지 않도록 한다.
    if (const char* pathError = path_utils::userPathError(filename)) {
        throw RuntimeException(pathError, current_line);
    }

    if (importedFiles.contains(filename)) return nullptr;
    importedFiles.insert(filename);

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
        importedFiles.insert(canonicalPath);

        ifstream file(filename);
        if (!file.is_open()) {
            throw RuntimeException("파일을 열 수 없습니다: " + filename, current_line);
        }

        ostringstream oss;
        oss << file.rdbuf();
        fileContent = oss.str();
    }

    auto parsed = parseSource(fileContent);
    if (parsed.tokens.empty()) return nullptr;
    if (!parsed.errors.empty()) {
        throw RuntimeException("임포트 파싱 오류: " + parsed.errors.front(), current_line);
    }
    auto program = parsed.program;

    shared_ptr<Object> result = nullptr;
    for (const auto& statement : program->statements) {
        result = eval(statement.get(), environment);
        if (dynamic_cast<ReturnValue*>(result.get())) return unwrapReturnValue(result);
    }
    return result;
}

// ===== 클래스 관련 =====

shared_ptr<Object> Evaluator::instantiateClass(shared_ptr<Object> classDefObj, vector<shared_ptr<Object>> arguments, Environment* environment) {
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

    if (classDef->constructorBody) {
        if (classDef->constructorParamTypes.size() != arguments.size()) {
            throw RuntimeException("생성자가 필요한 인자 개수와 입력된 인자 개수가 다릅니다. (필요: "
                                   + to_string(classDef->constructorParamTypes.size()) + ", 입력: "
                                   + to_string(arguments.size()) + ")", current_line);
        }
        for (size_t i = 0; i < classDef->constructorParamTypes.size(); i++) {
            if (!typeCheck(classDef->constructorParamTypes[i].get(), arguments[i])) {
                throw RuntimeException("생성자 인자 타입 오류: " + to_string(i + 1) + "번째 인자", current_line);
            }
        }

        auto constructorEnv = make_shared<Environment>(environment->shared_from_this());
        constructorEnv->Set("자기", instance);
        const ClassDef* definingClass = classDef;
        while (definingClass->parent && definingClass->parent->constructorBody == classDef->constructorBody) {
            definingClass = definingClass->parent.get();
        }
        bindParent(constructorEnv.get(), *instance, definingClass);
        size_t paramCount = min(classDef->constructorParams.size(), arguments.size());
        for (size_t i = 0; i < paramCount; i++) {
            constructorEnv->Set(classDef->constructorParams[i]->name, arguments[i]);
        }
        eval(classDef->constructorBody.get(), constructorEnv.get());
    }

    return instance;
}

