#include "syntax/parser.h"
#include "syntax/verb_chain.h"
#include "syntax/topic_types.h"

#include "syntax/interpolation.h"
#include "syntax/keywords.h"
#include "syntax/parse_error.h"
#include <stdexcept>

using namespace std;

shared_ptr<Program> Parser::Parsing(const std::vector<std::shared_ptr<Token>>& tokens) {
    try {
        TokenList topics;
        const auto normalized = particles::normalizeDeclarations(tokens, &topics);
        auto names = *names_;
        names.collect(normalized, readImport_);
        for (const auto& topic : topics) {
            if (names.declared.contains(topic->text)) {
                throw ParseError("[줄 " + to_string(topic->line) + "] '" + topic->text
                    + "' 전체가 선언된 이름입니다. 새 변수는 타입과 = 로 선언하고 기존 변수는 = 로 대입하세요.",
                    topic->line, topic->column, topic->endColumn);
            }
        }
        this->tokens = particles::separate(normalized, names);
        *names_ = std::move(names);
    } catch (const ParseError& error) {
        this->tokens = tokens;
        initialization();
        addError(error.what(), error.line, error.column, error.endColumn);
        return program;
    }
    initialization();

    while (current_read_position < static_cast<long long>(this->tokens.size())) {
        if (current_token->type == TokenType::END_OF_FILE) {
            break;
        }
        try {
            auto statement = parseStatement();
            if (statement != nullptr) {
                program->statements.push_back(statement);
            }
        } catch (const ParseError& e) {
            const string advice = cutsInterpolation(e) ? string(" ") + interpolation::kQuoteAdvice : "";
            addError(e.what() + advice, e.line, e.column, e.endColumn);
            lostPlace_ = true;
            skipToNextLine();
        } catch (const std::exception& e) {
            addError(e.what(), current_token ? current_token->line : 0, 0, 0);
            lostPlace_ = true;
            skipToNextLine();
        }
    }

    if (errors.empty()) {
        try {
            validateVerbChain(program->statements);
            topicTypes_ = topic_types::Resolver().resolve(topicTypes_, program->statements);
        } catch (const ParseError& e) {
            addError(e.what(), e.line, e.column, e.endColumn);
        }
    }
    return program;
}

// 오류가 보간 안의 따옴표에서 끊긴 자리인지: "{명단에 "영희"가 포함}"의 영희
bool Parser::cutsInterpolation(const ParseError& error) const {
    auto i = min(current_read_position + 2, static_cast<long long>(tokens.size()) - 1);
    while (i > 0 && (tokens[i]->line != error.line || tokens[i]->column != error.column)) {
        i--;
    }
    if (i <= 0 || isLayoutToken(tokens[i]->type)) {
        return false;
    }
    const Token& before = *tokens[i - 1];
    const bool touches  = tokens[i]->column == before.endColumn || tokens[i]->type == TokenType::STRING;
    if (before.type != TokenType::STRING || before.line != error.line || !touches) {
        return false;
    }
    const auto rest = interpolation::unclosedText(before.text);
    return rest && rest->find_first_not_of(" \t\r\n") != string::npos;
}

void Parser::initialization() {
    program               = make_shared<Program>();
    current_read_position = 0;
    errors.clear();
    diagnostics.clear();
    expressionNesting_     = 0;
    nestedExpressionDepth_ = 0;
    blockDepth_            = 0;
    loopDepth_             = 0;
    inConstructor_         = false;
    lostPlace_             = false;
    readsStatement_        = false;
    joinsSentence_         = false;
    readsCondition_        = false;
    readsSentenceValue_    = false;
    comparedSubject_       = nullptr;
    searchedCollection_    = nullptr;
    sharedCollection_      = nullptr;
    setToken();
}

void Parser::addError(const string& message, long long line, long long column, long long endColumn) {
    errors.push_back(message);
    diagnostics.push_back({line, column, endColumn, message});
}

// 문장의 꼴은 맞고 자리만 틀렸다. 오류만 남기고 계속 읽는다.
void Parser::rejectPlacement(const Token& at, const string& message) {
    if (!lostPlace_) {
        addError("[줄 " + to_string(at.line) + "] " + message, at.line, at.column, at.endColumn);
    }
}

void Parser::skipToNextLine() {
    while (current_read_position < static_cast<long long>(tokens.size()) && current_token != nullptr
           && current_token->type != TokenType::NEW_LINE && current_token->type != TokenType::END_OF_FILE) {
        setNextToken();
    }
    if (current_token != nullptr && current_token->type == TokenType::NEW_LINE) {
        setNextToken();
    }
}

void Parser::setToken() {
    current_token =
        static_cast<long long>(tokens.size()) > current_read_position ? tokens[current_read_position] : nullptr;
    next_token =
        static_cast<long long>(tokens.size()) > current_read_position + 1 ? tokens[current_read_position + 1] : nullptr;
    next_next_token =
        static_cast<long long>(tokens.size()) > current_read_position + 2 ? tokens[current_read_position + 2] : nullptr;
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
        throw UnexpectedTokenException(type, *current_token, hintFor(type));
    }
    setNextToken();
}

// 어긋난 토큰과 그 줄의 첫 낱말을 보고, 쓰려던 문장을 짐작해 알려 준다.
string Parser::hintFor(TokenType expected) const {
    if (current_token->type == TokenType::ASSIGN && (expected == TokenType::라면 || expected == TokenType::동안)) {
        return " 같은지 견줄 때는 '=='를 씁니다.";
    }
    if (expected != TokenType::NEW_LINE) {
        return "";
    }

    auto first = current_read_position;
    while (first > 0 && tokens[first - 1]->line == current_token->line && !isLayoutToken(tokens[first - 1]->type)) {
        first--;
    }
    const Token& word = *tokens[first];
    if (word.type != TokenType::IDENTIFIER) {
        return "";
    }
    if (const string keyword = intendedKeyword(word.text); !keyword.empty()) {
        return " " + withJosa("'" + keyword + "'", "을", "를") + " 쓰려던 건가요?";
    }
    const bool startsValue = current_token->type == TokenType::STRING || current_token->type == TokenType::INTEGER
                          || current_token->type == TokenType::FLOAT || current_token->type == TokenType::IDENTIFIER;
    if (startsValue && first + 1 == current_read_position) {
        const string korean = similar_name::koreanName(word.text);
        return " 함수에 넘길 값은 괄호로 감쌉니다: " + (korean.empty() ? word.text : korean) + "(…)";
    }
    return "";
}

string Parser::intendedKeyword(const string& word) {
    if (const string korean = similar_name::koreanKeyword(word); !korean.empty()) {
        return korean;
    }
    vector<string> names;
    for (const auto& [text, type] : keywords()) {
        names.push_back(text);
    }
    return similar_name::closest(word, names);
}

bool Parser::isLayoutToken(TokenType type) {
    return type == TokenType::NEW_LINE || type == TokenType::START_BLOCK || type == TokenType::END_BLOCK;
}

void Parser::checkToken(TokenType type) {
    if (current_token == nullptr) {
        throw NoTokenException(*tokens[current_read_position - 1], type);
    }
    if (current_token->type != type) {
        throw UnexpectedTokenException(type, *current_token, hintFor(type));
    }
}

bool Parser::isTypeKeyword(TokenType type) {
    return type == TokenType::정수 || type == TokenType::실수 || type == TokenType::문자 || type == TokenType::논리
        || type == TokenType::배열 || type == TokenType::사전 || type == TokenType::함수;
}

bool Parser::isCompoundAssignToken(TokenType type) {
    return type == TokenType::PLUS_ASSIGN || type == TokenType::MINUS_ASSIGN || type == TokenType::ASTERISK_ASSIGN
        || type == TokenType::SLASH_ASSIGN || type == TokenType::PERCENT_ASSIGN;
}
