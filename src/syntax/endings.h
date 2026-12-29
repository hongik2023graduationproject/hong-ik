#pragma once

#include "common/utf8.h"
#include <string>

// 서술어의 어간에 어미를 붙인다. 함수의 활용, 대입과 증감, 조건이 모두 이 규칙을 쓴다.
namespace endings {

    struct Forms {
        std::string link; // 줄이고
        std::string either; // 줄이거나
        std::string modifier; // 줄인
        std::string when; // 줄이면
    };

    inline bool isSyllable(const std::string& c) {
        return c.size() == 3 && c >= "가" && c <= "힣";
    }

    // 한글 음절의 종성 번호. 0은 종성 없음, 4는 ㄴ, 8은 ㄹ
    inline int finalOf(const std::string& syllable) {
        const auto byte = [&](size_t i) { return static_cast<unsigned char>(syllable[i]); };
        return ((((byte(0) & 15) << 12) | ((byte(1) & 63) << 6) | (byte(2) & 63)) - 0xAC00) % 28;
    }

    // stem은 한글 음절로 끝나야 한다
    inline Forms of(const std::string& stem) {
        constexpr int kNieun = 4;
        constexpr int kRieul = 8;
        const auto last      = utf8::toCodePoints(stem).back();
        const int final      = finalOf(last);
        if (final != 0 && final != kRieul) {
            return {stem + "고", stem + "거나", stem + "은", stem + "으면"};
        }
        const auto byte = [&](size_t i) { return static_cast<unsigned char>(last[i]); };
        const int code  = (((byte(0) & 15) << 12) | ((byte(1) & 63) << 6) | (byte(2) & 63)) + kNieun - final;
        auto modifier   = stem.substr(0, stem.size() - last.size());
        modifier += static_cast<char>(0xE0 | (code >> 12));
        modifier += static_cast<char>(0x80 | ((code >> 6) & 63));
        modifier += static_cast<char>(0x80 | (code & 63));
        return {stem + "고", stem + "거나", modifier, stem + "면"};
    }

} // namespace endings
