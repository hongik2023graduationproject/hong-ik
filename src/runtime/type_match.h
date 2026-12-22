#ifndef TYPE_MATCH_H
#define TYPE_MATCH_H

#include "runtime/object.h"
#include "runtime/type_names.h"
#include <string>

// 값이 선언된 타입 이름에 맞는지. 클래스는 자손 인스턴스도 받는다. '없음'과 '?'는 부르는 쪽이 다룬다.
inline bool matchesTypeName(const Object& value, const std::string& typeName) {
    if (auto* instance = dynamic_cast<const Instance*>(&value)) {
        return instance->isA(typeName);
    }
    return declTypeMatches(typeName, value.type);
}

namespace assignment_error {
    inline constexpr const char* kDeclaration = "선언에서 자료형과 값의 타입이 일치하지 않습니다.";
    inline constexpr const char* kAssignment  = "값의 형식이 변수의 형식과 일치하지 않습니다.";
    inline constexpr const char* kNull        = "선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.";
    inline constexpr const char* kUndeclared  = "선언되지 않은 변수명입니다: ";
    inline constexpr const char* kRedeclared  = "이미 선언된 변수명입니다: ";
} // namespace assignment_error

#endif // TYPE_MATCH_H
