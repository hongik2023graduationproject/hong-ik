#pragma once

#include "syntax/particles.h"

namespace word_order {

    // 한국어 어순으로 쓴 반복문의 머리를 기존 어순으로 옮긴다.
    // 3번 반복: / 정수 i를 1부터 3까지 반복: / 명단의 문자 이름마다: / … 동안 반복: / 계속 반복:
    TokenList loopsFirst(const TokenList& source);

} // namespace word_order
