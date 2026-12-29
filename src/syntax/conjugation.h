#pragma once

#include "common/utf8.h"
#include "syntax/keywords.h"
#include "syntax/parse_error.h"
#include "syntax/particles.h"

namespace conjugation {
    inline ParseError error(const Token& token, const std::string& message) {
        return ParseError("[줄 " + std::to_string(token.line) + "] " + message,
            token.line, token.column, token.endColumn);
    }

    inline bool syllable(const std::string& c) {
        return c.size() == 3 && c >= "가" && c <= "힣";
    }

    // 현대 한글 음절에서 종성은 28가지다. 종성 없음(0)과 ㄹ(8)만 ㄴ(4)으로 바꾼다.
    inline KnownNames::Forms regular(const Token& name) {
        if (!name.text.ends_with("다") || name.text == "다") {
            throw error(name, "활용할 기본형은 한글 어간과 '다'로 끝나야 합니다.");
        }
        const auto stem = name.text.substr(0, name.text.size() - std::string("다").size());
        const auto last = utf8::toCodePoints(stem).back();
        if (!syllable(last)) {
            throw error(name, "기본형에서 '다' 바로 앞에 한글 음절이 필요합니다.");
        }
        const auto byte = [&](size_t i) { return static_cast<unsigned char>(last[i]); };
        int code = ((byte(0) & 15) << 12) | ((byte(1) & 63) << 6) | (byte(2) & 63);
        const int final = (code - 0xAC00) % 28;
        if (final != 0 && final != 8) {
            return {stem + "는다", stem + "고", stem + "은"};
        }
        code += 4 - final;
        auto modifier = stem.substr(0, stem.size() - last.size());
        modifier += static_cast<char>(0xE0 | (code >> 12));
        modifier += static_cast<char>(0x80 | ((code >> 6) & 63));
        modifier += static_cast<char>(0x80 | (code & 63));
        return {modifier + "다", stem + "고", modifier};
    }

    // pos는 '활용'에서 시작해 콜론 앞에서 멈춘다.
    inline KnownNames::Forms read(const TokenList& tokens, size_t& pos, const Token& name) {
        auto forms = regular(name);
        const auto& marker = *tokens[pos++];
        const auto at = [&]() {
            return pos < tokens.size() ? tokens[pos]->type : TokenType::END_OF_FILE;
        };
        if (at() == TokenType::LPAREN) {
            ++pos;
            std::array<bool, 3> seen{};
            while (true) {
                if (at() != TokenType::IDENTIFIER) {
                    throw error(marker, "활용에는 종결, 연결, 관형 중 하나를 적으세요.");
                }
                const auto& key = *tokens[pos++];
                const size_t slot = key.text == "종결" ? 0 : key.text == "연결" ? 1 : key.text == "관형" ? 2 : 3;
                if (slot == 3 || at() != TokenType::ASSIGN) {
                    throw error(key, "활용 항목은 관형=\"들은\"처럼 적으세요.");
                }
                if (seen[slot]) {
                    throw error(key, "활용 항목이 중복되었습니다: " + key.text);
                }
                seen[slot] = true;
                ++pos;
                if (at() != TokenType::STRING) {
                    throw error(key, "활용형을 큰따옴표 안에 적으세요.");
                }
                const auto& value = *tokens[pos++];
                const auto letters = utf8::toCodePoints(value.text);
                if (letters.empty() || keywords().contains(value.text)
                    || !std::all_of(letters.begin(), letters.end(), syllable)) {
                    throw error(value, "활용형은 예약어를 제외한 한글 한 낱말이어야 합니다.");
                }
                forms[slot] = value.text;
                if (at() == TokenType::RPAREN) {
                    ++pos;
                    break;
                }
                if (at() != TokenType::COMMA) {
                    throw error(value, "활용 항목 뒤에 쉼표나 닫는 괄호가 필요합니다.");
                }
                ++pos;
            }
        }
        if (forms[0] == forms[1]) {
            throw error(marker, "종결형과 연결형은 서로 달라야 합니다.");
        }
        if (at() != TokenType::COLON) {
            throw error(marker, "활용 선언 다음에는 콜론이 필요합니다.");
        }
        return forms;
    }
}
