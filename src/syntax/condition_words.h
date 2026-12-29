#pragma once

#include "syntax/token_type.h"
#include <array>
#include <optional>
#include <string>

// 조건 문장의 비교 낱말. 토큰 단계(particles.cpp)가 활용한 꼴에서 어미를 떼어 '…다면' 꼴 하나로 남기고,
// 파서(parser_condition.cpp)가 그 꼴을 읽는다.
namespace condition {

    struct Comparison {
        TokenType op;
        const char* symbol;
    };

    // 80 이상
    inline std::optional<Comparison> bound(const std::string& word) {
        if (word == "이상") {
            return Comparison{TokenType::GREATER_EQUAL, ">="};
        }
        if (word == "이하") {
            return Comparison{TokenType::LESS_EQUAL, "<="};
        }
        if (word == "초과") {
            return Comparison{TokenType::GREATER_THAN, ">"};
        }
        if (word == "미만") {
            return Comparison{TokenType::LESS_THAN, "<"};
        }
        return std::nullopt;
    }

    // 0보다 크다면. '보다'는 토큰 단계가 뗀다.
    inline std::optional<Comparison> size(const std::string& word) {
        if (word == "크다면" || word == "크지 않다면") {
            return Comparison{TokenType::GREATER_THAN, ">"};
        }
        if (word == "작다면" || word == "작지 않다면") {
            return Comparison{TokenType::LESS_THAN, "<"};
        }
        return std::nullopt;
    }

    // 한 서술어의 네 꼴. 쓸 수 없는 꼴은 빈 문자열이다.
    struct Predicate {
        const char* plain; // 크다면:
        const char* conjunctive; // 크고
        const char* disjunctive; // 크거나
        const char* adnominal; // 큰 동안
    };

    inline constexpr std::array<Predicate, 8> kPredicates = {{
        {"크다면", "크고", "크거나", "큰"},
        {"작다면", "작고", "작거나", "작은"},
        {"있다면", "있고", "있거나", ""},
        {"없다면", "없고", "없거나", ""},
        {"존재한다면", "", "", ""},
        {"아니라면", "아니고", "아니거나", "아닌"},
        {"않다면", "않고", "않거나", "않은"},
        {"않는다면", "", "", ""},
    }};

} // namespace condition
