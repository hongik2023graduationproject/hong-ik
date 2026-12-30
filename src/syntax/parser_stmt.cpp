#include "syntax/ast/literals.h"
#include "syntax/keywords.h"
#include "syntax/parse_error.h"
#include "syntax/parser.h"
#include "syntax/conjugation.h"
#include "syntax/condition_words.h"
#include "syntax/verb_chain.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

using namespace std;

template <typename LeaveLoopStatement>
shared_ptr<Statement> Parser::parseLeaveLoopStatement() {
    const auto keyword = current_token;
    auto statement     = make_shared<LeaveLoopStatement>();
    statement->line    = keyword->line;
    setNextToken();
    finishSentence(*statement);
    if (loopDepth_ == 0) {
        rejectPlacement(*keyword, withJosa("'" + keyword->text + "'", "은", "는") + " 반복문 안에서만 쓸 수 있습니다.");
    }
    return statement;
}

// statement 파싱의 마지막에는 setNextToken()이 실행된다.
shared_ptr<Statement> Parser::parseStatement() {
    // 키워드를 이름으로 쓴 선언: 정수 계속 = 1
    if (isTypeKeyword(current_token->type) && next_next_token != nullptr && next_next_token->type == TokenType::ASSIGN
        && keywords().contains(next_token->text)) {
        throw KeywordAsNameException(*next_token);
    }
    // 변수 선언: 정수 x = 10, 정수? x = 없음, 정수 x, 정수 y = 1, 2
    if (isTypeKeyword(current_token->type) && next_token != nullptr) {
        const bool declaresFunction =
            current_token->type == TokenType::함수 && next_token->type == TokenType::IDENTIFIER && !startsDeclaration();
        if (!declaresFunction && next_token->type != TokenType::LPAREN) {
            return parseInitializationStatement();
        }
    }
    // 클래스 타입 Optional 변수 선언: 클래스명? x = 없음
    if (current_token->type == TokenType::IDENTIFIER && next_token != nullptr
        && next_token->type == TokenType::QUESTION) {
        return parseInitializationStatement();
    }
    // 클래스 타입 변수 선언: 클래스명 변수명 = 값
    if (current_token->type == TokenType::IDENTIFIER && startsDeclaration()) {
        if (const string korean = similar_name::koreanKeyword(current_token->text); !korean.empty()) {
            throw ForeignKeywordException(*current_token, korean);
        }
        return parseInitializationStatement();
    }
    if (current_token->type == TokenType::리턴) {
        return parseReturnStatement();
    }
    if (current_token->type == TokenType::생산) {
        return parseYieldStatement();
    }
    if (current_token->type == TokenType::만약) {
        return parseIfStatement();
    }
    if (current_token->type == TokenType::반복) {
        // 반복 정수 i = 0 부터 10 까지: (for-range) vs 반복 조건 동안: (while)
        // Detect: 반복 TYPE IDENT = ...
        if (next_token != nullptr && isTypeKeyword(next_token->type)) {
            return parseForRangeStatement();
        }
        rejectUntypedRange();
        return parseWhileStatement();
    }
    if (current_token->type == TokenType::각각) {
        return parseForEachStatement();
    }
    if (current_token->type == TokenType::시도) {
        return parseTryCatchStatement();
    }
    if (current_token->type == TokenType::중단) {
        return parseLeaveLoopStatement<BreakStatement>();
    }
    if (current_token->type == TokenType::계속) {
        return parseLeaveLoopStatement<ContinueStatement>();
    }
    if (current_token->type == TokenType::함수 && next_token != nullptr && next_token->type == TokenType::IDENTIFIER) {
        return parseFunctionStatement();
    }
    if (current_token->type == TokenType::가져오기) {
        return parseImportStatement();
    }
    if (current_token->type == TokenType::비교) {
        return parseMatchStatement();
    }
    if (current_token->type == TokenType::클래스) {
        return parseClassStatement();
    }
    // 빈 줄은 무시
    if (current_token->type == TokenType::NEW_LINE) {
        skipToken(TokenType::NEW_LINE);
        return nullptr;
    }
    return parseExpressionStatement();
}

// 타입 뒤에 '이름 =' 또는 '이름,'이 오는지
bool Parser::startsDeclaration() const {
    return next_token != nullptr && next_token->type == TokenType::IDENTIFIER && next_next_token != nullptr
        && (next_next_token->type == TokenType::ASSIGN || next_next_token->type == TokenType::COMMA);
}

// 정수 x = 10 또는 정수? x = 없음
shared_ptr<Statement> Parser::parseInitializationStatement() {
    auto statement = parseDeclaredName();
    if (current_token != nullptr && current_token->type == TokenType::COMMA) {
        return parseUnpackedDeclarations(statement);
    }
    if (current_token != nullptr && current_token->type != TokenType::ASSIGN) {
        rejectBrokenDeclaration(*statement);
    }
    skipToken(TokenType::ASSIGN);
    statement->value = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}

namespace {
    ParseError errorAt(const Token& at, const string& message) {
        return ParseError("[줄 " + to_string(at.line) + "] " + message, at.line, at.column, at.endColumn);
    }

    string firstValueFor(TokenType type) {
        switch (type) {
        case TokenType::정수:
            return "0";
        case TokenType::실수:
            return "0.0";
        case TokenType::문자:
            return "\"\"";
        case TokenType::논리:
            return "거짓";
        case TokenType::배열:
            return "[]";
        case TokenType::사전:
            return "{}";
        default:
            return "없음";
        }
    }

    // 이름 사이에 끼어 이름을 끊는 기호: e-mail
    bool breaksName(TokenType type) {
        return type == TokenType::MINUS || type == TokenType::PLUS || type == TokenType::ASTERISK
            || type == TokenType::SLASH || type == TokenType::PERCENT || type == TokenType::BITWISE_AND
            || type == TokenType::DOT;
    }
} // namespace

// current_token은 '='가 와야 할 자리의 토큰. 알려 줄 말이 없으면 그냥 돌아간다.
void Parser::rejectBrokenDeclaration(const InitializationStatement& declaration) const {
    if (current_token->type == TokenType::NEW_LINE || current_token->type == TokenType::END_OF_FILE) {
        const string type  = declaration.type->text + (declaration.isOptional ? "?" : "");
        const string value = declaration.isOptional ? "없음" : firstValueFor(declaration.type->type);
        throw errorAt(*declaration.nameToken,
            "처음 값을 함께 적습니다. (예: " + type + " " + declaration.name + " = " + value + ")");
    }
    rejectBrokenName(*declaration.nameToken, TokenType::ASSIGN);
}

// 이름이 기호나 빈칸으로 끊겼는지 본다. current_token은 이름 다음 토큰, expected는 그 자리에 와야 할 토큰
void Parser::rejectBrokenName(const Token& name, TokenType expected) const {
    if (current_token == nullptr || current_token->type == expected) {
        return;
    }
    if (breaksName(current_token->type)) {
        throw errorAt(name, "이름에는 글자, 숫자, _만 쓸 수 있습니다.");
    }

    string joined = name.text;
    auto position = static_cast<size_t>(current_read_position);
    while (position < tokens.size()
           && (tokens[position]->type == TokenType::IDENTIFIER || tokens[position]->type == TokenType::INTEGER)) {
        joined += "_" + tokens[position]->text;
        position++;
    }
    const bool split = joined != name.text && position < tokens.size();
    if (split && tokens[position]->type == expected) {
        throw errorAt(name, "이름에는 빈칸을 쓸 수 없습니다. (예: " + joined + ")");
    }
}

// 반복 i = 0 부터 3 까지. current_token은 '반복'
void Parser::rejectUntypedRange() const {
    if (next_token == nullptr || next_token->type != TokenType::IDENTIFIER || next_next_token == nullptr
        || next_next_token->type != TokenType::ASSIGN) {
        return;
    }
    for (auto i = static_cast<size_t>(current_read_position);
        i < tokens.size() && tokens[i]->type != TokenType::NEW_LINE; i++) {
        if (tokens[i]->type != TokenType::STRING
            && (tokens[i]->text.ends_with("부터") || tokens[i]->text.ends_with("까지"))) {
            throw errorAt(
                *next_token, "변수 앞에 타입을 적습니다. (예: 반복 정수 " + next_token->text + " = 0 부터 3 까지)");
        }
    }
}

// 선언하는 이름 자리인지 확인한다.
void Parser::checkDeclaredName() {
    if (current_token != nullptr
        && (current_token->type == TokenType::INTEGER || current_token->type == TokenType::FLOAT)) {
        throw errorAt(*current_token, "이름은 숫자로 시작할 수 없습니다.");
    }
    checkToken(TokenType::IDENTIFIER);
}

// 선언의 '=' 앞부분: 정수 x, 정수? x
shared_ptr<InitializationStatement> Parser::parseDeclaredName() {
    auto statement  = make_shared<InitializationStatement>();
    statement->line = current_token ? current_token->line : 0;

    statement->type = current_token;
    setNextToken();

    // Optional 타입: 타입? 형태
    if (current_token != nullptr && current_token->type == TokenType::QUESTION) {
        statement->isOptional = true;
        skipToken(TokenType::QUESTION);
    }

    checkDeclaredName();
    statement->name      = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);
    return statement;
}

// 정수 몫, 정수 나머지 = 나누기(17, 5)
shared_ptr<UnpackStatement> Parser::parseUnpackedDeclarations(shared_ptr<InitializationStatement> first) {
    auto statement  = make_shared<UnpackStatement>();
    statement->line = first->line;
    vector<shared_ptr<InitializationStatement>> declarations{std::move(first)};

    while (current_token != nullptr && current_token->type == TokenType::COMMA) {
        skipToken(TokenType::COMMA);
        const bool untyped = current_token != nullptr && current_token->type == TokenType::IDENTIFIER
                          && next_token != nullptr
                          && (next_token->type == TokenType::ASSIGN || next_token->type == TokenType::COMMA);
        if (untyped) {
            throw errorAt(*current_token,
                "여러 변수를 한 번에 선언할 때는 이름마다 타입을 적습니다. (예: 정수 가, 정수 나 = 1, 2)");
        }
        declarations.push_back(parseDeclaredName());
    }
    vector<shared_ptr<UnpackedElement>> elements;
    for (size_t i = 0; i < declarations.size(); i++) {
        elements.push_back(make_shared<UnpackedElement>(i));
        declarations[i]->value = elements.back();
        statement->targets.push_back(declarations[i]);
    }

    skipToken(TokenType::ASSIGN);
    statement->value = parseUnpackedValue(elements);
    return statement;
}

// a, 배열[0] = 배열[0], a. current_token은 첫 대상의 마지막 토큰
shared_ptr<UnpackStatement> Parser::parseUnpackedAssignments(shared_ptr<Expression> first, long long line) {
    auto statement  = make_shared<UnpackStatement>();
    statement->line = line;
    checkAssignable(*first, *next_token);
    vector<shared_ptr<Expression>> targets{std::move(first)};

    setNextToken();
    while (current_token != nullptr && current_token->type == TokenType::COMMA) {
        skipToken(TokenType::COMMA);
        targets.push_back(parseExpression(Precedence::LOWEST));
        setNextToken();
    }
    checkToken(TokenType::ASSIGN);
    vector<shared_ptr<UnpackedElement>> elements;
    for (size_t i = 0; i < targets.size(); i++) {
        checkAssignable(*targets[i], *current_token);
        elements.push_back(make_shared<UnpackedElement>(i));
        auto target  = makeAssignment(targets[i], nullptr, elements.back());
        target->line = line;
        statement->targets.push_back(target);
    }

    skipToken(TokenType::ASSIGN);
    statement->value = parseUnpackedValue(elements);
    return statement;
}

// 나눠 담을 값. '1, 2'처럼 늘어놓으면 튜플로 묶는다.
shared_ptr<Expression> Parser::parseUnpackedValue(const vector<shared_ptr<UnpackedElement>>& elements) {
    auto value = parseExpression(Precedence::LOWEST);
    setNextToken();
    if (current_token != nullptr && current_token->type == TokenType::COMMA) {
        auto tuple  = make_shared<TupleLiteral>();
        tuple->line = value->line;
        tuple->elements.push_back(value);
        while (current_token != nullptr && current_token->type == TokenType::COMMA) {
            skipToken(TokenType::COMMA);
            tuple->elements.push_back(parseExpression(Precedence::LOWEST));
            setNextToken();
        }
        value = tuple;
    }
    skipToken(TokenType::NEW_LINE);
    if (auto* tuple = dynamic_cast<TupleLiteral*>(value.get())) {
        for (size_t i = 0; i < min(elements.size(), tuple->elements.size()); i++) {
            elements[i]->written = tuple->elements[i];
        }
    }
    return value;
}

// 식 하나, 또는 '식 = 값'·'식 += 값' 꼴의 대입
shared_ptr<Statement> Parser::parseExpressionStatement() {
    const long long line = current_token->line;
    readsStatement_      = true;
    const auto verb      = parseVerbAlone();
    auto expression      = verb ? verb : parseExpression(Precedence::LOWEST);
    readsStatement_      = false;

    if (next_token != nullptr && (next_token->type == TokenType::ASSIGN || isCompoundAssignToken(next_token->type))) {
        setNextToken();
        return parseAssignment(expression, line);
    }
    if (next_token != nullptr && next_token->type == TokenType::COMMA) {
        return parseUnpackedAssignments(expression, line);
    }

    shared_ptr<Statement> statement = increment(expression);
    if (!statement) {
        statement = make_shared<ExpressionStatement>(expression);
    }
    statement->line = line;
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}

// current_token은 대입 연산자
shared_ptr<Statement> Parser::parseAssignment(const shared_ptr<Expression>& target, long long line) {
    auto op = current_token;
    checkAssignable(*target, *op);

    setNextToken();
    auto value      = parseExpression(Precedence::LOWEST);
    auto statement  = makeAssignment(target, op->type == TokenType::ASSIGN ? nullptr : op, value);
    statement->line = line;
    setNextToken();
    finishSentence(*statement);
    return statement;
}

// 한국어 문장의 서술어가 있으면 담고 줄을 마친다
void Parser::finishSentence(Statement& statement) {
    if (current_token != nullptr && current_token->type == TokenType::어미) {
        statement.ending = current_token;
        setNextToken();
    }
    skipToken(TokenType::NEW_LINE);
}

void Parser::checkAssignable(const Expression& target, const Token& op) {
    auto* variable        = dynamic_cast<const IdentifierExpression*>(&target);
    const bool assignable = variable ? variable->name != "자기" && variable->name != "부모" : isPlace(target);
    if (!assignable) {
        throw ParseError(
            "[줄 " + to_string(op.line) + "] '" + op.text + "'의 왼쪽에는 변수, 인덱스, 필드만 올 수 있습니다.",
            op.line, op.column, op.endColumn);
    }
}

shared_ptr<Statement> Parser::makeAssignment(
    const shared_ptr<Expression>& target, const shared_ptr<Token>& op, const shared_ptr<Expression>& value) {
    if (auto* member = dynamic_cast<MemberAccessExpression*>(target.get())) {
        auto statement    = make_shared<MemberAssignmentStatement>();
        statement->object = member->object;
        statement->member = member->member;
        statement->op     = op;
        statement->value  = value;
        return statement;
    }
    if (auto* possessive = dynamic_cast<PossessiveExpression*>(target.get())) { // 철수의 잔액 = 3
        auto member    = make_shared<MemberAccessExpression>();
        member->line   = possessive->line;
        member->object = possessive->owner;
        member->member = possessive->name->name;
        return makeAssignment(member, op, value);
    }
    if (auto* element = dynamic_cast<IndexExpression*>(target.get())) {
        auto statement        = make_shared<IndexAssignmentStatement>();
        statement->collection = element->name;
        statement->index      = element->index;
        statement->op         = op;
        statement->value      = value;
        return statement;
    }
    const string& name = dynamic_cast<IdentifierExpression&>(*target).name;
    if (op) {
        auto statement   = make_shared<CompoundAssignmentStatement>();
        statement->name  = name;
        statement->op    = op;
        statement->value = value;
        return statement;
    }
    auto statement   = make_shared<AssignmentStatement>();
    statement->name  = name;
    statement->value = value;
    return statement;
}

// 필드나 원소처럼 값을 담을 수 있는 식인가? 변수는 뺀다.
bool Parser::isPlace(const Expression& expression) {
    return dynamic_cast<const MemberAccessExpression*>(&expression)
        || dynamic_cast<const PossessiveExpression*>(&expression) || dynamic_cast<const IndexExpression*>(&expression);
}

// 한 문장으로 쓴 '필드++'와 '배열[0]++'는 '+= 1'과 같다. 그 밖의 식이면 nullptr
shared_ptr<Statement> Parser::increment(const shared_ptr<Expression>& expression) {
    auto* postfix = dynamic_cast<PostfixExpression*>(expression.get());
    if (!postfix || !isPlace(*postfix->left)) {
        return nullptr;
    }
    const bool increasing = postfix->token->type == TokenType::INCREMENT;
    auto op               = make_shared<Token>(*postfix->token);
    op->type              = increasing ? TokenType::PLUS_ASSIGN : TokenType::MINUS_ASSIGN;
    op->text              = increasing ? "+=" : "-=";
    auto one              = make_shared<IntegerLiteral>();
    one->token            = postfix->token;
    one->line             = postfix->line;
    one->value            = 1;
    return makeAssignment(postfix->left, op, one);
}

shared_ptr<ReturnStatement> Parser::parseReturnStatement() {
    const long long startLine = current_token ? current_token->line : 0;
    skipToken(TokenType::리턴);
    auto statement  = make_shared<ReturnStatement>();
    statement->line = startLine;
    if (current_token != nullptr
        && (current_token->type == TokenType::NEW_LINE || current_token->type == TokenType::어미)) {
        auto nothing          = make_shared<NullLiteral>();
        nothing->line         = startLine;
        nothing->token        = current_token;
        statement->expression = nothing;
        finishSentence(*statement);
        return statement;
    }
    const auto value      = current_token;
    statement->expression = parseExpression(Precedence::LOWEST);
    setNextToken();
    finishSentence(*statement);
    if (inConstructor_) {
        rejectPlacement(*value, "생성자는 값을 돌려줄 수 없습니다. '리턴'만 씁니다.");
    }
    return statement;
}

shared_ptr<BlockStatement> Parser::parseBlockStatement() {
    auto statement  = make_shared<BlockStatement>();
    statement->line = current_token ? current_token->line : 0;
    skipToken(TokenType::START_BLOCK);
    blockDepth_++;

    while (current_token != nullptr && current_token->type != TokenType::END_BLOCK) {
        auto stmt = parseStatement();
        if (stmt != nullptr) {
            statement->statements.push_back(stmt);
        }
    }
    blockDepth_--;
    validateVerbChain(statement->statements);
    skipToken(TokenType::END_BLOCK);

    return statement;
}

shared_ptr<BlockStatement> Parser::parseLoopBody() {
    loopDepth_++;
    auto body = parseBlockStatement();
    loopDepth_--;
    return body;
}

shared_ptr<BlockStatement> Parser::parseFunctionBody(bool isConstructor) {
    const int outerLoopDepth      = std::exchange(loopDepth_, 0);
    const bool outerInConstructor = std::exchange(inConstructor_, isConstructor);
    auto body                     = parseBlockStatement();
    loopDepth_                    = outerLoopDepth;
    inConstructor_                = outerInConstructor;
    return body;
}

// 만약 조건 라면:
//     ...
// 아니면 만약 조건 라면:     ← else-if 체인 (길이 제한 없음, 마지막 '아니면:'은 선택)
//     ...
// 아니면:
//     ...
//
// '아니면 만약 …'은 문법 설탕이다. else 블록 안에 중첩 if 하나만 든 것으로 파싱하므로
// (then = { IfStatement }) 평가기·컴파일러·타입 검사기·심볼 수집기가 따로 알 필요가 없고,
// 블록 스코프도 기존 if/else와 같다 — 각 분기 안의 선언은 그 분기 밖에서 보이지 않는다.
// 체인은 파서에서 반복문으로 펼쳐 만든다 (긴 체인에서도 파서 재귀가 깊어지지 않음).
shared_ptr<IfStatement> Parser::parseIfStatement() {
    auto head = parseIfHead();
    auto tail = head;

    while (current_token != nullptr && current_token->type == TokenType::아니면) {
        auto elseToken = current_token;
        setNextToken();

        if (current_token != nullptr && current_token->type == TokenType::만약) {
            auto elseIf     = parseIfHead();
            auto elseBlock  = make_shared<BlockStatement>();
            elseBlock->line = elseIf->line;
            elseBlock->statements.push_back(elseIf);
            tail->then = elseBlock;
            tail       = elseIf;
            continue;
        }

        if (current_token == nullptr || current_token->type != TokenType::COLON) {
            const Token& at = current_token ? *current_token : *elseToken;
            throw ParseError(
                "[줄 " + to_string(at.line) + "] '아니면' 뒤에는 ':' 또는 '만약 <조건> 라면:'이 와야 합니다.", at.line,
                at.column, at.endColumn);
        }
        skipToken(TokenType::COLON);
        skipToken(TokenType::NEW_LINE);
        tail->then = parseBlockStatement();
        if (current_token != nullptr && current_token->type == TokenType::아니면) {
            throw ParseError("[줄 " + to_string(current_token->line)
                                 + "] '아니면:' 블록 뒤에는 '아니면'이 더 올 수 없습니다. "
                                   "'아니면 만약 … 라면:' 분기는 마지막 '아니면:'보다 앞에 두세요.",
                current_token->line, current_token->column, current_token->endColumn);
        }
        break;
    }

    return head;
}

// '만약 조건 라면:' + 본문 블록. else 부분은 parseIfStatement가 붙인다.
shared_ptr<IfStatement> Parser::parseIfHead() {
    auto statement  = make_shared<IfStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::만약);
    statement->condition = parseCondition();
    setNextToken();
    skipToken(TokenType::라면);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->consequence = parseBlockStatement();
    return statement;
}

// 반복 조건 동안:
shared_ptr<WhileStatement> Parser::parseWhileStatement() {
    auto statement  = make_shared<WhileStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::반복);
    statement->condition = parseCondition();
    setNextToken();
    skipToken(TokenType::동안);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseLoopBody();

    return statement;
}

// 각각 정수 원소 배열 에서:
shared_ptr<ForEachStatement> Parser::parseForEachStatement() {
    auto statement  = make_shared<ForEachStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::각각);

    // 타입 원소명
    checkTypeName(*current_token);
    statement->elementType = current_token;
    setNextToken();
    statement->elementOptional = skipOptionalMark();

    rejectUntypedElement(*statement->elementType);
    checkDeclaredName();
    statement->elementName = current_token->text;
    statement->nameToken   = current_token;
    skipToken(TokenType::IDENTIFIER);

    // 반복 대상 표현식
    statement->iterable = parseExpression(Precedence::LOWEST);
    setNextToken();

    skipToken(TokenType::에서);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseLoopBody();

    return statement;
}

// 각각 과일 과일들 에서: 처럼 타입을 빠뜨리면 변수가 타입 자리에, 반복할 값이 변수 자리에 온다. type 다음을 본다.
void Parser::rejectUntypedElement(const Token& type) const {
    if (type.type != TokenType::IDENTIFIER || current_token == nullptr) {
        return;
    }
    const string& word    = current_token->text;
    const bool isFunction = names_->functions.contains(word) || particles::exampleCalls().contains(word);
    const bool isCall     = isFunction && next_token != nullptr && next_token->type == TokenType::LPAREN
                         && next_token->column == current_token->endColumn;
    const bool hasElement = current_token->type == TokenType::IDENTIFIER && next_token != nullptr && !isCall
                         && prefixParseFunctions.contains(next_token->type);
    if (!hasElement) {
        throw errorAt(type, "변수 앞에 타입을 적습니다. (예: 각각 문자 " + type.text + " …)");
    }
}

// 시도:
//     ...
// 실패 오류:
//     ...
shared_ptr<TryCatchStatement> Parser::parseTryCatchStatement() {
    auto statement  = make_shared<TryCatchStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::시도);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->tryBody = parseBlockStatement();

    skipToken(TokenType::실패);
    checkToken(TokenType::IDENTIFIER);
    statement->errorName = current_token->text;
    skipToken(TokenType::IDENTIFIER);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->catchBody = parseBlockStatement();

    return statement;
}

// (타입 이름, 타입? 이름, 타입 이름 = 기본값)
void Parser::parseParameters(vector<shared_ptr<Token>>& types, vector<shared_ptr<IdentifierExpression>>& names,
    vector<bool>& optionals, vector<shared_ptr<Expression>>& defaults, vector<string>* particles) {
    skipToken(TokenType::LPAREN);
    while (current_token != nullptr && current_token->type != TokenType::RPAREN) {
        types.push_back(current_token);
        setNextToken();
        optionals.push_back(skipOptionalMark());

        rejectLoneParameter(*types.back());
        checkDeclaredName();
        auto name   = make_shared<IdentifierExpression>();
        name->line  = current_token->line;
        name->name  = current_token->text;
        name->token = current_token;
        names.push_back(name);
        skipToken(TokenType::IDENTIFIER);
        const string particle = parseParameterParticle(particles);
        if (particles != nullptr) {
            particles->push_back(particle);
        }

        defaults.push_back(nullptr);
        if (current_token != nullptr && current_token->type == TokenType::ASSIGN) {
            skipToken(TokenType::ASSIGN);
            defaults.back() = parseExpression(Precedence::LOWEST);
            setNextToken();
        }
        if (current_token == nullptr || current_token->type != TokenType::COMMA) {
            break;
        }
        skipToken(TokenType::COMMA);
    }
    skipToken(TokenType::RPAREN);
}

void Parser::checkTypeName(const Token& word) {
    if (!isTypeKeyword(word.type) && word.type != TokenType::IDENTIFIER) {
        throw errorAt(word, "타입 이름을 적습니다. (예: 정수, 문자, 학생)");
    }
}

// 함수 더하기(a, b): 처럼 낱말 하나만 적은 매개변수
void Parser::rejectLoneParameter(const Token& word) const {
    checkTypeName(word);
    const bool endsNow = current_token != nullptr
                      && (current_token->type == TokenType::COMMA || current_token->type == TokenType::RPAREN
                          || current_token->type == TokenType::ASSIGN);
    if (endsNow) {
        throw errorAt(word, "매개변수는 '타입 이름'으로 적습니다. (예: 정수 a)");
    }
}

// '->' 바로 뒤. 돌려주는 값이 없다는 뜻으로 적은 '없음'은 타입이 아니다.
void Parser::rejectNothingAsReturnType() const {
    if (current_token != nullptr && current_token->type == TokenType::없음) {
        throw errorAt(*current_token, "돌려주는 값이 없으면 '->'를 적지 않습니다.");
    }
}

// 매개변수 이름 뒤의 조사: 문자 내용 을. 없으면 빈 문자열. 부를 때 쓰는 표는 KnownNames::collect가 만든다.
// earlier는 앞의 매개변수들이 받는 조사다. 조사를 적을 수 없는 자리면 nullptr
string Parser::parseParameterParticle(const vector<string>* earlier) {
    if (current_token && current_token->type == TokenType::STRING) {
        throw errorAt(*current_token, "매개변수의 조사는 따옴표 없이 적습니다. (예: 정수 값 을)");
    }
    const string particle = current_token == nullptr ? "" : particles::canonical(current_token->text);
    const auto fail = [&](const string& message) {
        return ParseError("[줄 " + to_string(current_token->line) + "] " + message, current_token->line,
            current_token->column, current_token->endColumn);
    };
    if (particle.empty() || particle == "의") {
        if (current_token && current_token->type == TokenType::조사) {
            throw fail("'" + current_token->text + "' — 매개변수에 쓸 수 없는 조사입니다. "
                       "이/가, 을/를, 에, 에게, 에서, 로/으로, 와/과 중에서 고르세요.");
        }
        return "";
    }
    if (earlier == nullptr) {
        throw fail("메서드와 생성자의 매개변수에는 조사를 적을 수 없습니다. 함수에만 적습니다.");
    }
    if (ranges::find(*earlier, particle, particles::canonical) != earlier->end()) {
        throw fail(
            "조사 '" + particles::describe(particle) + "'이 두 번 나왔습니다. 매개변수마다 다른 조사를 적습니다.");
    }
    const string written = current_token->text;
    setNextToken();
    return written;
}

// 타입 뒤의 '?'가 있으면 건너뛰고 true
bool Parser::skipOptionalMark() {
    if (current_token == nullptr || current_token->type != TokenType::QUESTION) {
        return false;
    }
    skipToken(TokenType::QUESTION);
    return true;
}

// 함수 이름(타입 파라미터, 타입 파라미터2) -> 리턴타입:
shared_ptr<FunctionStatement> Parser::parseFunctionStatement(bool isMethod) {
    auto statement  = make_shared<FunctionStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::함수);

    checkToken(TokenType::IDENTIFIER);
    statement->name      = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);

    parseParameters(statement->parameterTypes, statement->parameters, statement->parameterOptionals,
        statement->defaultValues, isMethod ? nullptr : &statement->parameterParticles);

    // 리턴 타입 (선택)
    if (current_token->type == TokenType::RIGHT_ARROW) {
        skipToken(TokenType::RIGHT_ARROW);
        rejectNothingAsReturnType();
        checkTypeName(*current_token);
        statement->returnType = current_token;
        setNextToken();
        // Optional 리턴 타입: -> 타입?
        if (current_token != nullptr && current_token->type == TokenType::QUESTION) {
            statement->returnTypeOptional = true;
            skipToken(TokenType::QUESTION);
        }
    }

    if (current_token && current_token->type == TokenType::IDENTIFIER && current_token->text == "활용") {
        if (isMethod) {
            throw conjugation::error(*current_token, "활용은 일반 함수에만 선언할 수 있습니다.");
        }
        size_t end = static_cast<size_t>(current_read_position);
        conjugation::read(tokens, end, *statement->nameToken);
        while (static_cast<size_t>(current_read_position) < end) {
            setNextToken();
        }
    }
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseFunctionBody();

    return statement;
}

// 비교 표현식:
//     경우 값1:
//         ...
//     경우 값2:
//         ...
//     기본:
//         ...
shared_ptr<MatchStatement> Parser::parseMatchStatement() {
    auto statement  = make_shared<MatchStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::비교);
    statement->subject = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    skipToken(TokenType::START_BLOCK);

    while (current_token != nullptr && current_token->type != TokenType::END_BLOCK) {
        if (current_token->type == TokenType::경우) {
            if (statement->defaultBody) {
                throw errorAt(*current_token, "'기본'은 '비교'의 마지막에 적습니다.");
            }
            skipToken(TokenType::경우);

            std::shared_ptr<Expression> caseValue;

            // 타입 패턴: 경우 정수:, 경우 실수:, 경우 문자:, 경우 논리:, 경우 배열:, 경우 사전:
            if (current_token != nullptr
                && (current_token->type == TokenType::정수 || current_token->type == TokenType::실수
                    || current_token->type == TokenType::문자 || current_token->type == TokenType::논리
                    || current_token->type == TokenType::배열 || current_token->type == TokenType::사전)
                && next_token != nullptr
                && (next_token->type == TokenType::COLON || next_token->type == TokenType::만약)) {
                auto typePattern       = std::make_shared<TypePatternExpression>();
                typePattern->line      = current_token->line;
                typePattern->typeToken = current_token;
                caseValue              = typePattern;
                setNextToken(); // skip type keyword
            } else {
                caseValue = parseExpression(Precedence::LOWEST);
                setNextToken();

                // 경계 패턴: 경우 5 이상:
                if (const auto bound = current_token == nullptr || current_token->type != TokenType::IDENTIFIER
                                         ? nullopt : condition::bound(current_token->text)) {
                    auto boundPattern   = std::make_shared<BoundPatternExpression>();
                    boundPattern->line  = current_token->line;
                    boundPattern->op    = bound->op;
                    boundPattern->word  = current_token->text;
                    boundPattern->value = caseValue;
                    caseValue           = boundPattern;
                    setNextToken();
                }

                // 범위 패턴: 경우 1~5:
                if (current_token != nullptr && current_token->type == TokenType::TILDE) {
                    setNextToken(); // skip ~
                    auto endExpr        = parseExpression(Precedence::LOWEST);
                    auto rangePattern   = std::make_shared<RangePatternExpression>();
                    rangePattern->line  = caseValue ? caseValue->line : 0;
                    rangePattern->start = caseValue;
                    rangePattern->end   = endExpr;
                    caseValue           = rangePattern;
                    setNextToken();
                }
            }

            // 조건 가드: 경우 x 만약 x > 0:
            std::shared_ptr<Expression> guard = nullptr;
            if (current_token != nullptr && current_token->type == TokenType::만약) {
                setNextToken(); // skip 만약
                guard = parseExpression(Precedence::LOWEST);
                setNextToken();
            }

            statement->caseValues.push_back(caseValue);
            statement->caseGuards.push_back(guard);
            skipToken(TokenType::COLON);
            skipToken(TokenType::NEW_LINE);
            statement->caseBodies.push_back(parseBlockStatement());
        } else if (current_token->type == TokenType::기본) {
            if (statement->defaultBody) {
                throw errorAt(*current_token, "'기본'은 한 번만 적습니다.");
            }
            skipToken(TokenType::기본);
            skipToken(TokenType::COLON);
            skipToken(TokenType::NEW_LINE);
            statement->defaultBody = parseBlockStatement();
        } else if (current_token->type == TokenType::NEW_LINE) {
            skipToken(TokenType::NEW_LINE);
        } else {
            break;
        }
    }

    skipToken(TokenType::END_BLOCK);
    return statement;
}

// 다른 언어처럼 적은 상속: 고양이(동물), 고양이 상속 동물, 고양이 extends 동물, 고양이: 동물. current_token은 이름 다음
// 토큰
void Parser::rejectForeignInheritance(const string& child) const {
    if (current_token == nullptr || next_token == nullptr || next_token->type != TokenType::IDENTIFIER
        || next_next_token == nullptr) {
        return;
    }
    const TokenType after    = next_next_token->type;
    const bool endsLine      = after == TokenType::COLON || after == TokenType::NEW_LINE;
    const bool inParentheses = current_token->type == TokenType::LPAREN && after == TokenType::RPAREN;
    const bool followsWord   = endsLine && (current_token->text == "상속" || current_token->text == "extends");
    const bool followsColon  = endsLine && current_token->type == TokenType::COLON;
    if (inParentheses || followsWord || followsColon) {
        throw errorAt(*current_token, "상속은 '<'로 적습니다. (예: 클래스 " + child + " < " + next_token->text + ":)");
    }
}

// 클래스 이름:
//     타입 필드명
//     타입 필드명 = 기본값
//     생성(타입 파라미터):
//         자기.필드 = 값
//     함수 메서드(타입 파라미터) -> 리턴타입:
//         ...
shared_ptr<ClassStatement> Parser::parseClassStatement() {
    const auto keyword = current_token;
    auto statement     = make_shared<ClassStatement>();
    statement->line    = keyword->line;
    skipToken(TokenType::클래스);

    checkToken(TokenType::IDENTIFIER);
    statement->name      = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);
    rejectForeignInheritance(statement->name);

    // 상속: 클래스 자식 < 부모:
    if (current_token != nullptr && current_token->type == TokenType::LESS_THAN) {
        skipToken(TokenType::LESS_THAN);
        checkToken(TokenType::IDENTIFIER);
        statement->parentName = current_token->text;
        skipToken(TokenType::IDENTIFIER);
    }

    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);
    if (blockDepth_ > 0) {
        rejectPlacement(*keyword, "클래스는 맨 바깥에서만 선언할 수 있습니다.");
    }
    const string bodyAdvice = " 클래스 아래에는 필드나 함수를 네 칸 들여 하나는 적으세요. (예: 정수 값 = 0)";
    if (current_token == nullptr) {
        throw NoTokenException(*tokens[current_read_position - 1], TokenType::START_BLOCK, bodyAdvice);
    }
    if (current_token->type != TokenType::START_BLOCK) {
        throw UnexpectedTokenException(TokenType::START_BLOCK, *current_token, bodyAdvice);
    }

    skipToken(TokenType::START_BLOCK);
    blockDepth_++;

    while (current_token != nullptr && current_token->type != TokenType::END_BLOCK) {
        if (current_token->type == TokenType::NEW_LINE) {
            skipToken(TokenType::NEW_LINE);
            continue;
        }

        // 필드 선언: 타입 필드명, 타입? 필드명, 타입 필드명 = 기본값
        if (isTypeKeyword(current_token->type) || current_token->type == TokenType::IDENTIFIER) {
            if (current_token->type != TokenType::함수 || next_next_token == nullptr
                || next_next_token->type != TokenType::LPAREN) {
                statement->fieldTypes.push_back(current_token);
                setNextToken();
                statement->fieldOptionals.push_back(skipOptionalMark());
                checkDeclaredName();
                statement->fieldNames.push_back(current_token->text);
                statement->fieldNameTokens.push_back(current_token);
                skipToken(TokenType::IDENTIFIER);
                statement->fieldDefaults.push_back(nullptr);
                if (current_token != nullptr && current_token->type == TokenType::ASSIGN) {
                    skipToken(TokenType::ASSIGN);
                    statement->fieldDefaults.back() = parseExpression(Precedence::LOWEST);
                    setNextToken();
                } else {
                    rejectBrokenName(*statement->fieldNameTokens.back(), TokenType::NEW_LINE);
                    rejectBrokenName(*statement->fieldNameTokens.back(), TokenType::ASSIGN);
                }
                skipToken(TokenType::NEW_LINE);
                continue;
            }
        }

        // 생성자: 생성(타입 파라미터):
        if (current_token->type == TokenType::생성) {
            skipToken(TokenType::생성);
            parseParameters(statement->constructorParamTypes, statement->constructorParams,
                statement->constructorParamOptionals, statement->constructorDefaults);
            skipToken(TokenType::COLON);
            skipToken(TokenType::NEW_LINE);
            statement->constructorBody = parseFunctionBody(/*isConstructor=*/true);
            continue;
        }

        // 메서드: 함수 이름(타입 파라미터) -> 리턴타입:
        if (current_token->type == TokenType::함수) {
            statement->methods.push_back(parseFunctionStatement(/*isMethod=*/true));
            continue;
        }

        if (current_token->type == TokenType::클래스) {
            parseClassStatement();
            continue;
        }

        if (current_token->type == TokenType::가져오기) {
            parseImportStatement();
            continue;
        }

        break;
    }

    blockDepth_--;
    skipToken(TokenType::END_BLOCK);
    return statement;
}

// 반복 정수 i = 0 부터 10 까지:
shared_ptr<ForRangeStatement> Parser::parseForRangeStatement() {
    auto statement  = make_shared<ForRangeStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::반복);

    statement->varType = current_token;
    setNextToken();

    checkDeclaredName();
    statement->varName   = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);

    skipToken(TokenType::ASSIGN);

    statement->startExpr = parseExpression(Precedence::LOWEST);
    setNextToken();

    skipToken(TokenType::부터);

    statement->endExpr = parseExpression(Precedence::LOWEST);
    setNextToken();

    // '전'은 이 자리에서만 뜻이 있어 키워드로 잡지 않는다.
    if (current_token != nullptr && current_token->type == TokenType::IDENTIFIER && current_token->text == "전") {
        statement->includesEnd = false;
        setNextToken();
    }
    skipToken(TokenType::까지);
    // '포함(...)'은 함수 호출이다. '포함 -1씩'은 끝값을 포함하는 역순 반복이다.
    if (current_token != nullptr && current_token->type == TokenType::IDENTIFIER && current_token->text == "포함"
        && next_token != nullptr && next_token->type != TokenType::LPAREN) {
        if ((next_token->type == TokenType::IDENTIFIER && next_token->text == "씩")
            || (next_token->type != TokenType::MINUS && getPrecedence.count(next_token->type))) {
            throw errorAt(*current_token, "간격에 변수 '포함'을 쓰려면 식을 괄호로 묶습니다. (예: (포함)씩)");
        }
        if (!statement->includesEnd) {
            throw errorAt(*current_token, "'전까지'와 '포함'을 함께 쓸 수 없습니다.");
        }
        setNextToken();
    }
    if (current_token != nullptr && current_token->type != TokenType::COLON
        && current_token->type != TokenType::NEW_LINE) {
        statement->stepExpr = parseExpression(Precedence::LOWEST);
        setNextToken();
        // '씩'은 이 자리에서만 뜻이 있어 키워드로 잡지 않는다.
        if (current_token == nullptr || current_token->type != TokenType::IDENTIFIER || current_token->text != "씩") {
            throw ParseError(
                "[줄 " + to_string(statement->line) + "] 반복 간격 뒤에는 '씩'이 와야 합니다. (예: 0 부터 10 까지 2씩)",
                statement->line, 0, 0);
        }
        setNextToken();
    }
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseLoopBody();

    return statement;
}

// 가져오기 "파일명.hik"
shared_ptr<ImportStatement> Parser::parseImportStatement() {
    const auto keyword = current_token;
    auto statement     = make_shared<ImportStatement>();
    statement->line    = keyword->line;
    skipToken(TokenType::가져오기);
    checkToken(TokenType::STRING);
    statement->filename = current_token->text;
    skipToken(TokenType::STRING);
    skipToken(TokenType::NEW_LINE);
    if (blockDepth_ > 0) {
        rejectPlacement(*keyword, "가져오기는 맨 바깥에서만 쓸 수 있습니다.");
    }
    return statement;
}

shared_ptr<YieldStatement> Parser::parseYieldStatement() {
    const long long startLine = current_token ? current_token->line : 0;
    skipToken(TokenType::생산);
    auto statement        = make_shared<YieldStatement>();
    statement->line       = startLine;
    statement->expression = parseExpression(Precedence::LOWEST);
    setNextToken();
    finishSentence(*statement);
    return statement;
}
