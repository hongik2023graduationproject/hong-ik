#include "syntax/token.h"
#include "syntax/keywords.h"

using namespace std;

namespace {

std::string keywordText(TokenType type) {
    for (const auto& [text, keywordType] : keywords()) {
        if (keywordType == type) {
            return text;
        }
    }
    return "UNKNOWN";
}

} // namespace

std::string TokenTypeToString(TokenType type) {
    switch (type) {
    case TokenType::ILLEGAL:
        return "ILLEGAL";
    case TokenType::END_OF_FILE:
        return "END_OF_FILE";
    case TokenType::NEW_LINE:
        return "NEW_LINE";
    case TokenType::SPACE:
        return "SPACE";
    case TokenType::TAB:
        return "TAB";
    case TokenType::IDENTIFIER:
        return "IDENTIFIER";
    case TokenType::INTEGER:
        return "INTEGER";
    case TokenType::FLOAT:
        return "FLOAT";
    case TokenType::STRING:
        return "STRING";
    case TokenType::PLUS:
        return "PLUS";
    case TokenType::MINUS:
        return "MINUS";
    case TokenType::ASTERISK:
        return "ASTERISK";
    case TokenType::SLASH:
        return "SLASH";
    case TokenType::PERCENT:
        return "PERCENT";
    case TokenType::ASSIGN:
        return "ASSIGN";
    case TokenType::EQUAL:
        return "EQUAL";
    case TokenType::NOT_EQUAL:
        return "NOT_EQUAL";
    case TokenType::PLUS_ASSIGN:
        return "PLUS_ASSIGN";
    case TokenType::MINUS_ASSIGN:
        return "MINUS_ASSIGN";
    case TokenType::ASTERISK_ASSIGN:
        return "ASTERISK_ASSIGN";
    case TokenType::SLASH_ASSIGN:
        return "SLASH_ASSIGN";
    case TokenType::PERCENT_ASSIGN:
        return "PERCENT_ASSIGN";
    case TokenType::LPAREN:
        return "LPAREN";
    case TokenType::RPAREN:
        return "RPAREN";
    case TokenType::LBRACE:
        return "LBRACE";
    case TokenType::RBRACE:
        return "RBRACE";
    case TokenType::LBRACKET:
        return "LBRACKET";
    case TokenType::RBRACKET:
        return "RBRACKET";
    case TokenType::COLON:
        return "COLON";
    case TokenType::SEMICOLON:
        return "SEMICOLON";
    case TokenType::TRUE:
        return "TRUE";
    case TokenType::FALSE:
        return "FALSE";
    case TokenType::BITWISE_AND:
        return "BITWISE_AND";
    case TokenType::LOGICAL_AND:
        return "LOGICAL_AND";
    case TokenType::BITWISE_OR:
        return "BITWISE_OR";
    case TokenType::LOGICAL_OR:
        return "LOGICAL_OR";
    case TokenType::COMMA:
        return "COMMA";
    case TokenType::RIGHT_ARROW:
        return "RIGHT_ARROW";
    case TokenType::START_BLOCK:
        return "START_BLOCK";
    case TokenType::END_BLOCK:
        return "END_BLOCK";
    case TokenType::BANG:
        return "BANG";
    case TokenType::LESS_THAN:
        return "LESS_THAN";
    case TokenType::GREATER_THAN:
        return "GREATER_THAN";
    case TokenType::LESS_EQUAL:
        return "LESS_EQUAL";
    case TokenType::GREATER_EQUAL:
        return "GREATER_EQUAL";
    case TokenType::DOT:
        return "DOT";
    case TokenType::ELLIPSIS:
        return "ELLIPSIS";
    case TokenType::INCREMENT:
        return "INCREMENT";
    case TokenType::DECREMENT:
        return "DECREMENT";
    case TokenType::POWER:
        return "POWER";
    case TokenType::QUESTION:
        return "QUESTION";
    case TokenType::고르기:
        return "고르기";
    case TokenType::여부:
        return "여부";
    case TokenType::어미:
        return "어미";
    case TokenType::조사:
        return "조사";
    case TokenType::의:
        return "의";

    default:
        break;
    }
    return keywordText(type);
}

std::string describeTokenType(TokenType type) {
    switch (type) {
    case TokenType::NEW_LINE:
        return "줄 끝";
    case TokenType::START_BLOCK:
        return "들여 쓴 블록";
    case TokenType::END_BLOCK:
        return "블록의 끝";
    case TokenType::IDENTIFIER:
        return "이름";
    case TokenType::STRING:
        return "문자열";
    case TokenType::COLON:
        return "콜론(:)";
    case TokenType::COMMA:
        return "쉼표(,)";
    case TokenType::ASSIGN:
        return "등호(=)";
    case TokenType::LPAREN:
        return "여는 괄호 '('";
    case TokenType::RPAREN:
        return "닫는 괄호 ')'";
    case TokenType::LBRACKET:
        return "여는 대괄호 '['";
    case TokenType::RBRACKET:
        return "닫는 대괄호 ']'";
    case TokenType::LBRACE:
        return "여는 중괄호 '{'";
    case TokenType::RBRACE:
        return "닫는 중괄호 '}'";
    default:
        return "'" + TokenTypeToString(type) + "'";
    }
}

std::string describeToken(const Token& token) {
    switch (token.type) {
    case TokenType::START_BLOCK:
        return "들여쓰기";
    case TokenType::STRING:
        return "문자열";
    case TokenType::INTEGER:
    case TokenType::FLOAT:
    case TokenType::IDENTIFIER:
        return "'" + token.text + "'";
    default:
        break;
    }
    const std::string name = describeTokenType(token.type);
    return name.starts_with("'") ? "'" + token.text + "'" : name;
}
