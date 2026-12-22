#ifndef JOSA_H
#define JOSA_H

#include "common/utf8.h"
#include <cctype>
#include <string>

// 앞말에 맞는 조사를 고른다: josa("이름", "이", "가") → "이", josa("':'", "이", "가") → "이(가)".
// 문장 부호는 건너뛰고 마지막 한글 글자의 받침을 본다. 한글로 끝나지 않으면 둘을 함께 적는다.
inline std::string josa(const std::string& word, const std::string& withFinal, const std::string& withoutFinal) {
    const auto letters = utf8::toCodePoints(word);
    for (auto it = letters.rbegin(); it != letters.rend(); ++it) {
        const std::string& letter = *it;
        if (letter.size() == 1 && !std::isalnum(static_cast<unsigned char>(letter[0]))) {
            continue;
        }
        if (letter.size() != 3) {
            break;
        }
        const auto byte = [&](size_t i) { return static_cast<unsigned char>(letter[i]); };
        const int code  = ((byte(0) & 0x0F) << 12) | ((byte(1) & 0x3F) << 6) | (byte(2) & 0x3F);
        if (code < 0xAC00 || code > 0xD7A3) {
            break;
        }
        return (code - 0xAC00) % 28 != 0 ? withFinal : withoutFinal;
    }
    return withFinal + "(" + withoutFinal + ")";
}

inline std::string withJosa(const std::string& word, const std::string& withFinal, const std::string& withoutFinal) {
    return word + josa(word, withFinal, withoutFinal);
}

#endif // JOSA_H
