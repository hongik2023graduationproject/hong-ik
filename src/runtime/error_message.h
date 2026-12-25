#ifndef ERROR_MESSAGE_H
#define ERROR_MESSAGE_H

#include "common/josa.h"
#include "common/similar_name.h"
#include "runtime/builtin_registry.h"
#include "runtime/object.h"
#include "runtime/type_names.h"
#include "runtime/value_source.h"
#include "syntax/keywords.h"
#include <algorithm>
#include <string>
#include <vector>

// VM과 평가기가 함께 쓰는 오류 문장

inline std::string intendedName(const std::string& name, const std::vector<std::string>& candidates) {
    const std::string korean = similar_name::koreanName(name);
    return korean.empty() ? similar_name::closest(name, candidates) : korean;
}

inline constexpr const char* kNoParentMessage = "'부모'는 부모 클래스가 있는 클래스 안에서만 쓸 수 있습니다.";

inline std::string unknownNameMessage(const std::string& name, const std::vector<std::string>& candidates) {
    if (name == "부모") {
        return kNoParentMessage;
    }
    const std::string head     = withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다. ";
    const std::string intended = intendedName(name, candidates);
    return intended.empty() ? head + "먼저 선언했는지, 이름이 맞는지 확인하세요."
                            : head + withJosa("'" + intended + "'", "을", "를") + " 쓰려던 건가요?";
}

inline bool isBuiltinName(const std::string& name) {
    return BuiltinRegistry::names().contains(name) || BuiltinRegistry::specialOperatorNames().contains(name);
}

inline std::vector<std::string> builtinNames() {
    std::vector<std::string> names(BuiltinRegistry::names().begin(), BuiltinRegistry::names().end());
    const auto& special = BuiltinRegistry::specialOperatorNames();
    names.insert(names.end(), special.begin(), special.end());
    return names;
}

// 값의 타입을 선언에 적는 낱말이 있는지
inline bool hasTypeWord(ObjectType type) {
    return type == ObjectType::INTEGER || type == ObjectType::FLOAT || type == ObjectType::STRING
        || type == ObjectType::BOOLEAN || type == ObjectType::ARRAY || type == ObjectType::HASH_MAP;
}

inline bool isTypeWord(const std::string& name) {
    return keywords().contains(name) || name == "튜플";
}

// 선언하지 않은 이름에 값을 넣었을 때. 넣으려던 값의 타입으로 선언하는 법을 보여 준다.
inline std::string undeclaredAssignmentMessage(
    const std::string& name, ObjectType valueType, const std::vector<std::string>& candidates) {
    const std::string head     = withJosa("'" + name + "'", "은", "는") + " 선언한 적이 없는 변수입니다. ";
    const std::string intended = similar_name::closest(name, candidates);
    if (!intended.empty()) {
        return head + withJosa("'" + intended + "'", "을", "를") + " 쓰려던 건가요?";
    }
    return head + "처음 쓸 때는 '" + typeToKorean(hasTypeWord(valueType) ? valueType : ObjectType::INTEGER) + " " + name
         + " = …'처럼 타입을 앞에 적습니다.";
}

inline bool isFunctionType(ObjectType type) {
    return type == ObjectType::FUNCTION || type == ObjectType::BUILTIN_FUNCTION;
}

inline constexpr const char* kCallHint = " 함수는 이름 뒤에 괄호를 붙여 부릅니다. (예: 파이())";

inline std::string operandTypeMessage(ObjectType left, const std::string& op, ObjectType right) {
    const std::string message =
        typeToKorean(left) + " " + op + " " + typeToKorean(right) + ": 좌항과 우항의 타입을 연산할 수 없습니다.";
    if (isFunctionType(left) || isFunctionType(right)) {
        return message + kCallHint;
    }
    const bool repeatsText = op == "*"
                          && ((left == ObjectType::STRING && right == ObjectType::INTEGER)
                              || (left == ObjectType::INTEGER && right == ObjectType::STRING));
    if (repeatsText) {
        return message + " 글자를 되풀이하려면 되풀이(\"가\", 3)처럼 적으세요.";
    }
    const bool joinsText = op == "+" && (left == ObjectType::STRING) != (right == ObjectType::STRING);
    return joinsText ? message + " 글자로 이으려면 문자변환(값)이나 \"{값}\"을 쓰세요." : message;
}

// 값을 declared 타입으로 바꾸는 법. 바꿀 내장 함수가 없으면 빈 문자열
inline std::string conversionHint(const std::string& declared, ObjectType valueType) {
    if (isFunctionType(valueType)) {
        return kCallHint;
    }
    const bool isNumber  = valueType == ObjectType::INTEGER || valueType == ObjectType::FLOAT;
    const bool isText    = valueType == ObjectType::STRING;
    const bool isBoolean = valueType == ObjectType::BOOLEAN;
    const bool converts  = (declared == "정수" && (isNumber || isText || isBoolean))
                        || (declared == "실수" && (isNumber || isText))
                        || (declared == "문자" && (isNumber || isBoolean));
    return converts ? " " + declared + "변환(값)으로 바꾸세요." : "";
}

// 변수, 필드, 매개변수에 선언과 다른 타입의 값을 넣었을 때
inline std::string typeMismatchMessage(
    const std::string& name, const std::string& declared, ObjectType valueType, ValueSource source) {
    const bool isClass = !isTypeWord(declared);
    const std::string head =
        withJosa("'" + name + "'", "은", "는") + " " + (isClass ? "'" + declared + "' 타입" : declared) + "인데 ";
    const std::string value = typeToKorean(valueType);
    if (source == ValueSource::Iteration) {
        return head + "꺼낸 값은 " + value + "입니다."
             + (hasTypeWord(valueType) ? " 꺼낼 값의 타입을 적습니다. (예: 각각 " + value + " " + name + " …)" : "");
    }
    const std::string message = head + value + " 값을 넣었습니다.";
    if (declared != "실수" || valueType != ObjectType::INTEGER) {
        return message + conversionHint(declared, valueType);
    }
    return message
         + (source == ValueSource::IntegerDivision ? " 정수끼리 나누면 소수점 아래를 버립니다. "
                                                     "/ 2.0이나 / 실수변환(값)처럼 실수로 나누세요."
                                                   : " 3.0처럼 적거나 실수변환(값)으로 바꾸세요.");
}

inline std::string rangePartMessage(RangePart part, ObjectType valueType) {
    const std::string subject = part == RangePart::Start ? "반복의 시작은"
                              : part == RangePart::End   ? "반복의 끝은"
                                                         : "반복 간격은";
    return subject + " 정수여야 하는데 " + typeToKorean(valueType) + "입니다." + conversionHint("정수", valueType);
}

// 경우 1~5: 의 시작이나 끝이 숫자가 아닐 때
inline std::string caseRangeMessage(ObjectType boundType) {
    return "'경우'의 범위에는 숫자만 쓸 수 있는데 " + typeToKorean(boundType)
         + " 값이 있습니다. 다른 값은 하나씩 적습니다. (예: 경우 \"a\":)";
}

inline std::string argumentCountMessage(const std::string& callee, size_t required, size_t accepted, size_t given) {
    const std::string range =
        required == accepted ? std::to_string(accepted) : std::to_string(required) + "~" + std::to_string(accepted);
    return withJosa(callee, "은", "는") + " 인자를 " + range + "개 받는데 " + std::to_string(given)
         + "개를 넘겼습니다.";
}

// callee: 함수, 생성자, 메서드 '이름'
inline std::string argumentTypeMessage(
    const std::string& callee, size_t position, const std::string& expected, ObjectType valueType) {
    const std::string head = callee + " 인자 타입 오류: " + std::to_string(position) + "번째 인자 (";
    return valueType == ObjectType::NULL_OBJ ? head + "선택적 타입이 아닌 매개변수에 '없음' 전달)"
                                             : head + expected + " 필요, " + typeToKorean(valueType) + " 전달)";
}

inline bool isLambdaName(const std::string& name) {
    return name.empty() || name.starts_with("<");
}

// 선언한 반환 타입과 다른 값을 돌려줬을 때. 람다에는 '리턴'을 쓰지 않는다.
inline std::string returnTypeMessage(
    const std::string& functionName, const std::string& declared, ObjectType returnedType) {
    if (returnedType == ObjectType::NULL_OBJ && !isLambdaName(functionName)) {
        return withJosa(isTypeWord(declared) ? declared : "'" + declared + "' 객체", "을", "를")
             + " 돌려줘야 하는데 돌려준 값이 없습니다. '리턴 값'으로 돌려주세요.";
    }
    return "함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다. (" + declared + " 필요, "
         + typeToKorean(returnedType) + " 반환)";
}

inline std::string functionLabel(const std::string& name) {
    return isLambdaName(name) ? "함수" : "함수 '" + name + "'";
}

inline std::string unknownParentMessage(const std::string& name) {
    return "부모 클래스 " + withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다.";
}

inline std::string missingKeyMessage(const std::string& key) {
    return "사전에 키 " + withJosa("'" + key + "'", "이", "가") + " 없습니다.";
}

// '의'나 '.'으로 사전의 키를 읽으려 했을 때
inline std::string dictionaryNameMessage(
    const HashMap& map, const std::string& name, const std::vector<std::string>& candidates) {
    if (!map.pairs.contains(name) && !intendedName(name, candidates).empty()) {
        return unknownNameMessage(name, candidates);
    }
    return withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다. 사전의 값은 대괄호로 적습니다. (예: 표[\""
         + name + "\"])";
}

// 내장 함수를 점으로 부를 수 있는 값: [3, 1].정렬()
inline bool takesDotCalls(const Object& value) {
    return value.type == ObjectType::STRING || value.type == ObjectType::ARRAY || value.type == ObjectType::HASH_MAP
        || value.type == ObjectType::TUPLE;
}

// 객체가 아닌 값의 점 뒤에 적은 이름을 찾지 못했을 때. called는 괄호를 붙였는지, isDeclaredFunction은 그 이름이
// 맨 바깥에 선언한 함수인지
inline std::string noMemberMessage(const Object& owner, const std::string& name, bool called, bool isDeclaredFunction) {
    const std::string head = typeToKorean(owner.type) + "에는 " + withJosa("'" + name + "'", "이", "가") + " 없습니다.";
    if (owner.type == ObjectType::NULL_OBJ) {
        return head;
    }
    const auto byParentheses = [&](const std::string& function) {
        return head + " 함수는 " + function + "(값)처럼 부릅니다.";
    };
    if (isDeclaredFunction) {
        return byParentheses(name);
    }
    if (isBuiltinName(name)) {
        return takesDotCalls(owner)
                 ? withJosa("'" + name + "'", "은", "는") + " 함수라서 " + name + "()처럼 괄호를 붙여 부릅니다."
                 : byParentheses(name);
    }
    if (auto* map = dynamic_cast<const HashMap*>(&owner); map && !called) {
        return dictionaryNameMessage(*map, name, builtinNames());
    }
    const std::string intended = intendedName(name, builtinNames());
    if (!isBuiltinName(intended)) {
        return head;
    }
    return takesDotCalls(owner) ? head + " " + withJosa("'" + intended + "'", "을", "를") + " 쓰려던 건가요?"
                                : byParentheses(intended);
}

// 함수가 아닌 값을 불렀을 때. 이름으로 부르지 않았으면 name은 비어 있다.
inline std::string notCallableMessage(const std::string& name, ObjectType valueType) {
    const std::string type = typeToKorean(valueType);
    if (name.empty()) {
        return type + " 값은 함수로 부를 수 없습니다.";
    }
    const std::string message = withJosa("'" + name + "'", "은", "는") + " " + type
                              + (valueType == ObjectType::NULL_OBJ ? "이라서" : " 값이라서")
                              + " 함수로 부를 수 없습니다.";
    return isBuiltinName(name)
             ? message + " 내장 함수 " + withJosa("'" + name + "'", "을", "를") + " 쓰려면 변수 이름을 바꾸세요."
             : message;
}

inline std::string indexTypeMessage(const std::string& collection) {
    return collection + " 인덱스는 정수여야 합니다.";
}

inline std::string indexRangeMessage(const std::string& collection, long long index, size_t size) {
    return collection + "의 범위 밖 인덱스입니다: 인덱스 " + std::to_string(index) + ", " + collection
         + (collection == "문자열" ? " 길이 " : " 크기 ") + std::to_string(size);
}

inline constexpr const char* kDictionaryKeyMessage =
    "사전의 키는 문자열이어야 합니다. 숫자는 문자변환(값)으로 바꿔 쓰세요.";

inline constexpr const char* kLogicalOperandMessage =
    "'그리고'와 '또는'은 논리 값 사이에만 씁니다. 견줄 값이 여럿이면 하나씩 견줍니다. "
    "(예: 답 == \"가\" 또는 답 == \"나\")";

inline constexpr const char* kTooManyCallsMessage =
    "함수 호출이 너무 많이 겹쳤습니다. 멈추는 조건이 있는지 확인하세요.";

inline constexpr const char* kNotBooleanMessage =
    "'!'는 논리 값 앞에만 씁니다. 문장 전체를 뒤집으려면 괄호로 묶습니다. (예: !(명단에 \"영희\"가 포함))";

inline constexpr const char* kNotUnpackableMessage = "여러 자리에 나눠 담을 수 있는 값은 튜플과 배열입니다.";

inline std::string unpackCountMessage(size_t values, size_t targets) {
    return "값은 " + std::to_string(values) + "개인데 받을 자리는 " + std::to_string(targets) + "개입니다.";
}

#endif // ERROR_MESSAGE_H
