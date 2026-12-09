#ifndef UTF8_UTILS_H
#define UTF8_UTILS_H

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace utf8 {

inline size_t characterLengthAt(const std::string& text, size_t position) {
    const auto leadByte = static_cast<unsigned char>(text[position]);
    size_t length       = 1;
    if ((leadByte & 0xE0) == 0xC0) {
        length = 2;
    } else if ((leadByte & 0xF0) == 0xE0) {
        length = 3;
    } else if ((leadByte & 0xF8) == 0xF0) {
        length = 4;
    }
    return std::min(length, text.size() - position);
}

inline std::vector<std::string> toCodePoints(const std::string& text) {
    std::vector<std::string> codePoints;
    for (size_t position = 0; position < text.size();) {
        const size_t length = characterLengthAt(text, position);
        codePoints.push_back(text.substr(position, length));
        position += length;
    }
    return codePoints;
}

inline size_t codePointCount(const std::string& text) {
    size_t count = 0;
    for (size_t position = 0; position < text.size(); position += characterLengthAt(text, position)) {
        ++count;
    }
    return count;
}

inline std::string nthCodePoint(const std::string& text, size_t n) {
    size_t count = 0;
    for (size_t position = 0; position < text.size(); ++count) {
        const size_t length = characterLengthAt(text, position);
        if (count == n) {
            return text.substr(position, length);
        }
        position += length;
    }
    throw std::out_of_range("UTF-8 문자열의 범위 밖 인덱스입니다.");
}

inline std::string reverseCodePoints(const std::string& text) {
    auto codePoints = toCodePoints(text);
    std::string reversed;
    for (auto it = codePoints.rbegin(); it != codePoints.rend(); ++it) {
        reversed += *it;
    }
    return reversed;
}

inline std::string substringCodePoints(const std::string& text, size_t start, size_t end) {
    auto codePoints = toCodePoints(text);
    end             = std::min(end, codePoints.size());
    std::string substring;
    for (size_t index = start; index < end; ++index) {
        substring += codePoints[index];
    }
    return substring;
}

inline bool startsWithStr(const std::string& text, const std::string& prefix) {
    return prefix.size() <= text.size() && text.compare(0, prefix.size(), prefix) == 0;
}

inline bool endsWithStr(const std::string& text, const std::string& suffix) {
    return suffix.size() <= text.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace utf8

#endif // UTF8_UTILS_H
