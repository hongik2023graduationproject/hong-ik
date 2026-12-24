#ifndef ERROR_MESSAGE_H
#define ERROR_MESSAGE_H

#include "common/josa.h"
#include "common/similar_name.h"
#include "runtime/object_type.h"
#include "runtime/type_names.h"
#include <string>
#include <vector>

// VM과 평가기가 함께 쓰는 오류 문장

inline std::string intendedName(const std::string& name, const std::vector<std::string>& candidates) {
    const std::string korean = similar_name::koreanName(name);
    return korean.empty() ? similar_name::closest(name, candidates) : korean;
}

inline std::string unknownNameMessage(const std::string& name, const std::vector<std::string>& candidates) {
    const std::string head     = withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다. ";
    const std::string intended = intendedName(name, candidates);
    return intended.empty() ? head + "먼저 선언했는지, 이름이 맞는지 확인하세요."
                            : head + withJosa("'" + intended + "'", "을", "를") + " 쓰려던 건가요?";
}

// 선언하지 않은 이름에 값을 넣었을 때. 넣으려던 값의 타입으로 선언하는 법을 보여 준다.
inline std::string undeclaredAssignmentMessage(
    const std::string& name, ObjectType valueType, const std::vector<std::string>& candidates) {
    const std::string head     = withJosa("'" + name + "'", "은", "는") + " 선언한 적이 없는 변수입니다. ";
    const std::string intended = similar_name::closest(name, candidates);
    if (!intended.empty()) {
        return head + withJosa("'" + intended + "'", "을", "를") + " 쓰려던 건가요?";
    }
    const bool hasTypeWord = valueType == ObjectType::INTEGER || valueType == ObjectType::FLOAT
                          || valueType == ObjectType::STRING || valueType == ObjectType::BOOLEAN
                          || valueType == ObjectType::ARRAY || valueType == ObjectType::HASH_MAP;
    return head + "처음 쓸 때는 '" + typeToKorean(hasTypeWord ? valueType : ObjectType::INTEGER) + " " + name
         + " = …'처럼 타입을 앞에 적습니다.";
}

inline std::string operandTypeMessage(ObjectType left, const std::string& op, ObjectType right) {
    const std::string message =
        typeToKorean(left) + " " + op + " " + typeToKorean(right) + ": 좌항과 우항의 타입을 연산할 수 없습니다.";
    const bool joinsText = op == "+" && (left == ObjectType::STRING) != (right == ObjectType::STRING);
    return joinsText ? message + " 글자로 이으려면 문자변환(값)이나 \"{값}\"을 쓰세요." : message;
}

inline std::string argumentCountMessage(const std::string& callee, size_t required, size_t accepted, size_t given) {
    const std::string range =
        required == accepted ? std::to_string(accepted) : std::to_string(required) + "~" + std::to_string(accepted);
    return withJosa(callee, "은", "는") + " 인자를 " + range + "개 받는데 " + std::to_string(given)
         + "개를 넘겼습니다.";
}

inline std::string functionLabel(const std::string& name) {
    return name.empty() || name.starts_with("<") ? "함수" : "함수 '" + name + "'";
}

inline std::string unknownParentMessage(const std::string& name) {
    return "부모 클래스 " + withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다.";
}

inline std::string missingKeyMessage(const std::string& key) {
    return "사전에 키 " + withJosa("'" + key + "'", "이", "가") + " 없습니다.";
}

inline constexpr const char* kNotBooleanMessage =
    "'!'는 논리 값 앞에만 씁니다. 문장 전체를 뒤집으려면 괄호로 묶습니다. (예: !(명단에 \"영희\"가 포함))";

inline constexpr const char* kNotUnpackableMessage = "여러 자리에 나눠 담을 수 있는 값은 튜플과 배열입니다.";

inline std::string unpackCountMessage(size_t values, size_t targets) {
    return "값은 " + std::to_string(values) + "개인데 받을 자리는 " + std::to_string(targets) + "개입니다.";
}

#endif // ERROR_MESSAGE_H
