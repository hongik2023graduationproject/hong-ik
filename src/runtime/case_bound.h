#pragma once

#include "syntax/token_type.h"
#include <cstdint>

// 경우 5 이상: 의 비교. 두 백엔드가 같이 쓴다.
enum class CaseBound : uint8_t { AtLeast, AtMost, Above, Below };

inline CaseBound caseBoundOf(TokenType op) {
    switch (op) {
    case TokenType::GREATER_EQUAL:
        return CaseBound::AtLeast;
    case TokenType::LESS_EQUAL:
        return CaseBound::AtMost;
    case TokenType::GREATER_THAN:
        return CaseBound::Above;
    default:
        return CaseBound::Below;
    }
}

template <typename Number>
bool withinBound(CaseBound bound, Number subject, Number limit) {
    switch (bound) {
    case CaseBound::AtLeast:
        return subject >= limit;
    case CaseBound::AtMost:
        return subject <= limit;
    case CaseBound::Above:
        return subject > limit;
    default:
        return subject < limit;
    }
}
