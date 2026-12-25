#ifndef PARSE_ERROR_H
#define PARSE_ERROR_H
#include "common/josa.h"
#include "common/similar_name.h"
#include "syntax/token.h"
#include <exception>
#include <string>


// 위치 정보를 보유한 진단용 예외 베이스 (렉서/파서 → LSP·CLI 공용).
// column/endColumn은 0-based 코드포인트, 미상이면 0.
class ParseError : public std::exception {
public:
    long long line = 0;
    long long column = 0;
    long long endColumn = 0;
    ParseError(std::string msg, long long line, long long column, long long endColumn)
        : line(line), column(column), endColumn(endColumn), message_(std::move(msg)) {}
    const char* what() const noexcept override {
        return message_.c_str();
    }

private:
    std::string message_;
};

// lexer exception — 시그니처 유지 (lexer.cpp 무수정), 위치는 line만
class UnknownCharacterException : public ParseError {
public:
    explicit UnknownCharacterException(std::string c, long long line)
        : ParseError(
              "[줄 " + std::to_string(line) + "] 알 수 없는 문자 '" + c + "'가 입력되었습니다." + replacementFor(c),
              line, 0, 0) {}

private:
    // 문서나 메신저에서 옮긴 코드에 섞이는 따옴표와 전각 문자
    static std::string replacementFor(const std::string& c) {
        if (c == "“" || c == "”" || c == "'" || c == "‘" || c == "’" || c == "`") {
            return " 문자열은 곧은 큰따옴표(\")로 감쌉니다.";
        }
        if (c.size() != 3 || static_cast<unsigned char>(c[0]) != 0xEF) {
            return "";
        }
        const int code =
            0xF000 | ((static_cast<unsigned char>(c[1]) & 0x3F) << 6) | (static_cast<unsigned char>(c[2]) & 0x3F);
        if (code < 0xFF01 || code > 0xFF5E) {
            return "";
        }
        return std::string(" 전각 문자입니다. '") + static_cast<char>(code - 0xFEE0) + "'로 바꿔 쓰세요.";
    }
};

class UnterminatedStringException : public ParseError {
public:
    explicit UnterminatedStringException(long long openedLine)
        : ParseError("[줄 " + std::to_string(openedLine) + "] 여기서 연 문자열을 닫는 따옴표(\")가 없습니다.",
              openedLine, 0, 0) {}
};

// "콜론(:)이 와야 할 자리에 '3'이(가) 있습니다." 줄이 거기서 끝났으면 끝났다고 적는다.
inline std::string misplacedTokenMessage(const std::string& expected, const Token& got) {
    const std::string head =
        "[줄 " + std::to_string(got.line) + "] " + withJosa(expected, "이", "가") + " 와야 할 자리에";
    return got.type == TokenType::NEW_LINE ? head + "서 줄이 끝났습니다."
                                           : head + " " + withJosa(describeToken(got), "이", "가") + " 있습니다.";
}

// 식을 시작할 수 없는 토큰
class UnknownPrefixParseFunctionException : public ParseError {
public:
    explicit UnknownPrefixParseFunctionException(const Token& tok)
        : ParseError(misplacedTokenMessage("값이나 식", tok), tok.line, tok.column, tok.endColumn) {}
};

class UnexpectedTokenException : public ParseError {
public:
    UnexpectedTokenException(TokenType expected, const Token& tok, const std::string& hint = "")
        : ParseError(
              misplacedTokenMessage(describeTokenType(expected), tok) + hint, tok.line, tok.column, tok.endColumn) {}
};

class UnknownInfixParseFunctionException : public ParseError {
public:
    explicit UnknownInfixParseFunctionException(const Token& tok)
        : ParseError("[줄 " + std::to_string(tok.line) + "] " + withJosa(describeToken(tok), "은", "는")
                         + " 두 값 사이에 쓸 수 없습니다.",
              tok.line, tok.column, tok.endColumn) {}
};

// 다른 언어의 낱말로 시작한 선언: int x = 3
class ForeignKeywordException : public ParseError {
public:
    ForeignKeywordException(const Token& tok, const std::string& korean)
        : ParseError("[줄 " + std::to_string(tok.line) + "] '" + tok.text + "' 대신 "
                         + withJosa("'" + korean + "'", "을", "를") + " 쓰세요.",
              tok.line, tok.column, tok.endColumn) {}
};

class KeywordAsNameException : public ParseError {
public:
    explicit KeywordAsNameException(const Token& tok)
        : ParseError("[줄 " + std::to_string(tok.line) + "] " + withJosa("'" + tok.text + "'", "은", "는")
                         + " 문법에 쓰는 낱말이라 이름으로 쓸 수 없습니다. 다른 이름을 쓰세요.",
              tok.line, tok.column, tok.endColumn) {}
};

class ExpressionTooDeepException : public ParseError {
public:
    ExpressionTooDeepException(const Token& tok, int maxDepth)
        : ParseError("[줄 " + std::to_string(tok.line) + "] 식이 너무 깊게 중첩되었습니다 (최대 깊이 "
                         + std::to_string(maxDepth) + ").",
              tok.line, tok.column, tok.endColumn) {}
};

class NoTokenException : public ParseError {
public:
    NoTokenException(const Token& lastTok, TokenType expected, const std::string& hint = "")
        : ParseError("[줄 " + std::to_string(lastTok.line) + "] " + withJosa(describeTokenType(expected), "이", "가")
                         + " 와야 할 자리에서 코드가 끝났습니다." + hint,
              lastTok.line, lastTok.column, lastTok.endColumn) {}
};

#endif // PARSE_ERROR_H
