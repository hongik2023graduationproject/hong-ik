#include "syntax/parser.h"

#include "syntax/parse_error.h"
#include <stdexcept>

using namespace std;

// statement 파싱의 마지막에는 setNextToken()이 실행된다.
shared_ptr<Statement> Parser::parseStatement() {
    // Optional 변수 선언: 정수? x = 없음
    if (isTypeKeyword(current_token->type) && next_token != nullptr
        && next_token->type == TokenType::QUESTION) {
        return parseInitializationStatement();
    }
    // 변수 선언: 정수 x = 10
    if (isTypeKeyword(current_token->type) && next_token != nullptr
        && next_token->type == TokenType::IDENTIFIER && next_next_token != nullptr
        && next_next_token->type == TokenType::ASSIGN) {
        return parseInitializationStatement();
    }
    // 클래스 타입 Optional 변수 선언: 클래스명? x = 없음
    if (current_token->type == TokenType::IDENTIFIER && next_token != nullptr
        && next_token->type == TokenType::QUESTION) {
        return parseInitializationStatement();
    }
    // 클래스 타입 변수 선언: 클래스명 변수명 = 값
    if (current_token->type == TokenType::IDENTIFIER && next_token != nullptr
        && next_token->type == TokenType::IDENTIFIER && next_next_token != nullptr
        && next_next_token->type == TokenType::ASSIGN) {
        return parseInitializationStatement();
    }
    // 멤버 대입: 자기.필드 = 값
    if (current_token->type == TokenType::자기 && next_token != nullptr
        && next_token->type == TokenType::DOT) {
        // 멤버 대입인지 확인: 자기.필드 = 값 또는 자기.필드 += 값
        // 이 경우는 expression statement로 처리하되, 특별한 대입 처리는 evaluator에서 함
        // 여기서는 parseExpressionStatement로 넘김
        // 하지만 대입문인지 확인 필요
        // tokens[pos]=자기, pos+1=DOT, pos+2=IDENTIFIER, pos+3=ASSIGN?
        auto pos = current_read_position;
        if (pos + 3 < static_cast<long long>(tokens.size())
            && tokens[pos + 1]->type == TokenType::DOT
            && tokens[pos + 2]->type == TokenType::IDENTIFIER
            && tokens[pos + 3]->type == TokenType::ASSIGN) {
            // 멤버 대입문: 자기.필드 = 값
            auto stmt = make_shared<AssignmentStatement>();
            stmt->line = current_token->line;
            skipToken(TokenType::자기);
            skipToken(TokenType::DOT);
            stmt->name = "자기." + current_token->text;
            skipToken(TokenType::IDENTIFIER);
            skipToken(TokenType::ASSIGN);
            stmt->value = parseExpression(Precedence::LOWEST);
            setNextToken();
            skipToken(TokenType::NEW_LINE);
            return stmt;
        }
    }
    // Index assignment: 변수[인덱스] = 값
    if (current_token->type == TokenType::IDENTIFIER && next_token != nullptr
        && next_token->type == TokenType::LBRACKET) {
        auto pos = current_read_position;
        int bracketDepth = 0;
        bool isIndexAssign = false;
        // Start at pos + 2 to skip the IDENTIFIER and opening LBRACKET
        for (auto p = pos + 2; p < static_cast<long long>(tokens.size()); p++) {
            if (tokens[p]->type == TokenType::LBRACKET) bracketDepth++;
            else if (tokens[p]->type == TokenType::RBRACKET) {
                if (bracketDepth == 0) {
                    if (p + 1 < static_cast<long long>(tokens.size()) && tokens[p + 1]->type == TokenType::ASSIGN) {
                        isIndexAssign = true;
                    }
                    break;
                }
                bracketDepth--;
            }
        }
        if (isIndexAssign) {
            return parseIndexAssignmentStatement();
        }
    }
    if (current_token->type == TokenType::IDENTIFIER && next_token != nullptr
        && next_token->type == TokenType::ASSIGN) {
        return parseAssignmentStatement();
    }
    if (current_token->type == TokenType::IDENTIFIER && next_token != nullptr
        && isCompoundAssignToken(next_token->type)) {
        return parseCompoundAssignmentStatement();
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
        return parseWhileStatement();
    }
    if (current_token->type == TokenType::각각) {
        return parseForEachStatement();
    }
    if (current_token->type == TokenType::시도) {
        return parseTryCatchStatement();
    }
    if (current_token->type == TokenType::중단) {
        const long long startLine = current_token->line;
        skipToken(TokenType::중단);
        skipToken(TokenType::NEW_LINE);
        auto stmt = make_shared<BreakStatement>();
        stmt->line = startLine;
        return stmt;
    }
    if (current_token->type == TokenType::계속) {
        const long long startLine = current_token->line;
        skipToken(TokenType::계속);
        skipToken(TokenType::NEW_LINE);
        auto stmt = make_shared<ContinueStatement>();
        stmt->line = startLine;
        return stmt;
    }
    if (current_token->type == TokenType::함수 && next_token != nullptr
        && next_token->type == TokenType::IDENTIFIER) {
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

// 정수 x = 10 또는 정수? x = 없음
shared_ptr<InitializationStatement> Parser::parseInitializationStatement() {
    auto statement = make_shared<InitializationStatement>();
    statement->line = current_token ? current_token->line : 0;

    statement->type = current_token;
    setNextToken();

    // Optional 타입: 타입? 형태
    if (current_token != nullptr && current_token->type == TokenType::QUESTION) {
        statement->isOptional = true;
        skipToken(TokenType::QUESTION);
    }

    checkToken(TokenType::IDENTIFIER);
    statement->name = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);
    skipToken(TokenType::ASSIGN);
    statement->value = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}

shared_ptr<AssignmentStatement> Parser::parseAssignmentStatement() {
    auto statement = make_shared<AssignmentStatement>();
    statement->line = current_token ? current_token->line : 0;

    checkToken(TokenType::IDENTIFIER);
    statement->name = current_token->text;
    skipToken(TokenType::IDENTIFIER);

    skipToken(TokenType::ASSIGN);

    statement->value = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}

shared_ptr<IndexAssignmentStatement> Parser::parseIndexAssignmentStatement() {
    auto stmt = make_shared<IndexAssignmentStatement>();
    stmt->line = current_token ? current_token->line : 0;

    // Parse collection (identifier)
    auto ident = make_shared<IdentifierExpression>();
    ident->line = stmt->line;
    ident->name = current_token->text;
    ident->token = current_token;
    stmt->collection = ident;
    skipToken(TokenType::IDENTIFIER);

    // Parse [index]
    skipToken(TokenType::LBRACKET);
    stmt->index = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::RBRACKET);

    // Parse = value
    skipToken(TokenType::ASSIGN);
    stmt->value = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);

    return stmt;
}

shared_ptr<CompoundAssignmentStatement> Parser::parseCompoundAssignmentStatement() {
    auto statement = make_shared<CompoundAssignmentStatement>();
    statement->line = current_token ? current_token->line : 0;

    checkToken(TokenType::IDENTIFIER);
    statement->name = current_token->text;
    skipToken(TokenType::IDENTIFIER);

    statement->op = current_token;
    setNextToken();

    statement->value = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}

shared_ptr<ExpressionStatement> Parser::parseExpressionStatement() {
    auto expressionStatement       = make_shared<ExpressionStatement>();
    expressionStatement->line       = current_token ? current_token->line : 0;
    expressionStatement->expression = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return expressionStatement;
}

shared_ptr<ReturnStatement> Parser::parseReturnStatement() {
    const long long startLine = current_token ? current_token->line : 0;
    skipToken(TokenType::리턴);
    auto statement       = make_shared<ReturnStatement>();
    statement->line      = startLine;
    statement->expression = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}

shared_ptr<BlockStatement> Parser::parseBlockStatement() {
    auto statement = make_shared<BlockStatement>();
    statement->line = current_token ? current_token->line : 0;
    skipToken(TokenType::START_BLOCK);

    while (current_token != nullptr && current_token->type != TokenType::END_BLOCK) {
        auto stmt = parseStatement();
        if (stmt != nullptr) {
            statement->statements.push_back(stmt);
        }
    }
    skipToken(TokenType::END_BLOCK);

    return statement;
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
    auto statement = make_shared<IfStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::만약);
    statement->condition = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::라면);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->consequence = parseBlockStatement();
    return statement;
}

// 반복 조건 동안:
shared_ptr<WhileStatement> Parser::parseWhileStatement() {
    auto statement = make_shared<WhileStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::반복);
    statement->condition = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::동안);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseBlockStatement();

    return statement;
}

// 각각 정수 원소 배열 에서:
shared_ptr<ForEachStatement> Parser::parseForEachStatement() {
    auto statement = make_shared<ForEachStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::각각);

    // 타입 원소명
    statement->elementType = current_token;
    setNextToken();

    checkToken(TokenType::IDENTIFIER);
    statement->elementName = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);

    // 반복 대상 표현식
    statement->iterable = parseExpression(Precedence::LOWEST);
    setNextToken();

    skipToken(TokenType::에서);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseBlockStatement();

    return statement;
}

// 시도:
//     ...
// 실패 오류:
//     ...
shared_ptr<TryCatchStatement> Parser::parseTryCatchStatement() {
    auto statement = make_shared<TryCatchStatement>();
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

// 함수 이름(타입 파라미터, 타입 파라미터2) -> 리턴타입:
shared_ptr<FunctionStatement> Parser::parseFunctionStatement() {
    auto statement = make_shared<FunctionStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::함수);

    checkToken(TokenType::IDENTIFIER);
    statement->name = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);

    skipToken(TokenType::LPAREN);

    // 파라미터 파싱
    if (current_token->type != TokenType::RPAREN) {
        do {
            // 타입 키워드
            statement->parameterTypes.push_back(current_token);
            setNextToken();

            // Optional 파라미터: 타입? 형태
            bool paramOptional = false;
            if (current_token != nullptr && current_token->type == TokenType::QUESTION) {
                paramOptional = true;
                skipToken(TokenType::QUESTION);
            }
            statement->parameterOptionals.push_back(paramOptional);

            // 파라미터 이름
            checkToken(TokenType::IDENTIFIER);
            auto ident = make_shared<IdentifierExpression>();
            ident->line = current_token->line;
            ident->name = current_token->text;
            ident->token = current_token;
            statement->parameters.push_back(ident);
            skipToken(TokenType::IDENTIFIER);

            // 기본값 (선택): = 표현식
            if (current_token != nullptr && current_token->type == TokenType::ASSIGN) {
                skipToken(TokenType::ASSIGN);
                statement->defaultValues.push_back(parseExpression(Precedence::LOWEST));
                setNextToken();
            } else {
                statement->defaultValues.push_back(nullptr);
            }
        } while (current_token->type == TokenType::COMMA && (skipToken(TokenType::COMMA), true));
    }
    skipToken(TokenType::RPAREN);

    // 리턴 타입 (선택)
    if (current_token->type == TokenType::RIGHT_ARROW) {
        skipToken(TokenType::RIGHT_ARROW);
        statement->returnType = current_token;
        setNextToken();
        // Optional 리턴 타입: -> 타입?
        if (current_token != nullptr && current_token->type == TokenType::QUESTION) {
            statement->returnTypeOptional = true;
            skipToken(TokenType::QUESTION);
        }
    }

    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseBlockStatement();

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
    auto statement = make_shared<MatchStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::비교);
    statement->subject = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    skipToken(TokenType::START_BLOCK);

    while (current_token != nullptr && current_token->type != TokenType::END_BLOCK) {
        if (current_token->type == TokenType::경우) {
            skipToken(TokenType::경우);

            std::shared_ptr<Expression> caseValue;

            // 타입 패턴: 경우 정수:, 경우 실수:, 경우 문자:, 경우 논리:, 경우 배열:, 경우 사전:
            if (current_token != nullptr &&
                (current_token->type == TokenType::정수 ||
                 current_token->type == TokenType::실수 ||
                 current_token->type == TokenType::문자 ||
                 current_token->type == TokenType::논리 ||
                 current_token->type == TokenType::배열 ||
                 current_token->type == TokenType::사전) &&
                next_token != nullptr && next_token->type == TokenType::COLON) {
                auto typePattern = std::make_shared<TypePatternExpression>();
                typePattern->line = current_token->line;
                typePattern->typeToken = current_token;
                caseValue = typePattern;
                setNextToken(); // skip type keyword
            } else {
                caseValue = parseExpression(Precedence::LOWEST);
                setNextToken();

                // 범위 패턴: 경우 1~5:
                if (current_token != nullptr && current_token->type == TokenType::TILDE) {
                    setNextToken(); // skip ~
                    auto endExpr = parseExpression(Precedence::LOWEST);
                    auto rangePattern = std::make_shared<RangePatternExpression>();
                    rangePattern->line = caseValue ? caseValue->line : 0;
                    rangePattern->start = caseValue;
                    rangePattern->end = endExpr;
                    caseValue = rangePattern;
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

// 클래스 이름:
//     타입 필드명
//     생성(타입 파라미터):
//         자기.필드 = 값
//     함수 메서드(타입 파라미터) -> 리턴타입:
//         ...
shared_ptr<ClassStatement> Parser::parseClassStatement() {
    auto statement = make_shared<ClassStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::클래스);

    checkToken(TokenType::IDENTIFIER);
    statement->name = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);

    // 상속: 클래스 자식 < 부모:
    if (current_token != nullptr && current_token->type == TokenType::LESS_THAN) {
        skipToken(TokenType::LESS_THAN);
        checkToken(TokenType::IDENTIFIER);
        statement->parentName = current_token->text;
        skipToken(TokenType::IDENTIFIER);
    }

    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    skipToken(TokenType::START_BLOCK);

    while (current_token != nullptr && current_token->type != TokenType::END_BLOCK) {
        if (current_token->type == TokenType::NEW_LINE) {
            skipToken(TokenType::NEW_LINE);
            continue;
        }

        // 필드 선언: 타입 필드명
        if (isTypeKeyword(current_token->type) && next_token != nullptr
            && next_token->type == TokenType::IDENTIFIER
            && (next_next_token == nullptr || next_next_token->type == TokenType::NEW_LINE)) {
            statement->fieldTypes.push_back(current_token);
            setNextToken();
            statement->fieldNames.push_back(current_token->text);
            statement->fieldNameTokens.push_back(current_token);
            skipToken(TokenType::IDENTIFIER);
            skipToken(TokenType::NEW_LINE);
            continue;
        }

        // 생성자: 생성(타입 파라미터):
        if (current_token->type == TokenType::생성) {
            skipToken(TokenType::생성);
            skipToken(TokenType::LPAREN);
            if (current_token->type != TokenType::RPAREN) {
                do {
                    statement->constructorParamTypes.push_back(current_token);
                    setNextToken();
                    checkToken(TokenType::IDENTIFIER);
                    auto ident = make_shared<IdentifierExpression>();
                    ident->line = current_token->line;
                    ident->name = current_token->text;
                    ident->token = current_token;
                    statement->constructorParams.push_back(ident);
                    skipToken(TokenType::IDENTIFIER);
                } while (current_token->type == TokenType::COMMA && (skipToken(TokenType::COMMA), true));
            }
            skipToken(TokenType::RPAREN);
            skipToken(TokenType::COLON);
            skipToken(TokenType::NEW_LINE);
            statement->constructorBody = parseBlockStatement();
            continue;
        }

        // 메서드: 함수 이름(타입 파라미터) -> 리턴타입:
        if (current_token->type == TokenType::함수) {
            statement->methods.push_back(parseFunctionStatement());
            continue;
        }

        break;
    }

    skipToken(TokenType::END_BLOCK);
    return statement;
}

// 반복 정수 i = 0 부터 10 까지:
shared_ptr<ForRangeStatement> Parser::parseForRangeStatement() {
    auto statement = make_shared<ForRangeStatement>();
    statement->line = current_token->line;
    skipToken(TokenType::반복);

    statement->varType = current_token;
    setNextToken();

    checkToken(TokenType::IDENTIFIER);
    statement->varName = current_token->text;
    statement->nameToken = current_token;
    skipToken(TokenType::IDENTIFIER);

    skipToken(TokenType::ASSIGN);

    statement->startExpr = parseExpression(Precedence::LOWEST);
    setNextToken();

    skipToken(TokenType::부터);

    statement->endExpr = parseExpression(Precedence::LOWEST);
    setNextToken();

    skipToken(TokenType::까지);
    skipToken(TokenType::COLON);
    skipToken(TokenType::NEW_LINE);

    statement->body = parseBlockStatement();

    return statement;
}

// 가져오기 "파일명.hik"
shared_ptr<ImportStatement> Parser::parseImportStatement() {
    auto statement = make_shared<ImportStatement>();
    statement->line = current_token ? current_token->line : 0;
    skipToken(TokenType::가져오기);
    checkToken(TokenType::STRING);
    statement->filename = current_token->text;
    skipToken(TokenType::STRING);
    skipToken(TokenType::NEW_LINE);
    return statement;
}

shared_ptr<YieldStatement> Parser::parseYieldStatement() {
    const long long startLine = current_token ? current_token->line : 0;
    skipToken(TokenType::생산);
    auto statement = make_shared<YieldStatement>();
    statement->line = startLine;
    statement->expression = parseExpression(Precedence::LOWEST);
    setNextToken();
    skipToken(TokenType::NEW_LINE);
    return statement;
}
