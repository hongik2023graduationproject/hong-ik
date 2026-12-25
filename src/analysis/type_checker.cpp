// TypeChecker — 진입점·문장 검사·스코프·진단 기록.
// 표현식 추론은 type_checker_expr.cpp, 클래스 처리는 type_checker_class.cpp 참조.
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
    globalNarrowed_.clear(); // 앞 입력이 리턴이나 오류로 끝났어도 REPL은 다음 입력을 돌린다.
    shownStatement_ = nullptr;
    if (program && !program->statements.empty()) {
        shownStatement_ = program->statements.back().get();
        checkStatements(program->statements);
    }
    return Result{diagnostics_};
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
    for (const auto& statement : statements) {
        checkStatement(statement);
    }
    namesInBlocks_.pop_back();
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
        // 재대입은 좁힘을 해제하고 원(선언) 타입 기준으로 검사 (spec D3)
        auto valueType = inferExpression(assign->value);
        forgetNarrowing(assign->name);
        auto existing = lookup(assign->name);
        if (!existing) {
            warnUnknownName(assign->name);
        } else if (!existing->isAssignableFrom(*valueType)) {
            warn(currentLine_, "TC002",
                 "'" + existing->toKorean() + "' 타입 변수 '" + assign->name + "'에 '"
                     + valueType->toKorean() + "' 값을 대입할 수 없습니다.");
        }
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
        auto whenTrue  = narrowingsWhen(ifStmt->condition, true);
        auto whenFalse = narrowingsWhen(ifStmt->condition, false);
        auto afterThen = checkBranch(std::move(whenTrue), ifStmt->consequence);
        auto afterElse = checkBranch(std::move(whenFalse), ifStmt->then);
        // 한쪽이 늘 빠져나가면 아래 문장에는 다른 쪽을 지나서만 온다.
        if (alwaysLeaves(ifStmt->consequence.get())) {
            currentNarrowings().merge(afterElse);
        }
        if (alwaysLeaves(ifStmt->then.get())) {
            currentNarrowings().merge(afterThen);
        }
        return;
    }

    if (auto* whileStmt = dynamic_cast<WhileStatement*>(stmt.get())) {
        inferExpression(whileStmt->condition);
        // 런타임은 반복마다 새 env — 체커는 단일 블록 스코프로 근사
        auto whenTrue = narrowingsWhen(whileStmt->condition, true);
        pushScope();
        currentNarrowings() = std::move(whenTrue);
        checkFlowBody(whileStmt->body);
        popScope();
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
        checkFlowBody(forEach->body);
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
        checkFlowBody(forRange->body);
        popScope();
        return;
    }

    if (auto* tryCatch = dynamic_cast<TryCatchStatement*>(stmt.get())) {
        pushScope();  // 블록 스코프 (런타임 일관성 D2 통일 이후)
        tryDepth_++;
        checkFlowBody(tryCatch->tryBody);
        tryDepth_--;
        popScope();
        pushScope();
        declare(tryCatch->errorName, makeAny());
        checkStatement(tryCatch->catchBody);
        popScope();
        return;
    }

    if (auto* match = dynamic_cast<MatchStatement*>(stmt.get())) {
        inferExpression(match->subject);
        for (size_t i = 0; i < match->caseValues.size(); i++) {
            inferExpression(match->caseValues[i]);
            pushScope();
            currentNarrowings() = narrowingsInCase(match->subject.get(), match->caseValues[i].get());
            inferExpression(match->caseGuards[i]);
            checkBranch(narrowingsWhen(match->caseGuards[i], true), match->caseBodies[i]);
            popScope();
        }
        checkBranch({}, match->defaultBody);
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
    auto* instance  = dynamic_cast<InstanceType*>(objectType.get());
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

    pushScope();
    for (size_t i = 0; i < paramNames.size(); i++) {
        declare(paramNames[i], params[i]);
    }
    for (const auto& defaultValue : fn.defaultValues) {
        inferExpression(defaultValue);
    }
    auto prevReturnType = currentReturnType_;
    auto prevFunctionName = currentFunctionName_;
    currentReturnType_ = ret;
    currentFunctionName_ = fn.name;
    functionDepth_++;
    checkFlowBody(fn.body);
    functionDepth_--;
    currentReturnType_ = prevReturnType;
    currentFunctionName_ = prevFunctionName;
    popScope();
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
    const auto findIn = [&](const TypesByName& narrowed, const TypesByName& vars) -> std::shared_ptr<Type> {
        if (auto found = narrowed.find(name); found != narrowed.end()) {
            return found->second;
        }
        auto found = vars.find(name);
        return found == vars.end() ? nullptr : found->second;
    };
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        if (auto type = findIn(it->narrowed, it->vars)) {
            return type;
        }
    }
    return findIn(globalNarrowed_, globalTypes_);
}

TypeChecker::TypesByName& TypeChecker::narrowingsAt(size_t depth) {
    return depth == 0 ? globalNarrowed_ : scopes_[depth - 1].narrowed;
}

TypeChecker::TypesByName& TypeChecker::currentNarrowings() {
    return narrowingsAt(scopes_.size());
}

// 안쪽 스코프부터 그 이름을 선언한 스코프까지 푼다. 더 바깥의 같은 이름은 다른 변수다.
void TypeChecker::forgetNarrowing(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        it->narrowed.erase(name);
        if (it->vars.contains(name)) {
            return;
        }
    }
    globalNarrowed_.erase(name);
}

TypeChecker::TypesByName TypeChecker::checkBranch(TypesByName narrowed, const std::shared_ptr<BlockStatement>& body) {
    // 늘 빠져나가는 본문에서 다시 대입한 값은 아래 문장에 닿지 않는다.
    std::vector<TypesByName> kept;
    if (alwaysLeaves(body.get())) {
        for (size_t depth = flowDepth_; depth <= scopes_.size(); depth++) {
            kept.push_back(narrowingsAt(depth));
        }
    }
    pushScope();
    currentNarrowings() = std::move(narrowed);
    checkStatement(body);
    auto scope = std::move(scopes_.back());
    popScope();
    for (const auto& [name, type] : scope.vars) {
        scope.narrowed.erase(name);
    }
    for (size_t i = 0; i < kept.size(); i++) {
        narrowingsAt(flowDepth_ + i) = std::move(kept[i]);
    }
    return scope.narrowed;
}

void TypeChecker::checkFlowBody(const std::shared_ptr<BlockStatement>& body) {
    const size_t outerDepth = std::exchange(flowDepth_, scopes_.size());
    checkStatement(body);
    flowDepth_ = outerDepth;
}

// 실행이 이 문장 다음으로 넘어가지 않는가? 리턴·계속·중단·오류내기로 늘 끝나는 본문을 찾는다.
bool TypeChecker::alwaysLeaves(const Statement* statement) {
    if (dynamic_cast<const ReturnStatement*>(statement) || dynamic_cast<const BreakStatement*>(statement)
        || dynamic_cast<const ContinueStatement*>(statement)) {
        return true;
    }
    if (auto* expression = dynamic_cast<const ExpressionStatement*>(statement)) {
        auto* call   = dynamic_cast<const CallExpression*>(expression->expression.get());
        auto* callee = call ? dynamic_cast<const IdentifierExpression*>(call->function.get()) : nullptr;
        auto type    = callee ? lookup(callee->name) : nullptr;
        auto* raises = dynamic_cast<const BuiltinFunctionType*>(type.get());
        return raises && dynamic_cast<const NeverType*>(raises->ret.get());
    }
    if (auto* block = dynamic_cast<const BlockStatement*>(statement)) {
        return std::any_of(block->statements.begin(), block->statements.end(),
            [this](const auto& inner) { return alwaysLeaves(inner.get()); });
    }
    if (auto* branch = dynamic_cast<const IfStatement*>(statement)) {
        return alwaysLeaves(branch->consequence.get()) && alwaysLeaves(branch->then.get());
    }
    if (auto* attempt = dynamic_cast<const TryCatchStatement*>(statement)) {
        return alwaysLeaves(attempt->tryBody.get()) && alwaysLeaves(attempt->catchBody.get());
    }
    if (auto* match = dynamic_cast<const MatchStatement*>(statement)) {
        return alwaysLeaves(match->defaultBody.get())
            && std::all_of(match->caseBodies.begin(), match->caseBodies.end(),
                [this](const auto& body) { return alwaysLeaves(body.get()); });
    }
    return false;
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
