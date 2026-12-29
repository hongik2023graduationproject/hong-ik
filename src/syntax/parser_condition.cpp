#include "common/josa.h"
#include "syntax/condition_words.h"
#include "syntax/parse_error.h"
#include "syntax/parser.h"
#include <utility>

using namespace std;

// 한국어 조건 문장: 체력이 5 이상, 체력이 힘보다 크다면, 체력이 10이라면, 명단에 이름이 있다면.
// 낱말은 토큰 단계가 떼어 둔다(condition_words.h). 식은 기호로 쓴 조건과 같은 것을 만든다.

namespace {
    bool isLogical(TokenType type) {
        return type == TokenType::LOGICAL_AND || type == TokenType::LOGICAL_OR;
    }

    bool isMembership(const string& word) {
        return word == "있다면" || word == "없다면";
    }

    int depthChange(TokenType type) {
        switch (type) {
        case TokenType::LPAREN:
        case TokenType::LBRACKET:
        case TokenType::LBRACE:
            return 1;
        case TokenType::RPAREN:
        case TokenType::RBRACKET:
        case TokenType::RBRACE:
            return -1;
        default:
            return 0;
        }
    }

    shared_ptr<Token> operatorAt(const Token& word, TokenType type, const string& symbol) {
        return make_shared<Token>(Token{type, symbol, word.line, word.column, word.endColumn});
    }

    shared_ptr<Expression> compare(const Token& word, const condition::Comparison& comparison,
        shared_ptr<Expression> left, shared_ptr<Expression> right) {
        auto infix  = make_shared<InfixExpression>(
            operatorAt(word, comparison.op, comparison.symbol), std::move(left), std::move(right));
        infix->line = word.line;
        return infix;
    }

    shared_ptr<Expression> negated(const Token& word, shared_ptr<Expression> value) {
        auto prefix   = make_shared<PrefixExpression>();
        prefix->line  = word.line;
        prefix->token = operatorAt(word, TokenType::BANG, "!");
        prefix->right = std::move(value);
        return prefix;
    }

    shared_ptr<Expression> callBuiltin(const Token& word, const string& name, vector<shared_ptr<Expression>> arguments) {
        auto function   = make_shared<IdentifierExpression>();
        function->line  = word.line;
        function->name  = name;
        function->token = operatorAt(word, TokenType::IDENTIFIER, name);
        auto call       = make_shared<CallExpression>();
        call->line      = word.line;
        call->function  = std::move(function);
        call->arguments = std::move(arguments);
        return call;
    }

    // '크거나 같다'는 '이상'으로 적습니다. (예: 체력이 5 이상이라면:)
    ParseError adviceAt(const Token& at, const string& written, const string& word) {
        return ParseError("[줄 " + to_string(at.line) + "] '" + written + "'는 " + withJosa("'" + word + "'", "으로", "로")
                              + " 적습니다. (예: 체력이 5 " + withJosa(word, "이라면", "라면") + ":)",
            at.line, at.column, at.endColumn);
    }
} // namespace

// '5 이상이 아니라면'의 '이상이'
void Parser::adviseBound(const Token& word) const {
    if (next_next_token == nullptr || next_next_token->text != "아니라면") {
        return;
    }
    constexpr pair<const char*, const char*> opposites[] = {
        {"이상이", "미만"}, {"이하가", "초과"}, {"초과가", "이하"}, {"미만이", "이상"}};
    for (const auto& [written, instead] : opposites) {
        if (word.text == written) {
            throw adviceAt(word, string(written) + " 아니다", instead);
        }
    }
}

// '체력이 10과 같다면'의 '같다면'
void Parser::adviseEquality(const Token& word) const {
    if (readsCondition_ && word.text.starts_with("같") && !isCallable(word.text)) {
        throw ParseError("[줄 " + to_string(word.line)
                             + "] '같다'는 값에 바로 '이라면'을 붙입니다. (예: 체력이 10이라면:)",
            word.line, word.column, word.endColumn);
    }
}

bool Parser::isLinkingWord(const Token& token) {
    return isLogical(token.type) && (token.text == "이고" || token.text == "이거나");
}

bool Parser::isCallable(const string& name) const {
    return names_->functions.contains(name) || names_->methods.contains(name)
        || particles::exampleCalls().contains(name);
}

// 만약 조건 라면, 반복 조건 동안
shared_ptr<Expression> Parser::parseCondition() {
    struct ConditionScope {
        bool& reads;
        ~ConditionScope() {
            reads = false;
        }
    } scope{readsCondition_};
    readsCondition_ = true;
    return parseExpression(Precedence::LOWEST);
}

// '이고'와 '이거나' 뒤에는 언제나 새 문장이 온다
shared_ptr<Expression> Parser::parseLinkedClause(Precedence precedence) {
    auto value = parseOperatorExpression(precedence);
    if (next_token == nullptr || next_token->type != TokenType::조사) {
        return value;
    }
    joinsSentence_ = true;
    return parseFollowingOperators(parseSentence(std::move(value)), precedence);
}

// 기호 논리 연산자 뒤의 값이 비교 문장의 주어인지: 참 그리고 체력이 10이라면
// '켜짐 그리고 밝음이 목록에 포함'처럼 함수로 끝나면 전부터 이은 값 하나를 넘긴다.
bool Parser::startsComparison() const {
    if (!readsCondition_ || readsSentenceValue_ || next_token == nullptr || next_token->type != TokenType::조사) {
        return false;
    }
    const string particle = particles::canonical(next_token->text);
    if (particle != "이" && particle != "에") {
        return false;
    }
    int depth = 0;
    auto last = static_cast<size_t>(current_read_position) + 1;
    for (auto i = last + 1; i < tokens.size(); i++) {
        const auto type = tokens[i]->type;
        depth += depthChange(type);
        const bool endsClause = isLogical(type) || type == TokenType::라면 || type == TokenType::동안
                             || type == TokenType::COLON || type == TokenType::NEW_LINE;
        if (depth < 0 || (depth == 0 && endsClause)) {
            break;
        }
        // '반대한 결과'는 함수를 부른 값이다. 값 두 개가 나란히 오는 다른 문장은 없다.
        if (depth == 0 && tokens[i]->text == "결과" && tokens[i]->type == TokenType::IDENTIFIER
            && tokens[i - 1]->type == TokenType::IDENTIFIER) {
            return false;
        }
        last = i;
    }
    const Token& ending = *tokens[last];
    if (ending.type == TokenType::IDENTIFIER && isCallable(ending.text)) {
        return false;
    }
    return particle == "이" || (ending.type == TokenType::IDENTIFIER && isMembership(ending.text));
}

// '이/가'나 '에' 뒤의 값(current_token까지)을 읽은 자리에서 비교 문장을 마친다. 함수를 부르는 문장이면 nullptr
shared_ptr<Expression> Parser::finishComparison(
    const vector<ParticleArgument>& arguments, const shared_ptr<Expression>& value, size_t valueStart) {
    const auto subject   = arguments.back().value;
    const bool onlyValue = arguments.size() == 1;
    const Token& word    = *current_token;
    const auto* name     = dynamic_cast<const IdentifierExpression*>(value.get());

    if (name && !names_->declared.contains(name->name) && !isCallable(name->name)) {
        const bool onlySubject = onlyValue && particles::canonical(arguments[0].particle->text) == "이";
        if (onlySubject && name->name == "아니라면") {
            return negated(word, subject);
        }
        if (onlySubject && (name->name == "존재한다면" || name->name == "존재하지 않는다면")) {
            auto exists = callBuiltin(word, "파일존재", {subject});
            return name->name == "존재한다면" ? exists : negated(word, std::move(exists));
        }
        if (arguments.size() == 2 && isMembership(name->name)) {
            const bool collectionFirst = particles::canonical(arguments[0].particle->text) == "에";
            const auto& collection     = arguments[collectionFirst ? 0 : 1];
            const auto& item           = arguments[collectionFirst ? 1 : 0];
            if (particles::canonical(collection.particle->text) != "에"
                || particles::canonical(item.particle->text) != "이") {
                return nullptr;
            }
            auto contains = callBuiltin(word, "포함", {collection.value, item.value});
            return name->name == "있다면" ? contains : negated(word, std::move(contains));
        }
    }
    if (!onlyValue || next_token == nullptr || particles::canonical(arguments[0].particle->text) != "이") {
        return nullptr;
    }

    if (next_token->type == TokenType::IDENTIFIER) {
        if (const auto comparison = condition::bound(next_token->text)) {
            setNextToken();
            return compare(*current_token, *comparison, subject, value);
        }
        if (const auto comparison = condition::size(next_token->text)) {
            setNextToken();
            if (next_token != nullptr && isLinkingWord(*next_token) && next_next_token != nullptr
                && next_next_token->text.starts_with("같")) {
                const bool larger = comparison->op == TokenType::GREATER_THAN;
                throw adviceAt(*current_token, larger ? "크거나 같다" : "작거나 같다", larger ? "이상" : "이하");
            }
            auto result = compare(*current_token, *comparison, subject, value);
            return current_token->text.ends_with("지 않다면") ? negated(*current_token, std::move(result)) : result;
        }
        adviseBound(*next_token);
        return nullptr;
    }

    const bool notEqual = next_token->type == TokenType::조사 && particles::canonical(next_token->text) == "이"
                       && next_next_token != nullptr && next_next_token->text == "아니라면";
    const bool endsHere =
        next_token->type == TokenType::라면 || next_token->type == TokenType::동안
        || next_token->type == TokenType::RPAREN || isLogical(next_token->type);
    if ((!notEqual && !endsHere) || (name && isCallable(name->name))) {
        return nullptr;
    }
    rejectSymbolInsideEquality(valueStart);
    if (notEqual) {
        setNextToken();
        setNextToken();
        return compare(*current_token, {TokenType::NOT_EQUAL, "!="}, subject, value);
    }
    return compare(word, {TokenType::EQUAL, "=="}, subject, value);
}

// '체력이 10 그리고 회원 라면'을 '체력 == (10 그리고 회원)'으로 읽지 않는다
void Parser::rejectSymbolInsideEquality(size_t valueStart) const {
    int depth = 0;
    for (size_t i = valueStart; i <= static_cast<size_t>(current_read_position); i++) {
        const Token& token = *tokens[i];
        depth += depthChange(token.type);
        if (depth == 0 && isLogical(token.type)) {
            throw ParseError("[줄 " + to_string(token.line)
                                 + "] 비교를 이을 때는 '이고'나 '이거나'를 씁니다. (예: 체력이 10이고 회원이라면:)",
                token.line, token.column, token.endColumn);
        }
    }
}
