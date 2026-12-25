// TypeChecker — 표현식 추론 (inferExpression 계열). spec 1.1.2/1.3/D2/D3/부록 A.
#include "analysis/type_checker.h"
#include "analysis/type_checker_util.h"
#include "runtime/builtin_registry.h"
#include "syntax/interpolation.h"
#include "syntax/particles.h"

#include <climits>
#include <sstream>

using type_checker_util::isNumeric;
using type_checker_util::isPrimKind;
using type_checker_util::nodeLine;

namespace {

    // 문자열 리터럴의 이스케이프를 푼 글. 다른 식이면 nullptr
    const std::string* literalText(const Expression* expression) {
        if (auto* text = dynamic_cast<const StringLiteral*>(expression)) {
            return &text->token->text;
        }
        auto* interpolated = dynamic_cast<const InterpolatedStringLiteral*>(expression);
        return interpolated ? &interpolated->token->text : nullptr;
    }

    // 받은 함수를 부르는 내장 함수인가?
    bool runsGivenFunction(const std::string& builtin) {
        return builtin == "정렬" || BuiltinRegistry::specialOperatorNames().contains(builtin);
    }

    std::vector<std::string> wordsIn(const std::string& text) {
        std::istringstream stream(text);
        std::vector<std::string> words;
        for (std::string word; stream >> word;) {
            words.push_back(word);
        }
        return words;
    }

} // namespace

// "{명단을 ", "로 합치기}": 보간 안에 쓴 따옴표에서 문자열이 끊겨 조사로 부르는 문장이 두 글로 갈라졌다.
void TypeChecker::checkCutInterpolation(const Expression* left, const Expression* right) {
    while (auto* infix = dynamic_cast<const InfixExpression*>(left)) {
        left = infix->right.get();
    }
    const std::string* before = literalText(left);
    const std::string* after  = literalText(right);
    if (!before || !after) {
        return;
    }
    const auto head  = wordsIn(interpolation::unclosedText(*before).value_or(""));
    const auto close = after->find('}');
    if (head.empty() || !particles::endsWithParticle(head.back()) || close == std::string::npos) {
        return;
    }
    const auto tail = wordsIn(after->substr(0, close));
    if (tail.size() < 2 || particles::canonical(tail.front()).empty()) {
        return;
    }
    const auto function = lookup(tail.back());
    if (dynamic_cast<BuiltinFunctionType*>(function.get()) || dynamic_cast<FunctionType*>(function.get())) {
        warn(currentLine_, "TC704", interpolation::kQuoteAdvice);
    }
}

std::shared_ptr<Type> TypeChecker::inferExpression(const std::shared_ptr<Expression>& expr) {
    if (!expr) {
        return makeAny();
    }
    if (long long line = nodeLine(expr.get()); line > 0) {
        currentLine_ = line;
    }

    if (auto* unpacked = dynamic_cast<UnpackedElement*>(expr.get())) {
        return unpackedTypes_.at(unpacked->index);
    }

    // ---- 리터럴 (spec D2.2: 컬렉션은 원소 타입 무시, 평면 처리) ----
    if (dynamic_cast<IntegerLiteral*>(expr.get())) return makePrim(ObjectType::INTEGER);
    if (dynamic_cast<FloatLiteral*>(expr.get())) return makePrim(ObjectType::FLOAT);
    if (dynamic_cast<StringLiteral*>(expr.get())) return makePrim(ObjectType::STRING);
    if (auto* interpolated = dynamic_cast<InterpolatedStringLiteral*>(expr.get())) {
        // "글자{식}" — 보간 식은 어떤 타입이든 문자열로 바뀐다. 식 내부 진단(미정의 식별자 등)만 수집.
        for (const auto& part : interpolated->expressions) {
            inferExpression(part);
        }
        return makePrim(ObjectType::STRING);
    }
    if (dynamic_cast<BooleanLiteral*>(expr.get())) return makePrim(ObjectType::BOOLEAN);
    if (dynamic_cast<NullLiteral*>(expr.get())) return makePrim(ObjectType::NULL_OBJ);

    if (auto* array = dynamic_cast<ArrayLiteral*>(expr.get())) {
        for (const auto& elem : array->elements) {
            inferExpression(elem);  // 원소 타입은 버리고 내부 진단만 수집
        }
        return makePrim(ObjectType::ARRAY);
    }
    if (auto* hashmap = dynamic_cast<HashMapLiteral*>(expr.get())) {
        for (const auto& key : hashmap->keys) inferExpression(key);
        for (const auto& value : hashmap->values) inferExpression(value);
        return makePrim(ObjectType::HASH_MAP);
    }
    if (auto* tuple = dynamic_cast<TupleLiteral*>(expr.get())) {
        for (const auto& elem : tuple->elements) {
            inferExpression(elem);
        }
        return makePrim(ObjectType::TUPLE);
    }

    // ---- 식별자 (TC006) ----
    if (auto* ident = dynamic_cast<IdentifierExpression*>(expr.get())) {
        if (auto found = lookup(ident->name)) {
            return found;
        }
        warnUnknownName(ident->name);
        if (hasImports_ || isDeclaredLater(ident->name)) {
            return makeAny();
        }
        return makeNever();  // cascade 진단 차단 (spec 1.1.2)
    }

    // ---- 연산자/접근 ----
    if (auto* infix = dynamic_cast<InfixExpression*>(expr.get())) {
        return inferInfixExpression(*infix);
    }
    if (auto* prefix = dynamic_cast<PrefixExpression*>(expr.get())) {
        auto right = inferExpression(prefix->right);
        return prefix->token->type == TokenType::MINUS && isNumeric(*right) ? right : makeAny();
    }
    if (auto* postfix = dynamic_cast<PostfixExpression*>(expr.get())) {
        inferExpression(postfix->left);
        return makeAny();
    }
    if (auto* call = dynamic_cast<CallExpression*>(expr.get())) {
        return inferCallExpression(*call);
    }
    if (auto* methodCall = dynamic_cast<MethodCallExpression*>(expr.get())) {
        auto objectType = inferExpression(methodCall->object);
        std::vector<std::shared_ptr<Type>> argTypes;
        argTypes.reserve(methodCall->arguments.size());
        for (const auto& arg : methodCall->arguments) {
            argTypes.push_back(inferExpression(arg));
        }
        if (!dynamic_cast<PrimType*>(objectType.get()) || runsGivenFunction(methodCall->method)) {
            forgetValuesAfterCall();
        }
        if (auto* opt = dynamic_cast<OptionalType*>(objectType.get())) {
            warnUnresolvedOptional(*opt);  // TC501: 멤버 접근 좌항
            return makeAny();
        }
        auto* inst = dynamic_cast<InstanceType*>(objectType.get());
        if (!inst || !findClassInfo(inst->className)) {
            // Any/내장 타입 메서드 체이닝(evaluator methodMap) 등 — Phase B-2 침묵
            return makeAny();
        }
        if (methodCall->method == "생성") {
            return makeAny(); // 부모.생성(…)
        }
        auto method = lookupMethod(inst->className, methodCall->method);
        if (!method) {
            if (lookupField(inst->className, methodCall->method)) {
                return makeAny(); // 함수를 담은 필드
            }
            warnUnknownMember(inst->className, methodCall->method);
            return makeNever();
        }
        checkCallArguments(*method, methodCall->method, argTypes);
        return method->ret;
    }
    if (auto* possessive = dynamic_cast<PossessiveExpression*>(expr.get())) {
        return inferPossessive(*possessive);
    }
    if (auto* member = dynamic_cast<MemberAccessExpression*>(expr.get())) {
        auto objectType = inferExpression(member->object);
        if (auto* opt = dynamic_cast<OptionalType*>(objectType.get())) {
            warnUnresolvedOptional(*opt);  // TC501: 멤버 접근 좌항 (inner로 진행)
            return makeAny();
        }
        if (auto* inst = dynamic_cast<InstanceType*>(objectType.get())) {
            if (auto fieldType = lookupField(inst->className, member->member)) {
                // 바로 쓰는 필드는 확인했는지 따지지 않는다. Optional을 벗겨 거짓 경고를 막는다.
                auto* optional = dynamic_cast<OptionalType*>(fieldType.get());
                return optional ? optional->inner : fieldType;
            }
            if (lookupMethod(inst->className, member->member)) {
                return makeAny();  // 호출 없는 메서드 참조 — Phase B-2는 Any
            }
            if (findClassInfo(inst->className)) {  // 정보 없는 클래스는 침묵
                warnUnknownMember(inst->className, member->member);
                return makeNever();
            }
        }
        return makeAny();
    }
    if (auto* index = dynamic_cast<IndexExpression*>(expr.get())) {
        auto collectionType = inferExpression(index->name);
        if (auto* opt = dynamic_cast<OptionalType*>(collectionType.get())) {
            warnUnresolvedOptional(*opt);  // TC501: 인덱스 접근 좌항
        }
        inferExpression(index->index);
        return makeAny();
    }
    if (auto* slice = dynamic_cast<SliceExpression*>(expr.get())) {
        inferExpression(slice->object);
        inferExpression(slice->start);
        inferExpression(slice->end);
        return makeAny();
    }

    if (auto* lambda = dynamic_cast<LambdaExpression*>(expr.get())) {
        warnRepeatedParameters(lambda->parameters);
    }
    // Lambda/패턴 표현식 등: 분석 불가 처리
    return makeAny();
}

// spec 부록 A.2 — 실측(2026-06-11) 기반 결과 타입 추론. 진단(TC601)은 부록 A.1 규칙.
std::shared_ptr<Type> TypeChecker::inferInfixExpression(InfixExpression& infix) {
    auto left = inferExpression(infix.left);
    const TokenType op = infix.token ? infix.token->type : TokenType::ILLEGAL;
    // &&의 오른쪽은 왼쪽이 참일 때, ||의 오른쪽은 거짓일 때만 계산한다.
    pushScope();
    if (op == TokenType::LOGICAL_AND || op == TokenType::LOGICAL_OR) {
        scopes_.back().narrowed = narrowingsWhen(infix.left, op == TokenType::LOGICAL_AND);
    }
    const long long callsBefore = callsSeen_;
    auto right                  = inferExpression(infix.right);
    if (callsSeen_ != callsBefore) {
        callsOnRight_.insert(&infix);
    }
    popScope();
    checkCutInterpolation(infix.left.get(), infix.right.get());
    if (dynamic_cast<NeverType*>(left.get()) || dynamic_cast<NeverType*>(right.get())) {
        return makeNever();  // cascade (spec 1.1.2)
    }

    const bool numPair = isNumeric(*left) && isNumeric(*right);
    const bool intPair = isPrimKind(*left, ObjectType::INTEGER) && isPrimKind(*right, ObjectType::INTEGER);
    const bool strPair = isPrimKind(*left, ObjectType::STRING) && isPrimKind(*right, ObjectType::STRING);
    const bool boolPair = isPrimKind(*left, ObjectType::BOOLEAN) && isPrimKind(*right, ObjectType::BOOLEAN);
    // TC601은 실측 범위(PrimType 쌍)에서만 발화 — Function/Class/Builtin 등은 면제 (부록 A.1)
    const bool bothPrim = dynamic_cast<PrimType*>(left.get()) && dynamic_cast<PrimType*>(right.get());
    const std::string opText = infix.token ? infix.token->text : "?";

    // ==/!=: 항상 논리, TC501 면제 (null 체크 패턴 — spec 3).
    // 허용: 숫자쌍, 문자쌍, 논리쌍, 한쪽이 없음. 그 외 PrimType 쌍은 TC601 (예: 배열 == 배열).
    if (op == TokenType::EQUAL || op == TokenType::NOT_EQUAL) {
        if (bothPrim) {
            const bool nullSide = isPrimKind(*left, ObjectType::NULL_OBJ)
                                  || isPrimKind(*right, ObjectType::NULL_OBJ);
            const bool collectionPair = left->equals(*right)
                                     && (isPrimKind(*left, ObjectType::ARRAY) || isPrimKind(*left, ObjectType::TUPLE)
                                         || isPrimKind(*left, ObjectType::HASH_MAP));
            if (!nullSide && !numPair && !strPair && !boolPair && !collectionPair) {
                warnBinaryIncompatible(opText, *left, *right);
            }
        }
        return makePrim(ObjectType::BOOLEAN);
    }
    // Optional 피연산자: TC501 우선 (TC601 미발화), 결과 Any (Phase A 유지)
    if (auto* opt = dynamic_cast<OptionalType*>(left.get())) {
        warnUnresolvedOptional(*opt);
        return makeAny();
    }
    if (auto* opt = dynamic_cast<OptionalType*>(right.get())) {
        warnUnresolvedOptional(*opt);
        return makeAny();
    }

    switch (op) {
    case TokenType::PLUS:
        if (intPair) return makePrim(ObjectType::INTEGER);
        if (numPair) return makePrim(ObjectType::FLOAT);
        if (strPair) return makePrim(ObjectType::STRING);
        if (isPrimKind(*left, ObjectType::ARRAY) && isPrimKind(*right, ObjectType::ARRAY)) {
            return makePrim(ObjectType::ARRAY);
        }
        if (bothPrim) warnBinaryIncompatible(opText, *left, *right);
        return makeAny();
    case TokenType::MINUS:
    case TokenType::ASTERISK:
    case TokenType::SLASH:
    case TokenType::PERCENT:
    case TokenType::POWER:
        if (intPair) return makePrim(ObjectType::INTEGER);
        if (numPair) return makePrim(ObjectType::FLOAT);
        if (bothPrim) warnBinaryIncompatible(opText, *left, *right);
        return makeAny();
    case TokenType::BITWISE_AND:
    case TokenType::BITWISE_OR:
        if (intPair) return makePrim(ObjectType::INTEGER);
        if (bothPrim) warnBinaryIncompatible(opText, *left, *right);
        return makeAny();
    case TokenType::LESS_THAN:
    case TokenType::GREATER_THAN:
    case TokenType::LESS_EQUAL:
    case TokenType::GREATER_EQUAL:
        // 문자쌍 사전순 비교는 정식 허용 (런타임 일관성 D3 — 양 백엔드 지원), 결과 논리
        if (numPair || strPair) return makePrim(ObjectType::BOOLEAN);
        if (bothPrim) warnBinaryIncompatible(opText, *left, *right);
        return makeAny();
    case TokenType::LOGICAL_AND:
    case TokenType::LOGICAL_OR:
        // 런타임 통일(D4)로 평가되는 피연산자는 양쪽 모두 논리 강제 — 좌/우항 검사 (D7)
        if (dynamic_cast<PrimType*>(left.get()) && !isPrimKind(*left, ObjectType::BOOLEAN)) {
            warnBinaryIncompatible(opText, *left, *right);
        } else if (dynamic_cast<PrimType*>(right.get()) && !isPrimKind(*right, ObjectType::BOOLEAN)) {
            warnBinaryIncompatible(opText, *left, *right);
        }
        return makePrim(ObjectType::BOOLEAN);  // 결과는 항상 논리 (D4)
    default:
        return makeAny();
    }
}

// spec 1.3 + plan Task 8: 호출 검사 (TC101/TC102)
std::shared_ptr<Type> TypeChecker::inferCallExpression(CallExpression& call) {
    std::string calleeName = "함수";
    if (auto* ident = dynamic_cast<IdentifierExpression*>(call.function.get())) {
        calleeName = ident->name;
    }
    if (!call.methodAdvice.empty() && !lookup(calleeName) && !hasImports_ && !isDeclaredLater(calleeName)) {
        auto ownerType = typeWithoutDiagnostics(call.arguments.front());
        auto* owner    = dynamic_cast<InstanceType*>(ownerType.get());
        if (owner && lookupMethod(owner->className, calleeName)) {
            warn(currentLine_, "TC006", call.methodAdvice);
            return makeNever();
        }
    }
    auto calleeType = inferExpression(call.function);

    std::vector<std::shared_ptr<Type>> argTypes;
    argTypes.reserve(call.arguments.size());
    for (const auto& arg : call.arguments) {
        argTypes.push_back(inferExpression(arg));
    }
    for (size_t i = 1; i < call.arguments.size(); i++) {
        checkCutInterpolation(call.arguments[i - 1].get(), call.arguments[i].get());
    }
    return inferCallResult(calleeName, calleeType, argTypes);
}

// 철수의 잔액: 필드나 메서드를 먼저 찾고, 없으면 함수 호출로 본다. 실행기와 같은 순서다.
std::shared_ptr<Type> TypeChecker::inferPossessive(PossessiveExpression& possessive) {
    const std::string& name = possessive.name->name;
    auto ownerType          = inferExpression(possessive.owner);
    auto* instance          = dynamic_cast<InstanceType*>(ownerType.get());
    const auto field        = instance ? lookupField(instance->className, name) : nullptr;
    if (!field && !dynamic_cast<PrimType*>(ownerType.get()) && mayCallUserCode(name)) {
        forgetValuesAfterCall();
    }
    if (auto* optional = dynamic_cast<OptionalType*>(ownerType.get())) {
        warnUnresolvedOptional(*optional);
        return makeAny();
    }
    if (dynamic_cast<AnyType*>(ownerType.get()) || dynamic_cast<NeverType*>(ownerType.get())) {
        return ownerType; // 객체일 수도 있어 어느 쪽인지 모른다
    }
    if (instance) {
        if (field) {
            auto* optional = dynamic_cast<OptionalType*>(field.get());
            return optional ? optional->inner : field;
        }
        if (auto method = lookupMethod(instance->className, name)) {
            checkCallArguments(*method, name, {});
            return method->ret;
        }
    }
    return inferCallResult(name, inferExpression(possessive.name), {ownerType});
}

bool TypeChecker::mayCallUserCode(const std::string& name) {
    const auto known = lookup(name);
    return hasImports_ || methodNames_.contains(name) || functionNames_.contains(name) || runsGivenFunction(name)
        || dynamic_cast<AnyType*>(known.get()) || dynamic_cast<FunctionType*>(known.get())
        || dynamic_cast<ClassType*>(known.get());
}

std::shared_ptr<Type> TypeChecker::inferCallResult(const std::string& calleeName,
    const std::shared_ptr<Type>& calleeType, const std::vector<std::shared_ptr<Type>>& argTypes) {
    const auto argCount = static_cast<long long>(argTypes.size());

    // 미선언(TC006 기발화) → 추가 진단 없이 차단
    if (dynamic_cast<NeverType*>(calleeType.get())) {
        return makeNever();
    }

    auto* builtin = dynamic_cast<BuiltinFunctionType*>(calleeType.get());
    // 함수 본문은 나중에 실행되므로, 아래에서 같은 이름의 함수를 선언하면 내장 함수 대신 그 함수를 부른다.
    const bool replaced = builtin && functionDepth_ > 0 && functionNames_.contains(calleeName);
    if (!builtin || replaced || runsGivenFunction(builtin->name)) {
        forgetValuesAfterCall();
    }
    if (replaced || dynamic_cast<AnyType*>(calleeType.get())) {
        return makeAny();
    }

    if (builtin) {
        if (argCount < builtin->minArity || argCount > builtin->maxArity) {
            std::string expected = builtin->minArity == builtin->maxArity
                                       ? std::to_string(builtin->minArity) + "개의"
                                       : (builtin->maxArity == INT_MAX
                                              ? "최소 " + std::to_string(builtin->minArity) + "개의"
                                              : std::to_string(builtin->minArity) + "~"
                                                    + std::to_string(builtin->maxArity) + "개의");
            warn(currentLine_, "TC101",
                 "함수 '" + builtin->name + "'는 " + expected + " 매개변수를 받지만 "
                     + std::to_string(argCount) + "개가 전달되었습니다.");
        }
        // Phase A: 전 빌트인 skipArgTypeCheck=true (spec D2.1) — 인자 타입 검사 생략
        return builtin->ret;
    }

    if (auto* func = dynamic_cast<FunctionType*>(calleeType.get())) {
        checkCallArguments(*func, calleeName, argTypes);
        return func->ret;
    }

    if (auto* cls = dynamic_cast<ClassType*>(calleeType.get())) {
        // 생성자 호출: 인자 개수만 검사, 결과는 해당 클래스의 InstanceType (spec D5)
        if (argCount < cls->constructorRequired || argCount > cls->constructorArity) {
            const std::string expected =
                cls->constructorRequired == cls->constructorArity
                    ? std::to_string(cls->constructorArity)
                    : std::to_string(cls->constructorRequired) + "~" + std::to_string(cls->constructorArity);
            warn(currentLine_, "TC101",
                "함수 '" + cls->name + "'는 " + expected + "개의 매개변수를 받지만 " + std::to_string(argCount)
                    + "개가 전달되었습니다.");
        }
        return instanceTypeOf(cls->name);
    }

    return makeAny();
}

// 사용자 함수/메서드 공용 인자 검사 (TC101/TC102) — spec 1.3 의사코드의 FunctionType 분기
void TypeChecker::checkCallArguments(const FunctionType& func, const std::string& calleeName,
                                     const std::vector<std::shared_ptr<Type>>& argTypes) {
    const auto argCount = static_cast<long long>(argTypes.size());
    long long required = 0;
    for (size_t i = 0; i < func.params.size(); i++) {
        if (i >= func.paramHasDefault.size() || !func.paramHasDefault[i]) {
            required++;
        }
    }
    const auto maxParams = static_cast<long long>(func.params.size());
    if (argCount < required || argCount > maxParams) {
        std::string expected = required == maxParams
                                   ? std::to_string(maxParams) + "개의"
                                   : std::to_string(required) + "~" + std::to_string(maxParams)
                                         + "개의";
        warn(currentLine_, "TC101",
             "함수 '" + calleeName + "'는 " + expected + " 매개변수를 받지만 "
                 + std::to_string(argCount) + "개가 전달되었습니다.");
        return;
    }
    for (long long i = 0; i < argCount; i++) {
        if (!func.params[i]->isAssignableFrom(*argTypes[i])) {
            std::string paramName = i < static_cast<long long>(func.paramNames.size())
                                        ? func.paramNames[i]
                                        : std::to_string(i + 1) + "번째";
            warn(currentLine_, "TC102",
                 "함수 '" + calleeName + "'의 매개변수 '" + paramName + "'는 '"
                     + func.params[i]->toKorean() + "' 타입이지만 '" + argTypes[i]->toKorean()
                     + "' 값이 전달되었습니다.");
        }
    }
}

// spec D3: 이름이나 한 단계 필드와 '없음'의 ==/!= 비교를 &&, ||, !로 이은 조건을 읽는다.
TypeChecker::Narrowings TypeChecker::narrowingsWhen(const std::shared_ptr<Expression>& condition, bool holds) {
    if (auto* prefix = dynamic_cast<PrefixExpression*>(condition.get())) {
        return prefix->token->type == TokenType::BANG ? narrowingsWhen(prefix->right, !holds) : Narrowings{};
    }
    auto* infix = dynamic_cast<InfixExpression*>(condition.get());
    if (!infix || !infix->token) {
        return {};
    }
    // a && b가 참이면 둘 다 참이고, a || b가 거짓이면 둘 다 거짓이다.
    if (infix->token->type == (holds ? TokenType::LOGICAL_AND : TokenType::LOGICAL_OR)) {
        auto narrowed = narrowingsWhen(infix->left, holds);
        if (callsOnRight_.contains(infix)) {
            std::erase_if(narrowed, [](const auto& entry) { return entry.first.starts_with('.'); });
        }
        narrowed.merge(narrowingsWhen(infix->right, holds));
        return narrowed;
    }
    if (infix->token->type != (holds ? TokenType::NOT_EQUAL : TokenType::EQUAL)) {
        return {};
    }

    const bool nullLeft  = dynamic_cast<NullLiteral*>(infix->left.get()) != nullptr;
    const bool nullRight = dynamic_cast<NullLiteral*>(infix->right.get()) != nullptr;
    if (nullLeft == nullRight) {
        return {};
    }
    const Expression* checked = nullRight ? infix->left.get() : infix->right.get();
    if (const auto place = fieldPlace(checked); !place.empty()) {
        return {{place, {makeAny(), true}}};
    }
    auto* ident = dynamic_cast<const IdentifierExpression*>(checked);
    if (!ident || !dynamic_cast<OptionalType*>(declaredType(ident->name).get())) {
        return {};
    }
    auto type      = lookup(ident->name);
    auto* optional = dynamic_cast<OptionalType*>(type.get());
    return {{ident->name, {optional ? optional->inner : type}}};
}

TypeChecker::Narrowings TypeChecker::narrowingsInCase(const Expression* subject, const Expression* caseValue) {
    auto* name = dynamic_cast<const IdentifierExpression*>(subject);
    auto type  = name ? lookup(name->name) : nullptr;
    if (!type) {
        return {};
    }
    if (auto* optional = dynamic_cast<OptionalType*>(type.get())) {
        type = optional->inner;
    }

    if (auto* pattern = dynamic_cast<const TypePatternExpression*>(caseValue)) {
        return {{name->name, {typeFromToken(pattern->typeToken, false)}}};
    }
    auto* value = dynamic_cast<const IdentifierExpression*>(caseValue);
    if (!value) {
        return {};
    }
    auto known = lookup(value->name);
    if (!known) {
        return {{name->name, {makeAny()}}}; // 가져온 클래스일 수 있다.
    }
    auto* cls = dynamic_cast<ClassType*>(known.get());
    if (!cls) {
        return {};
    }
    auto matched = instanceTypeOf(cls->name);
    return {{name->name, {matched->isAssignableFrom(*type) ? type : matched}}};
}

void TypeChecker::warnUnresolvedOptional(const OptionalType& opt) {
    warn(
        currentLine_, "TC501", "'" + opt.toKorean() + "' 값은 '없음'일 수 있습니다. '!= 없음'으로 확인한 뒤에 쓰세요.");
}

void TypeChecker::warnBinaryIncompatible(const std::string& opText, const Type& left,
                                         const Type& right) {
    warn(currentLine_, "TC601",
         "연산자 '" + opText + "'를 '" + left.toKorean() + "'과(와) '" + right.toKorean()
             + "' 타입에 적용할 수 없습니다.");
}
