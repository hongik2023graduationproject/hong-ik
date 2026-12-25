#ifndef LEXER_H
#define LEXER_H

#include "syntax/token.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class Lexer {
public:
    Lexer();

    std::vector<std::shared_ptr<Token>> Tokenize(const std::vector<std::string>& source);
    // 괄호 안처럼 줄바꿈과 들여쓰기를 보지 않고 식 하나를 읽는다.
    std::vector<std::shared_ptr<Token>> TokenizeExpression(const std::vector<std::string>& characters);


private:
    bool at_line_start = true;
    bool joinLines     = false;
    int indent         = 0;
    std::vector<std::string> characters;
    std::vector<std::shared_ptr<Token>> tokens;
    struct OpenBracket {
        std::string text;
        long long line;
        long long column;
    };
    std::vector<OpenBracket> openBrackets; // 닫히지 않은 괄호. 있으면 줄바꿈과 들여쓰기를 무시한다
    void trackBracket(const std::string& character);
    void requireBracketsClosed() const;
    long long rawInterpolationEnd(long long open) const;
    bool isConcatenation(long long begin, long long end) const;
    bool endsTextAcrossLines(long long begin, long long end) const;
    std::pair<long long, long long> trimSpaces(long long begin, long long end) const;
    bool textFollows(long long closing) const;
    bool particleFollows(long long closing) const;

    long long current_read_position = 0;
    long long next_read_position    = 0;
    long long line                  = 1;
    long long line_start_pos        = 0; // 현재 줄 시작의 character 인덱스
    long long token_start           = 0; // 현재 토큰 시작 위치 (addToken에서 column 계산용)
    std::unordered_map<std::string, TokenType> singleCharacterTokens;
    std::unordered_map<std::string, TokenType> multiCharacterTokens;

    void readIndentation();
    int skipIndentSpaces();
    void requireIndentUnit(int spaces) const;
    void skipBlankLine();
    void changeIndent(int current_indent);
    void readToken();
    void handleIdentifierAndKeywords(std::string& identifier);

    bool isNumber(const std::string& s);
    bool isLetter(const std::string& s);

    std::string readNumber(bool& isFloat);
    std::string readLetter();
    std::string readString();

    bool isBlankLine(long long pos) const;
    long long blankLineEnd(long long pos) const;
    bool hasCodeAfterBlankLines(long long pos) const;

    void skipLineComment();
    void skipBlockComment();

    void addToken(TokenType type);
    void addToken(TokenType type, std::string literal);
};


#endif // LEXER_H
