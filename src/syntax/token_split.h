#pragma once

#include "common/utf8.h"
#include "syntax/keywords.h"
#include "syntax/token.h"
#include <memory>
#include <string>
#include <utility>

// 낱말 하나를 앞말과 끝말로 나눈 토큰. 앞말이 키워드면 키워드 토큰이 된다.
inline std::shared_ptr<Token> wordToken(const Token& source, const std::string& text, long long column, long long endColumn) {
    const auto keyword = keywords().find(text);
    const auto type    = keyword == keywords().end() ? TokenType::IDENTIFIER : keyword->second;
    return std::make_shared<Token>(Token{type, text, source.line, column, endColumn});
}

// 낱말을 앞말과 뒷말로 나눈다
inline std::pair<std::shared_ptr<Token>, std::shared_ptr<Token>> split(const Token& word, const std::string& ending, TokenType endingType) {
    const long long middle = word.endColumn - static_cast<long long>(utf8::toCodePoints(ending).size());
    auto stem = wordToken(word, word.text.substr(0, word.text.size() - ending.size()), word.column, middle);
    auto tail = std::make_shared<Token>(Token{endingType, ending, word.line, middle, word.endColumn});
    return {std::move(stem), std::move(tail)};
}
