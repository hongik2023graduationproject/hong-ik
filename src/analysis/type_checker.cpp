// TypeChecker — 진입점·문장 검사·스코프·진단 기록.
// 표현식 추론은 type_checker_expr.cpp, 클래스 처리는 type_checker_class.cpp, 좁힘은 type_checker_flow.cpp 참조.
#include "analysis/type_checker.h"

#include "analysis/type_checker_util.h"
#include "common/josa.h"
#include "runtime/builtin_signatures.h"
#include "syntax/ast/declarations.h"
#include "syntax/ast/generator.h"
#include <algorithm>
#include <utility>

using type_checker_util::isPrimKind;
using type_checker_util::nodeLine;

bool TypeChecker::Result::hasErrors() const {
    return std::any_of(diagnostics.begin(), diagnostics.end(),
                       [](const TypeDiagnostic& d) { return d.severity == Severity::ERROR; });
}

TypeChecker::TypeChecker(Input input) : input_(input) {
    registerBuiltins();
}

TypeChecker::Result TypeChecker::check(const std::shared_ptr<Program>& program) {
    diagnostics_.clear();
    callsOnRight_.clear();
    globalNarrowed_.clear(); // 앞 입력이 리턴이나 오류로 끝났어도 REPL은 다음 입력을 돌린다.
    shownStatement_ = nullptr;
    if (program && !program->statements.empty()) {
        shownStatement_ = program->statements.back().get();
        collectCallableNames(*program);
        checkProgram(*program);
    }
    return Result{diagnostics_};
}

// 위의 함수가 믿은 것을 아래의 선언이 깨면, 알게 된 것을 들고 처음부터 다시 검사한다.
void TypeChecker::checkProgram(const Program& program) {
    const TypeChecker before = *this;
    while (true) {
        const size_t known = emptiedAnywhere_.size() + membersMaybeNothing_.size();
        checkStatements(program.statements);
        emptiedAnywhere_.insert(emptiedInFunctions_.begin(), emptiedInFunctions_.end());
        if (emptiedAnywhere_.size() + membersMaybeNothing_.size() == known) {
            return;
        }
        auto emptied         = std::move(emptiedAnywhere_);
        auto members         = std::move(membersMaybeNothing_);
        *this                = before;
        emptiedAnywhere_     = std::move(emptied);
        membersMaybeNothing_ = std::move(members);
    }
}

void TypeChecker::collectCallableNames(const Program& program) {
    for (const auto& statement : program.statements) {
        if (auto* function = dynamic_cast<FunctionStatement*>(statement.get())) {
            functionNames_.insert(function->name);
        } else if (auto* cls = dynamic_cast<ClassStatement*>(statement.get())) {
            for (const auto& method : cls->methods) {
                methodNames_.insert(method->name);
            }
        }
    }
}

void TypeChecker::checkStatements(const std::vector<std::shared_ptr<Statement>>& statements) {
    std::set<std::string> names;
    for (const auto& statement : statements) {
        if (auto* function = dynamic_cast<FunctionStatement*>(statement.get())) {
            names.insert(function->name);
        } else if (auto* cls = dynamic_cast<ClassStatement*>(statement.get())) {
            names.insert(cls->name);
        } else if (statement) {
            for (const auto* variable : declarationsIn(*statement)) {
                names.insert(variable->name);
            }
        }
    }
    namesInBlocks_.push_back(std::move(names));
    std::map<std::string, long long> declaredLines;
    for (const auto& statement : statements) {
        if (auto* function = dynamic_cast<FunctionStatement*>(statement.get())) {
            warnRepeatedName(function->name, function->line, declaredLines);
        } else if (auto* cls = dynamic_cast<ClassStatement*>(statement.get())) {
            warnRepeatedName(cls->name, cls->line, declaredLines);
        }
        checkStatement(statement);
    }
    namesInBlocks_.pop_back();
}

void TypeChecker::warnRepeatedName(
    const std::string& name, long long line, std::map<std::string, long long>& declaredLines) {
    const auto [earlier, isNew] = declaredLines.try_emplace(name, line);
    if (!isNew && input_ == Input::File) {
        warn(line, "TC705",
            std::to_string(earlier->second) + "행에 이미 '" + name + "' 선언이 있습니다. 이 선언이 앞의 것을 대신합니다.");
        earlier->second = line;
    }
}

void TypeChecker::warnRepeatedParameters(const std::vector<std::shared_ptr<IdentifierExpression>>& parameters) {
    std::map<std::string, long long> declaredLines;
    for (const auto& parameter : parameters) {
        warnRepeatedName(parameter->name, parameter->token->line, declaredLines);
    }
}

// 함수 본문은 나중에 실행되므로, 본문보다 아래에서 선언한 이름도 쓸 수 있다 (서로 부르는 함수).
bool TypeChecker::isDeclaredLater(const std::string& name) const {
    return functionDepth_ > 0 && std::any_of(namesInBlocks_.begin(), namesInBlocks_.end(), [&](const auto& names) {
        return names.contains(name);
    });
}

void TypeChecker::checkStatement(const std::shared_ptr<Statement>& stmt) {
    if (!stmt) {
        return;
    }
    if (long long line = nodeLine(stmt.get()); line > 0) {
        currentLine_ = line;
    }

    if (auto* init = dynamic_cast<InitializationStatement*>(stmt.get())) {
        // TC001: 선언 타입 vs 초기값 타입
        auto declared = typeFromToken(init->type, init->isOptional);
        auto valueType = inferExpression(init->value);
        if (!declared->isAssignableFrom(*valueType)) {
            warnWrongInitialValue(*declared, init->name, *valueType);
        }
        // 검사 통과/실패 무관하게 표기 타입으로 등록 (spec 2.1)
        declare(init->name, declared);
        narrowByValue(init->name, *init->value, *valueType);
        return;
    }

    if (auto* unpack = dynamic_cast<UnpackStatement*>(stmt.get())) {
        // 값을 늘어놓았으면 자리마다 타입을 알 수 있다.
        std::vector<std::shared_ptr<Type>> types;
        if (auto* values = dynamic_cast<TupleLiteral*>(unpack->value.get())) {
            for (const auto& element : values->elements) {
                types.push_back(inferExpression(element));
            }
        } else {
            inferExpression(unpack->value);
        }
        types.resize(std::max(types.size(), unpack->targets.size()), makeAny());
        unpackedTypes_ = std::move(types);
        for (const auto& target : unpack->targets) {
            checkStatement(target);
        }
        return;
    }

    if (auto* assign = dynamic_cast<AssignmentStatement*>(stmt.get())) {
        if (assignsFieldNameToItself(*assign)) {
            const std::string written = assign->name + " = " + assign->name;
            warn(currentLine_, "TC703",
                withJosa("'" + written + "'", "은", "는") + " 아무 일도 하지 않습니다. 필드에 담으려면 '자기." + written
                    + "'처럼 적으세요.");
            return;
        }
        // TC002: 기존 타입 vs 새 값 타입.
        // 재대입은 원(선언) 타입 기준으로 검사 (spec D3)
        auto valueType = inferExpression(assign->value);
        auto existing  = declaredType(assign->name);
        if (!existing) {
            warnUnknownName(assign->name);
        } else if (!existing->isAssignableFrom(*valueType)) {
            warn(currentLine_, "TC002",
                 "'" + existing->toKorean() + "' 타입 변수 '" + assign->name + "'에 '"
                     + valueType->toKorean() + "' 값을 대입할 수 없습니다.");
        }
        narrowByValue(assign->name, *assign->value, *valueType);
        return;
    }

    if (auto* compound = dynamic_cast<CompoundAssignmentStatement*>(stmt.get())) {
        // 이항 연산자 일반 타입 호환성은 Phase B — 선언 여부만 확인
        auto valueType = inferExpression(compound->value);
        (void)valueType;
        if (!lookup(compound->name)) {
            warnUnknownName(compound->name);
        }
        return;
    }

    if (auto* exprStmt = dynamic_cast<ExpressionStatement*>(stmt.get())) {
        const auto known = diagnostics_.size();
        inferExpression(exprStmt->expression);
        if (input_ == Input::File && stmt.get() != shownStatement_ && diagnostics_.size() == known) {
            checkDiscardedValue(exprStmt->expression);
        }
        return;
    }

    if (auto* block = dynamic_cast<BlockStatement*>(stmt.get())) {
        checkStatements(block->statements);
        return;
    }

    if (auto* ifStmt = dynamic_cast<IfStatement*>(stmt.get())) {
        // 블록 스코프 (런타임 일관성 D2 통일 이후 — 분기 내 선언은 밖에서 안 보임)
        inferExpression(ifStmt->condition);
        const auto whenTrue  = checkBranch(narrowingsWhen(ifStmt->condition, true), ifStmt->consequence);
        const auto whenFalse = checkBranch(narrowingsWhen(ifStmt->condition, false), ifStmt->then);
        continueAfter({whenTrue, whenFalse});
        return;
    }

    if (auto* whileStmt = dynamic_cast<WhileStatement*>(stmt.get())) {
        // 런타임은 반복마다 새 env — 체커는 단일 블록 스코프로 근사
        checkRepeated([&, line = currentLine_] {
            currentLine_ = line;
            inferExpression(whileStmt->condition);
            auto whenTrue = narrowingsWhen(whileStmt->condition, true);
            pushScope();
            currentNarrowings() = std::move(whenTrue);
            checkFlowBody(whileStmt->body);
            popScope();
        });
        return;
    }

    // ---- Z2 AST 노드 6종 (spec D6.5) ----

    if (auto* forEach = dynamic_cast<ForEachStatement*>(stmt.get())) {
        pushScope();
        declare(forEach->elementName, typeFromToken(forEach->elementType, forEach->elementOptional));
        // TC302: 순회 불가 타입 (런타임 통일 D5로 양 백엔드 거부 — D7에서 부활)
        auto iterableType = inferExpression(forEach->iterable);
        if (dynamic_cast<PrimType*>(iterableType.get()) && !isPrimKind(*iterableType, ObjectType::ARRAY)
            && !isPrimKind(*iterableType, ObjectType::TUPLE) && !isPrimKind(*iterableType, ObjectType::HASH_MAP)
            && !isPrimKind(*iterableType, ObjectType::STRING)) {
            warn(currentLine_, "TC302",
                "'" + iterableType->toKorean()
                    + "' 타입은 순회할 수 없습니다. 배열, 튜플, 사전 또는 문자만 가능합니다.");
        }
        checkRepeated([&] { checkFlowBody(forEach->body); });
        popScope();
        return;
    }

    if (auto* forRange = dynamic_cast<ForRangeStatement*>(stmt.get())) {
        pushScope();
        declare(forRange->varName, typeFromToken(forRange->varType, false));
        // TC301: 정수 외 경계 거부 — 런타임 통일(2026-06-12)로 실수 경계도 양 백엔드 거부
        auto checkBound = [this](const std::shared_ptr<Type>& t) {
            if (isPrimKind(*t, ObjectType::STRING) || isPrimKind(*t, ObjectType::BOOLEAN)
                || isPrimKind(*t, ObjectType::NULL_OBJ) || isPrimKind(*t, ObjectType::ARRAY)
                || isPrimKind(*t, ObjectType::HASH_MAP) || isPrimKind(*t, ObjectType::FLOAT)) {
                warn(currentLine_, "TC301",
                     "반복 범위는 정수여야 합니다. '" + t->toKorean() + "' 타입은 사용할 수 없습니다.");
            }
        };
        checkBound(inferExpression(forRange->startExpr));
        checkBound(inferExpression(forRange->endExpr));
        if (forRange->stepExpr) {
            checkBound(inferExpression(forRange->stepExpr));
        }
        checkRepeated([&] { checkFlowBody(forRange->body); });
        popScope();
        return;
    }

    if (auto* tryCatch = dynamic_cast<TryCatchStatement*>(stmt.get())) {
        Flow anywhereInBody; // 본문 어디에서 오류가 나도 맞는 좁힘
        const auto finished = checkBranch({},
            [&] {
                tryDepth_++;
                checkFlowBody(tryCatch->tryBody);
                tryDepth_--;
                anywhereInBody = currentFlow();
                anywhereInBody.pop_back();
            },
            tryCatch->tryBody.get());
        restoreFlow(std::move(anywhereInBody));
        const auto failed = checkBranch({},
            [&] {
                declare(tryCatch->errorName, makeAny());
                checkStatement(tryCatch->catchBody);
            },
            tryCatch->catchBody.get());
        continueAfter({finished, failed});
        return;
    }

    if (auto* match = dynamic_cast<MatchStatement*>(stmt.get())) {
        inferExpression(match->subject);
        std::vector<Branch> branches;
        Flow afterGuard; // 조건이 거짓이어도 조건에서 부른 함수가 바꾼 것은 다음 경우에 남는다.
        for (size_t i = 0; i < match->caseValues.size(); i++) {
            inferExpression(match->caseValues[i]);
            branches.push_back(checkBranch(
                narrowingsInCase(match->subject.get(), match->caseValues[i].get()),
                [&] {
                    inferExpression(match->caseGuards[i]);
                    afterGuard = currentFlow();
                    afterGuard.pop_back();
                    for (auto& [name, narrowed] : narrowingsWhen(match->caseGuards[i], true)) {
                        currentNarrowings().insert_or_assign(name, narrowed);
                    }
                    checkStatement(match->caseBodies[i]);
                },
                match->caseBodies[i].get()));
            restoreFlow(std::move(afterGuard));
        }
        branches.push_back(checkBranch({}, match->defaultBody));
        continueAfter(branches);
        return;
    }

    if (auto* yield = dynamic_cast<YieldStatement*>(stmt.get())) {
        inferExpression(yield->expression);
        return;
    }

    if (auto* memberAssign = dynamic_cast<MemberAssignmentStatement*>(stmt.get())) {
        checkMemberAssignment(*memberAssign);
        return;
    }

    if (auto* indexAssign = dynamic_cast<IndexAssignmentStatement*>(stmt.get())) {
        // 타입 일치 검사 안 함 (spec D6.5) — 미선언 식별자 진단을 위한 traverse만
        inferExpression(indexAssign->collection);
        inferExpression(indexAssign->index);
        inferExpression(indexAssign->value);
        return;
    }

    if (auto* fn = dynamic_cast<FunctionStatement*>(stmt.get())) {
        checkFunctionStatement(*fn);
        return;
    }

    if (auto* ret = dynamic_cast<ReturnStatement*>(stmt.get())) {
        auto valueType = inferExpression(ret->expression);
        // 글로벌 스코프의 리턴은 무시 (currentReturnType_ 없음)
        if (currentReturnType_ && !currentReturnType_->isAssignableFrom(*valueType)) {
            warn(currentLine_, "TC103",
                 "함수 '" + currentFunctionName_ + "'의 반환 타입 '" + currentReturnType_->toKorean()
                     + "'에 '" + valueType->toKorean() + "' 값을 반환할 수 없습니다.");
        }
        return;
    }

    if (auto* cls = dynamic_cast<ClassStatement*>(stmt.get())) {
        checkClassStatement(*cls);  // type_checker_class.cpp (spec D5)
        return;
    }

    if (dynamic_cast<ImportStatement*>(stmt.get())) {
        // 가져온 파일의 이름은 여기서 알 수 없다. 이후의 모르는 이름은 그 파일에 있을 수 있으므로 경고하지 않는다.
        hasImports_ = true;
        return;
    }

    // 그 외 (Break/Continue 등): 검사 대상 없음.
}

void TypeChecker::checkMemberAssignment(MemberAssignmentStatement& assign) {
    auto objectType = inferExpression(assign.object);
    auto valueType  = inferExpression(assign.value);
    if (!assign.op) {
        forgetFieldsNamed(assign.member);
    }
    auto* instance = dynamic_cast<InstanceType*>(objectType.get());
    if (!instance || !findClassInfo(instance->className)) {
        return;
    }
    if (auto fieldType = lookupField(instance->className, assign.member)) {
        if (!assign.op && !fieldType->isAssignableFrom(*valueType)) {
            warn(currentLine_, "TC002",
                "'" + fieldType->toKorean() + "' 타입 변수 '" + assign.object->String() + "." + assign.member + "'에 '"
                    + valueType->toKorean() + "' 값을 대입할 수 없습니다.");
        }
        return;
    }
    auto* target = dynamic_cast<IdentifierExpression*>(assign.object.get());
    if (target && target->name == "자기" && !currentClassName_.empty() && !assign.op) {
        // 동적 필드 등록 (부록 C — 양 런타임 허용). 첫 대입 값으로 타입 추론.
        classInfos_[currentClassName_].fields[assign.member] = valueType;
        membersMaybeNothing_.insert(currentClassName_ + "." + assign.member);
        return;
    }
    warnUnknownMember(instance->className, assign.member);
}

// spec 2.3: top-down 검사. 본문 진입 직전 declare로 재귀만 허용, hoisting 없음.
void TypeChecker::checkFunctionStatement(FunctionStatement& fn) {
    checkFunctionLike(fn, true);
}

void TypeChecker::checkFunctionLike(FunctionStatement& fn, bool declareName) {
    std::vector<std::shared_ptr<Type>> params;
    std::vector<bool> paramHasDefault;
    std::vector<std::string> paramNames;
    for (size_t i = 0; i < fn.parameters.size(); i++) {
        bool optional = i < fn.parameterOptionals.size() && fn.parameterOptionals[i];
        params.push_back(typeFromToken(i < fn.parameterTypes.size() ? fn.parameterTypes[i] : nullptr,
                                       optional));
        paramHasDefault.push_back(i < fn.defaultValues.size() && fn.defaultValues[i] != nullptr);
        paramNames.push_back(fn.parameters[i] ? fn.parameters[i]->name : "");
    }
    // 제너레이터의 반환 타입 표기는 '생산'하는 값의 타입이라, 호출 결과는 표기와 다르다.
    auto ret      = containsYield(fn.body.get()) ? makeAny() : typeFromToken(fn.returnType, fn.returnTypeOptional);
    auto funcType = std::make_shared<FunctionType>(params, ret, paramHasDefault);
    funcType->paramNames = paramNames;

    if (declareName) {
        declare(fn.name, funcType);
    }

    warnRepeatedParameters(fn.parameters);
    checkFunctionScope([&] {
        for (size_t i = 0; i < paramNames.size(); i++) {
            declare(paramNames[i], params[i]);
        }
        for (const auto& defaultValue : fn.defaultValues) {
            inferExpression(defaultValue);
        }
        auto prevReturnType   = std::exchange(currentReturnType_, ret);
        auto prevFunctionName = std::exchange(currentFunctionName_, fn.name);
        functionDepth_++;
        checkFlowBody(fn.body);
        functionDepth_--;
        currentReturnType_   = prevReturnType;
        currentFunctionName_ = prevFunctionName;
    });
}

void TypeChecker::pushScope() {
    scopes_.emplace_back();
}

void TypeChecker::popScope() {
    if (!scopes_.empty()) {
        scopes_.pop_back();
    }
}

void TypeChecker::declare(const std::string& name, std::shared_ptr<Type> type) {
    // 같은 이름의 재선언은 좁힘 무효화 (spec D3)
    currentNarrowings().erase(name);
    if (scopes_.empty()) {
        globalTypes_[name] = std::move(type);  // REPL 재선언은 덮어쓰기 허용 (spec Z13)
    } else {
        scopes_.back().vars[name] = std::move(type);
    }
}

std::shared_ptr<Type> TypeChecker::lookup(const std::string& name) {
    const size_t declared = declaredDepth(name);
    for (size_t depth = scopes_.size() + 1; depth-- > declared;) {
        const auto& narrowed = narrowingsAt(depth);
        if (auto found = narrowed.find(name); found != narrowed.end()) {
            return found->second.type;
        }
    }
    return declaredType(name);
}

size_t TypeChecker::declaredDepth(const std::string& name) const {
    size_t depth = scopes_.size();
    while (depth > 0 && !scopes_[depth - 1].vars.contains(name)) {
        depth--;
    }
    return depth;
}

std::shared_ptr<Type> TypeChecker::declaredType(const std::string& name) const {
    const size_t depth = declaredDepth(name);
    const auto& vars   = depth == 0 ? globalTypes_ : scopes_[depth - 1].vars;
    const auto found   = vars.find(name);
    return found == vars.end() ? nullptr : found->second;
}

void TypeChecker::warnWrongInitialValue(const Type& declared, const std::string& name, const Type& value) {
    warn(currentLine_, "TC001",
        "'" + declared.toKorean() + "' 타입 변수 '" + name + "'에 '" + value.toKorean() + "' 값을 대입할 수 없습니다.");
}

void TypeChecker::warnUnknownName(const std::string& name) {
    if (!hasImports_ && !isDeclaredLater(name)) {
        warn(currentLine_, "TC006", withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다.");
    }
}

void TypeChecker::error(long long line, const std::string& code, const std::string& msg) {
    diagnostics_.push_back(TypeDiagnostic{line, 0, Severity::ERROR, code, msg});
}

void TypeChecker::warn(long long line, const std::string& code, const std::string& msg) {
    diagnostics_.push_back(TypeDiagnostic{line, 0, Severity::WARNING, code, msg});
}

std::shared_ptr<Type> TypeChecker::typeFromToken(const std::shared_ptr<Token>& tok, bool optional) {
    std::shared_ptr<Type> base;
    if (!tok) {
        base = makeAny();
    } else {
        switch (tok->type) {
        case TokenType::정수: base = makePrim(ObjectType::INTEGER); break;
        case TokenType::실수: base = makePrim(ObjectType::FLOAT); break;
        case TokenType::문자: base = makePrim(ObjectType::STRING); break;
        case TokenType::논리: base = makePrim(ObjectType::BOOLEAN); break;
        case TokenType::배열: base = makePrim(ObjectType::ARRAY); break;
        case TokenType::사전: base = makePrim(ObjectType::HASH_MAP); break;
        case TokenType::IDENTIFIER: {
            // 클래스 이름 표기 = 인스턴스 타입 (Phase B-2 spec D5). 미등록이면 AnyType.
            auto found = classTypes_.find(tok->text);
            base = (found != classTypes_.end()) ? instanceTypeOf(tok->text) : makeAny();
            break;
        }
        default: base = makeAny(); break;
        }
    }
    return optional ? makeOptional(std::move(base)) : base;
}

void TypeChecker::registerBuiltins() {
    for (const auto& sig : kBuiltinSignatures) {
        auto ret = sig.use == BuiltinUse::Raises ? makeNever() : sig.retIsAny ? makeAny() : makePrim(sig.retKind);
        globalTypes_[sig.name] =
            makeBuiltin(sig.name, sig.minArity, sig.maxArity, sig.skipArgTypeCheck, std::move(ret));
    }
    // 고차 함수 특수 연산자 — BuiltinRegistry 밖에서 evaluator/VM이 직접 처리하지만
    // CallExpression의 식별자로 파싱되므로 TC006 오탐 방지를 위해 등록 (evaluator.cpp 실측 arity).
    globalTypes_["매핑"] = makeBuiltin("매핑", 2, 2, true, makePrim(ObjectType::ARRAY));
    globalTypes_["걸러내기"] = makeBuiltin("걸러내기", 2, 2, true, makePrim(ObjectType::ARRAY));
    globalTypes_["줄이기"] = makeBuiltin("줄이기", 3, 3, true, makeAny());
}
