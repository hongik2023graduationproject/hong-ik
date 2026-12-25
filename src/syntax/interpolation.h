#ifndef INTERPOLATION_H
#define INTERPOLATION_H

#include <optional>
#include <string>

// 문자열 토큰의 글에서 보간 {식}의 자리를 찾는다. 규칙은 Parser::parseStringLiteral 위에 적었다.
namespace interpolation {

    inline constexpr const char* kQuoteAdvice =
        "보간 안에서 따옴표를 쓰려면 식을 괄호로 묶습니다. (예: \"{(명단에 \"영희\"가 포함)}\")";

    // raw[open]이 '{'일 때 짝이 맞는 '}'의 위치. 없으면 npos.
    size_t findEnd(const std::string& raw, size_t open);

    // 짝이 없는 '{' 뒤의 글: "목록: {명단을 " → "명단을 "
    std::optional<std::string> unclosedText(const std::string& raw);

} // namespace interpolation

#endif // INTERPOLATION_H
