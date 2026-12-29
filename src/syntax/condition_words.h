#pragma once

#include "syntax/endings.h"
#include "syntax/token_type.h"
#include <array>
#include <optional>
#include <string>
#include <utility>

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

    // 조건을 마치는 서술어. 어미는 endings.h의 규칙으로 붙인다.
    struct Predicate {
        std::string plain; // 크다면. 파서가 읽는 꼴이다
        endings::Forms forms;

        // '있는 동안'처럼 '는'을 붙이는 서술어면 takesNeun
        Predicate(std::string plain, const std::string& stem, bool takesNeun = false)
            : plain(std::move(plain)), forms(endings::of(stem)) {
            if (takesNeun) {
                forms.modifier = stem + "는";
            }
        }

        bool has(const std::string& word) const {
            return word == plain || word == forms.when || word == forms.link || word == forms.either
                || word == forms.modifier;
        }
    };

    inline const std::array<Predicate, 8>& predicates() {
        static const std::array<Predicate, 8> kPredicates = {{
            {"크다면", "크"},
            {"작다면", "작"},
            {"있다면", "있", true},
            {"없다면", "없", true},
            {"존재한다면", "존재하", true},
            {"아니라면", "아니"},
            {"않다면", "않"},
            {"않는다면", "않", true},
        }};
        return kPredicates;
    }

} // namespace condition
