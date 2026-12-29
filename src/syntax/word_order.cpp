#include "syntax/word_order.h"

#include "common/josa.h"
#include "syntax/parse_error.h"
#include "syntax/token_split.h"
#include <algorithm>

using namespace std;

namespace {
    bool isLineStart(TokenType type) {
        return type == TokenType::NEW_LINE || type == TokenType::START_BLOCK || type == TokenType::END_BLOCK;
    }

    // '명단의'의 '의'처럼 이름에 붙었거나 따로 있는 낱말로 끝나는지
    bool endsWith(const Token& token, const string& ending) {
        return token.type != TokenType::STRING && token.text.ends_with(ending);
    }

    shared_ptr<Token> marker(const Token& at, TokenType type, const string& text) {
        return make_shared<Token>(Token{type, text, at.line, at.column, at.endColumn});
    }

    // 끝말을 뗀 앞말을 더한다. 끝말만 있는 낱말이면 더하지 않는다.
    void pushStem(TokenList& line, const Token& word, const string& ending) {
        if (word.text != ending) {
            line.push_back(split(word, ending, TokenType::IDENTIFIER).first);
        }
    }

    // '수를'의 '수'
    shared_ptr<Token> objectOf(const Token& word) {
        const string particle = word.text.substr(word.text.size() - string("을").size());
        auto name             = split(word, particle, TokenType::IDENTIFIER).first;
        const auto expected   = josa(name->text, "을", "를");
        if (!expected.ends_with(")") && expected != particle) {
            throw ParseError("[줄 " + to_string(word.line) + "] '" + name->text + "' 뒤의 조사 '" + particle
                                 + "'가 받침에 맞지 않습니다. '" + name->text + expected + "'로 적습니다.",
                word.line, word.column, word.endColumn);
        }
        return name;
    }

    // 이름이 없는 반복의 변수. 빈칸이 있어 소스의 이름과 겹치지 않는다.
    shared_ptr<Token> hiddenName(const Token& at) {
        return marker(at, TokenType::IDENTIFIER, "반복 " + to_string(at.line));
    }

    // head는 '반복' 앞까지다. 반복문이 아니면 빈 목록
    TokenList repeatLine(const TokenList& head, const Token& repeat) {
        TokenList line{marker(repeat, TokenType::반복, "반복")};
        const Token& last = *head.back();
        if (head.size() == 1 && last.type == TokenType::계속) {
            line.push_back(marker(last, TokenType::TRUE, "참"));
            line.push_back(marker(last, TokenType::동안, "동안"));
            return line;
        }
        if (endsWith(last, "동안")) {
            line.insert(line.end(), head.begin(), head.end());
            return line;
        }
        const auto declare = [&](const shared_ptr<Token>& name) {
            line.push_back(marker(repeat, TokenType::정수, "정수"));
            line.push_back(name);
            line.push_back(marker(repeat, TokenType::ASSIGN, "="));
        };
        if (endsWith(last, "번") && (head.size() > 1 || last.text != "번")) {
            declare(hiddenName(repeat));
            line.push_back(marker(repeat, TokenType::INTEGER, "1"));
            line.push_back(marker(repeat, TokenType::부터, "부터"));
            line.insert(line.end(), head.begin(), head.end() - 1);
            pushStem(line, last, "번");
            line.push_back(marker(last, TokenType::까지, "까지"));
            return line;
        }
        if (ranges::none_of(head, [](const auto& token) { return endsWith(*token, "까지"); })) {
            return {};
        }
        const bool named = head.size() > 2 && head[0]->type == TokenType::정수 && head[1]->type == TokenType::IDENTIFIER
                        && (endsWith(*head[1], "을") || endsWith(*head[1], "를")) && head[1]->text.size() > string("을").size();
        declare(named ? objectOf(*head[1]) : hiddenName(repeat));
        line.insert(line.end(), head.begin() + (named ? 2 : 0), head.end());
        return line;
    }

    // head는 콜론 앞까지고 '…마다'로 끝난다. 원소를 도는 반복문이 아니면 빈 목록
    TokenList eachLine(const TokenList& head) {
        const Token& element = *head.back();
        if (element.text == "마다" || head.size() < 2) {
            return {};
        }
        const auto owner = [&](size_t back) {
            return head.size() > back && endsWith(*head[head.size() - 1 - back], "의");
        };
        const bool optional = head[head.size() - 2]->type == TokenType::QUESTION;
        const size_t type   = optional ? 2 : 1;
        if (!owner(type + 1)) {
            if (!owner(1)) {
                return {};
            }
            throw ParseError("[줄 " + to_string(element.line) + "] 변수 앞에 타입을 적습니다. (예: 명단의 문자 이름마다:)",
                element.line, element.column, element.endColumn);
        }
        const auto typeAt = head.end() - 1 - static_cast<ptrdiff_t>(type);
        TokenList line{marker(element, TokenType::각각, "각각")};
        line.insert(line.end(), typeAt, head.end() - 1);
        pushStem(line, element, "마다");
        line.insert(line.end(), head.begin(), typeAt - 1);
        pushStem(line, **(typeAt - 1), "의");
        line.push_back(marker(element, TokenType::에서, "에서"));
        return line;
    }
} // namespace

namespace word_order {

    TokenList loopsFirst(const TokenList& source) {
        TokenList result;
        result.reserve(source.size());
        for (size_t start = 0; start < source.size();) {
            if (isLineStart(source[start]->type)) {
                result.push_back(source[start++]);
                continue;
            }
            size_t end = start;
            while (end < source.size() && !isLineStart(source[end]->type)) {
                end++;
            }
            TokenList line;
            if (end - start > 2 && source[end - 1]->type == TokenType::COLON) {
                const auto from   = source.begin() + static_cast<ptrdiff_t>(start);
                const auto colon  = source.begin() + static_cast<ptrdiff_t>(end - 1);
                const Token& last = **(colon - 1);
                if (last.type == TokenType::반복) {
                    line = repeatLine(TokenList(from, colon - 1), last);
                } else if (last.type == TokenType::IDENTIFIER && last.text.ends_with("마다")
                           && (*from)->type != TokenType::경우 && (*from)->type != TokenType::비교) {
                    line = eachLine(TokenList(from, colon));
                }
            }
            if (line.empty()) {
                result.insert(result.end(), source.begin() + static_cast<ptrdiff_t>(start),
                    source.begin() + static_cast<ptrdiff_t>(end));
            } else {
                result.insert(result.end(), line.begin(), line.end());
                result.push_back(source[end - 1]);
            }
            start = end;
        }
        return result;
    }

} // namespace word_order
