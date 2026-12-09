#include "syntax/parser.h"

#include "syntax/parse_error.h"
#include <stdexcept>

using namespace std;

shared_ptr<Program> Parser::Parsing(const std::vector<std::shared_ptr<Token>>& tokens) {
    this->tokens = tokens;
    initialization();

    while (current_read_position < static_cast<long long>(tokens.size())) {
        if (current_token->type == TokenType::END_OF_FILE) {
            break;
        }
        try {
            auto statement = parseStatement();
            if (statement != nullptr) {
                program->statements.push_back(statement);
            }
        } catch (const ParseError& e) {
            errors.push_back(e.what());
            diagnostics.push_back({e.line, e.column, e.endColumn, e.what()});
            skipToNextLine();
        } catch (const std::exception& e) {
            errors.push_back(e.what());
            diagnostics.push_back({current_token ? current_token->line : 0, 0, 0, e.what()});
            skipToNextLine();
        }
    }

    return program;
}

void Parser::initialization() {
    program               = make_shared<Program>();
    current_read_position = 0;
    errors.clear();
    diagnostics.clear();
    expressionNesting_     = 0;
    nestedExpressionDepth_ = 0;
    setToken();
}

void Parser::skipToNextLine() {
    while (current_read_position < static_cast<long long>(tokens.size())
           && current_token != nullptr
           && current_token->type != TokenType::NEW_LINE
           && current_token->type != TokenType::END_OF_FILE) {
        setNextToken();
    }
    if (current_token != nullptr && current_token->type == TokenType::NEW_LINE) {
        setNextToken();
    }
}

void Parser::setToken() {
    current_token   = static_cast<long long>(tokens.size()) > current_read_position ? tokens[current_read_position] : nullptr;
    next_token      = static_cast<long long>(tokens.size()) > current_read_position + 1 ? tokens[current_read_position + 1] : nullptr;
    next_next_token = static_cast<long long>(tokens.size()) > current_read_position + 2 ? tokens[current_read_position + 2] : nullptr;
}

void Parser::setNextToken() {
    current_read_position++;
    setToken();
}

void Parser::skipToken(const TokenType type) {
    if (current_token == nullptr) {
        throw NoTokenException(*tokens[current_read_position - 1], type);
    }
    if (current_token->type != type) {
        throw UnexpectedTokenException(current_token->type, type, *current_token);
    }
    setNextToken();
}

void Parser::checkToken(TokenType type) {
    if (current_token == nullptr) {
        throw NoTokenException(*tokens[current_read_position - 1], type);
    }
    if (current_token->type != type) {
        throw UnexpectedTokenException(current_token->type, type, *current_token);
    }
}

bool Parser::isTypeKeyword(TokenType type) {
    return type == TokenType::정수 || type == TokenType::실수 || type == TokenType::문자
           || type == TokenType::논리 || type == TokenType::배열 || type == TokenType::사전
           || type == TokenType::함수;
}

bool Parser::isCompoundAssignToken(TokenType type) {
    return type == TokenType::PLUS_ASSIGN || type == TokenType::MINUS_ASSIGN
           || type == TokenType::ASTERISK_ASSIGN || type == TokenType::SLASH_ASSIGN
           || type == TokenType::PERCENT_ASSIGN;
}
