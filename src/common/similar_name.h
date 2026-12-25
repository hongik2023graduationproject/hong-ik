#ifndef SIMILAR_NAME_H
#define SIMILAR_NAME_H

#include "common/utf8.h"
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

// 잘못 적은 이름에서 쓰려던 이름을 짐작한다.
namespace similar_name {

    // 다른 언어에서 쓰던 문장의 첫 낱말. 비슷한 글자로는 찾을 수 없어 표로 둔다.
    inline std::string koreanKeyword(const std::string& word) {
        static const std::unordered_map<std::string, std::string> kKeywords = {
            {"if", "만약"},
            {"else", "아니면"},
            {"elif", "아니면 만약"},
            {"for", "반복"},
            {"while", "반복"},
            {"def", "함수"},
            {"function", "함수"},
            {"func", "함수"},
            {"class", "클래스"},
            {"return", "리턴"},
            {"import", "가져오기"},
            {"break", "중단"},
            {"continue", "계속"},
            {"try", "시도"},
            {"catch", "실패"},
            {"except", "실패"},
            {"int", "정수"},
            {"float", "실수"},
            {"double", "실수"},
            {"string", "문자"},
            {"bool", "논리"},
        };
        const auto found = kKeywords.find(word);
        return found == kKeywords.end() ? "" : found->second;
    }

    // 다른 언어에서 쓰던 값과 함수
    inline std::string koreanName(const std::string& word) {
        static const std::unordered_map<std::string, std::string> kNames = {
            {"print", "출력"},
            {"println", "출력"},
            {"printf", "출력"},
            {"input", "입력"},
            {"len", "길이"},
            {"length", "길이"},
            {"True", "참"},
            {"TRUE", "참"},
            {"False", "거짓"},
            {"FALSE", "거짓"},
            {"None", "없음"},
            {"null", "없음"},
            {"nil", "없음"},
            {"int", "정수변환"},
            {"float", "실수변환"},
            {"str", "문자변환"},
            {"type", "타입"},
            {"throw", "오류내기"},
            {"raise", "오류내기"},
            {"range", "범위"},
            {"append", "추가"},
            {"push", "추가"},
            {"sort", "정렬"},
            {"sorted", "정렬"},
            {"sum", "합계"},
            {"max", "최대"},
            {"min", "최소"},
            {"abs", "절대값"},
            {"round", "반올림"},
            {"random", "난수"},
            {"now", "현재시각"},
            {"map", "매핑"},
            {"filter", "걸러내기"},
            {"reduce", "줄이기"},
            {"upper", "대문자"},
            {"toUpperCase", "대문자"},
            {"lower", "소문자"},
            {"toLowerCase", "소문자"},
            {"split", "분리"},
            {"join", "합치기"},
            {"replace", "치환"},
            {"strip", "자르기"},
            {"trim", "자르기"},
            {"startswith", "시작확인"},
            {"startsWith", "시작확인"},
            {"endswith", "끝확인"},
            {"endsWith", "끝확인"},
            {"contains", "포함"},
            {"includes", "포함"},
            {"find", "찾기"},
            {"index", "찾기"},
            {"indexOf", "찾기"},
            {"reverse", "뒤집기"},
            {"reversed", "뒤집기"},
            {"keys", "키목록"},
            {"values", "값목록"},
            {"sqrt", "제곱근"},
            {"floor", "내림"},
            {"ceil", "올림"},
            {"pow", "거듭제곱"},
            {"self", "자기"},
            {"this", "자기"},
            {"super", "부모"},
        };
        const auto found = kNames.find(word);
        return found == kNames.end() ? "" : found->second;
    }

    // 한글은 자모로 푼다. '출럭'과 '출력'은 글자로는 절반이 다르지만 자모로는 여섯 중 하나만 다르다.
    inline std::vector<int> toJamo(const std::string& text) {
        std::vector<int> jamo;
        for (const std::string& letter : utf8::toCodePoints(text)) {
            const auto byte = [&](size_t i) { return static_cast<unsigned char>(letter[i]); };
            const int code =
                letter.size() == 3 ? ((byte(0) & 0x0F) << 12) | ((byte(1) & 0x3F) << 6) | (byte(2) & 0x3F) : 0;
            if (code < 0xAC00 || code > 0xD7A3) {
                for (size_t i = 0; i < letter.size(); i++) {
                    jamo.push_back(byte(i));
                }
                continue;
            }
            const int syllable = code - 0xAC00;
            jamo.push_back(0x1100 + syllable / 588);
            jamo.push_back(0x1161 + syllable % 588 / 28);
            if (syllable % 28 != 0) {
                jamo.push_back(0x11A7 + syllable % 28);
            }
        }
        return jamo;
    }

    inline size_t editDistance(const std::vector<int>& from, const std::vector<int>& to) {
        std::vector<size_t> row(to.size() + 1);
        for (size_t j = 0; j <= to.size(); j++) {
            row[j] = j;
        }
        for (size_t i = 1; i <= from.size(); i++) {
            size_t diagonal = row[0];
            row[0]          = i;
            for (size_t j = 1; j <= to.size(); j++) {
                const size_t replaced = diagonal + (from[i - 1] == to[j - 1] ? 0 : 1);
                diagonal              = row[j];
                row[j]                = std::min({replaced, row[j] + 1, row[j - 1] + 1});
            }
        }
        return row[to.size()];
    }

    // 가장 비슷한 이름. 우연히 닮은 짧은 이름을 권하지 않도록 자모 하나, 긴 이름은 둘까지만 다른 것을 고른다.
    inline std::string closest(const std::string& name, const std::vector<std::string>& candidates) {
        const auto jamo = toJamo(name);
        if (jamo.size() < 4) {
            return "";
        }
        std::string best;
        size_t bestDistance = (jamo.size() >= 9 ? 2 : 1) + 1;
        for (const std::string& candidate : candidates) {
            const size_t distance = editDistance(jamo, toJamo(candidate));
            if (distance != 0
                && (distance < bestDistance || (distance == bestDistance && !best.empty() && candidate < best))) {
                best         = candidate;
                bestDistance = distance;
            }
        }
        return best;
    }

} // namespace similar_name

#endif // SIMILAR_NAME_H
