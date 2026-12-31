#ifndef PARSER_H
#define PARSER_H

#include "syntax/ast/program.h"
#include "syntax/parse_error.h"
#include "syntax/particles.h"
#include "syntax/token.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

struct ParseDiagnostic {
    long long line = 0;
    long long column = 0;     // 0-based 코드포인트
    long long endColumn = 0;
    std::string message;
};

class Parser {
public:
    Parser() = default;
    explicit Parser(SourceReader readImport) : readImport_(std::move(readImport)) {}

    // 식 AST의 최대 깊이. 파서·컴파일러·평가기·소멸자가 AST 깊이만큼 재귀하므로 이보다 깊으면 파스 오류로 거절한다.
    static constexpr int kMaxExpressionDepth = 3000;

    std::shared_ptr<Program> Parsing(const std::vector<std::shared_ptr<Token>>& tokens);
    // 이름에서 조사를 떼어 낸 토큰. 나눈 토큰도 소스에서의 열을 지닌다.
    const std::vector<std::shared_ptr<Token>>& getTokens() const { return tokens; }
    const std::vector<std::string>& getErrors() const { return errors; }
    const std::vector<ParseDiagnostic>& getDiagnostics() const { return diagnostics; }

private:
    // parseExpression 재귀 진입 수 (괄호·단항 연산자 등). 한도를 넘으면 더 내려가기 전에 멈춘다.
    int expressionNesting_ = 0;
    // 방금 끝난 하위 parseExpression들이 만든 AST 깊이의 최댓값. 왼쪽 결합 체인처럼 루프로 깊어지는 식까지 센다.
    int nestedExpressionDepth_ = 0;

    // 식 문장을 읽는 중인지. 한 문장으로 쓴 '배열[0]++'만 받는다.
    bool readsStatement_ = false;

    // 지금 읽는 값에 괄호 없이 이은 조사 문장이 들었는지: 켜짐 그리고 명단에 3이 포함
    bool joinsSentence_ = false;

    // 문자열 보간 안의 식도 바깥에서 선언한 이름을 본다.
    std::shared_ptr<KnownNames> names_ = std::make_shared<KnownNames>();

    // REPL 앞 입력에서 확정한 변수와 함수의 반환 타입.
    std::map<std::string, std::pair<std::string, bool>> topicTypes_;

    // 바로 앞 비교의 주어. '체력이 5보다 크고 20보다 작다면'의 뒤쪽이 이어받는다.
    std::shared_ptr<Expression> comparedSubject_;
    // 앞 문장이 읽은 '명단에'와, 지금 문장이 이어받은 것: 명단에 이름이 있고 "철수"가 없다면
    std::shared_ptr<Expression> searchedCollection_;
    std::shared_ptr<Expression> sharedCollection_;

    SourceReader readImport_;

    bool readsCondition_ = false; // 만약과 반복 … 동안의 조건
    bool readsSentenceValue_ = false; // 조사와 조사 사이의 값. '이고'와 '이거나'에서 멈춘다.

    // 지금 읽는 문장이 놓인 자리
    int blockDepth_     = 0;
    int loopDepth_      = 0; // 지금 읽는 함수 본문 안에서만 센다
    bool inConstructor_ = false;
    // 문법 오류 뒤에는 남은 본문을 바깥 문장으로 읽으므로 자리를 알 수 없다.
    bool lostPlace_ = false;

    std::vector<ParseDiagnostic> diagnostics;
    std::vector<std::shared_ptr<Token>> tokens;

    std::shared_ptr<Program> program;
    std::shared_ptr<Token> current_token;
    std::shared_ptr<Token> next_token;
    std::shared_ptr<Token> next_next_token;
    long long current_read_position;

    void initialization();

    void setToken();

    void setNextToken();

    void skipToken(TokenType type);

    void checkToken(TokenType type);

    std::string hintFor(TokenType expected) const;

    static std::string intendedKeyword(const std::string& word);

    static bool isLayoutToken(TokenType type);

    static bool isTypeKeyword(TokenType type);

    std::shared_ptr<Statement> parseStatement();

    std::shared_ptr<Statement> parseInitializationStatement();
    std::shared_ptr<InitializationStatement> parseDeclaredName();
    bool startsDeclaration() const;
    void checkDeclaredName();
    void rejectBrokenDeclaration(const InitializationStatement& declaration) const;
    void rejectBrokenName(const Token& name, TokenType expected) const;
    void rejectUntypedRange() const;
    void rejectForeignInheritance(const std::string& child) const;
    void rejectUntypedElement(const Token& type) const;
    static void checkTypeName(const Token& word);
    void rejectLoneParameter(const Token& word) const;
    void rejectNothingAsReturnType() const;
    std::shared_ptr<UnpackStatement> parseUnpackedDeclarations(std::shared_ptr<InitializationStatement> first);
    std::shared_ptr<UnpackStatement> parseUnpackedAssignments(std::shared_ptr<Expression> first, long long line);
    std::shared_ptr<Expression> parseUnpackedValue(const std::vector<std::shared_ptr<UnpackedElement>>& elements);

    std::shared_ptr<Statement> parseExpressionStatement();
    std::shared_ptr<Statement> parseAssignment(const std::shared_ptr<Expression>& target, long long line);
    static void checkAssignable(const Expression& target, const Token& op);
    static std::shared_ptr<Statement> makeAssignment(const std::shared_ptr<Expression>& target,
        const std::shared_ptr<Token>& op, const std::shared_ptr<Expression>& value);
    static bool isPlace(const Expression& expression);
    static std::shared_ptr<Statement> increment(const std::shared_ptr<Expression>& expression);

    void parseParameters(std::vector<std::shared_ptr<Token>>& types,
        std::vector<std::shared_ptr<IdentifierExpression>>& names, std::vector<bool>& optionals,
        std::vector<std::shared_ptr<Expression>>& defaults, std::vector<std::string>* particles = nullptr);
    std::string parseParameterParticle(const std::vector<std::string>* earlier);
    bool skipOptionalMark();
    bool anotherItemFollows(TokenType closing);

    std::shared_ptr<ReturnStatement> parseReturnStatement();

    std::shared_ptr<BlockStatement> parseBlockStatement();
    std::shared_ptr<BlockStatement> parseLoopBody();
    std::shared_ptr<BlockStatement> parseFunctionBody(bool isConstructor = false);

    template <typename LeaveLoopStatement>
    std::shared_ptr<Statement> parseLeaveLoopStatement();

    std::shared_ptr<IfStatement> parseIfStatement();
    std::shared_ptr<IfStatement> parseIfHead();

    std::shared_ptr<WhileStatement> parseWhileStatement();

    std::shared_ptr<ForEachStatement> parseForEachStatement();

    std::shared_ptr<TryCatchStatement> parseTryCatchStatement();

    std::shared_ptr<FunctionStatement> parseFunctionStatement(bool isMethod = false);

    std::shared_ptr<ImportStatement> parseImportStatement();

    std::shared_ptr<MatchStatement> parseMatchStatement();

    std::shared_ptr<ClassStatement> parseClassStatement();

    std::shared_ptr<ForRangeStatement> parseForRangeStatement();

    std::shared_ptr<YieldStatement> parseYieldStatement();

    std::vector<std::string> errors;
    void skipToNextLine();
    void addError(const std::string& message, long long line, long long column, long long endColumn);
    bool cutsInterpolation(const ParseError& error) const;
    void rejectPlacement(const Token& at, const std::string& message);


    using PrefixParseFunction                                     = std::shared_ptr<Expression> (Parser::*) ();
    using InfixParseFunction                                      = std::shared_ptr<Expression> (Parser::*) (std::shared_ptr<Expression>);
    std::map<TokenType, PrefixParseFunction> prefixParseFunctions = {
        {TokenType::LPAREN, &Parser::parseGroupedExpression},
        {TokenType::MINUS, &Parser::parsePrefixExpression},
        {TokenType::BANG, &Parser::parsePrefixExpression},
        {TokenType::IDENTIFIER, &Parser::parseNameOrResult},
        {TokenType::자기, &Parser::parseSelfExpression},
        {TokenType::부모, &Parser::parseParentExpression},
        {TokenType::INTEGER, &Parser::parseIntegerLiteral},
        {TokenType::FLOAT, &Parser::parseFloatLiteral},
        {TokenType::TRUE, &Parser::parseBooleanLiteral},
        {TokenType::FALSE, &Parser::parseBooleanLiteral},
        {TokenType::STRING, &Parser::parseStringLiteral},
        {TokenType::LBRACKET, &Parser::parseArrayLiteral},
        {TokenType::LBRACE, &Parser::parseHashMapLiteral},
        {TokenType::없음, &Parser::parseNullLiteral},
        {TokenType::함수, &Parser::parseLambdaExpression},
        {TokenType::여부, &Parser::parseTruth},
    };
    std::map<TokenType, InfixParseFunction> infixParseFunctions = {
        {TokenType::PLUS, &Parser::parseInfixExpression},
        {TokenType::MINUS, &Parser::parseInfixExpression},
        {TokenType::ASTERISK, &Parser::parseInfixExpression},
        {TokenType::SLASH, &Parser::parseInfixExpression},
        {TokenType::PERCENT, &Parser::parseInfixExpression},
        {TokenType::EQUAL, &Parser::parseInfixExpression},
        {TokenType::NOT_EQUAL, &Parser::parseInfixExpression},
        {TokenType::LESS_THAN, &Parser::parseInfixExpression},
        {TokenType::GREATER_THAN, &Parser::parseInfixExpression},
        {TokenType::LESS_EQUAL, &Parser::parseInfixExpression},
        {TokenType::GREATER_EQUAL, &Parser::parseInfixExpression},
        {TokenType::LOGICAL_AND, &Parser::parseInfixExpression},
        {TokenType::LOGICAL_OR, &Parser::parseInfixExpression},
        {TokenType::BITWISE_AND, &Parser::parseInfixExpression},
        {TokenType::BITWISE_OR, &Parser::parseInfixExpression},
        {TokenType::POWER, &Parser::parseInfixExpression},
        {TokenType::LBRACKET, &Parser::parseIndexExpression},
        {TokenType::LPAREN, &Parser::parseCallInfixExpression},
        {TokenType::DOT, &Parser::parseMemberAccessExpression},
        {TokenType::의, &Parser::parsePossessive},
        {TokenType::INCREMENT, &Parser::parsePostfixExpression},
        {TokenType::DECREMENT, &Parser::parsePostfixExpression},
    };

    enum class Precedence {
        LOWEST,
        LOGICAL_OR, // ||
        LOGICAL_AND, // &&
        EQUALS, // ==
        LESS_GREATER, // <, >
        BITWISE_OR_P, // |
        BITWISE_AND_P, // &
        SUM, // +, -
        PRODUCT, // *, /, %
        POWER_P, // **
        PREFIX, // -X, !X
        POSTFIX, // X++, X--
        CALL, // function(x)
        INDEX, // array[index]
        MEMBER, // object.field
    };

    std::map<TokenType, Precedence> getPrecedence = {
        {TokenType::EQUAL, Precedence::EQUALS}, {TokenType::NOT_EQUAL, Precedence::EQUALS},
        {TokenType::LESS_THAN, Precedence::LESS_GREATER}, {TokenType::GREATER_THAN, Precedence::LESS_GREATER},
        {TokenType::LESS_EQUAL, Precedence::LESS_GREATER}, {TokenType::GREATER_EQUAL, Precedence::LESS_GREATER},
        {TokenType::PLUS, Precedence::SUM}, {TokenType::MINUS, Precedence::SUM},
        {TokenType::ASTERISK, Precedence::PRODUCT}, {TokenType::SLASH, Precedence::PRODUCT},
        {TokenType::PERCENT, Precedence::PRODUCT},
        {TokenType::POWER, Precedence::POWER_P},
        {TokenType::INCREMENT, Precedence::POSTFIX},
        {TokenType::DECREMENT, Precedence::POSTFIX},
        {TokenType::LPAREN, Precedence::CALL},
        {TokenType::LBRACKET, Precedence::INDEX},
        {TokenType::LOGICAL_AND, Precedence::LOGICAL_AND},
        {TokenType::LOGICAL_OR, Precedence::LOGICAL_OR},
        {TokenType::BITWISE_AND, Precedence::BITWISE_AND_P},
        {TokenType::BITWISE_OR, Precedence::BITWISE_OR_P},
        {TokenType::DOT, Precedence::MEMBER},
        {TokenType::의, Precedence::PREFIX}, // -3의 절대값은 (-3)의 절대값
    };

    std::shared_ptr<Expression> parseExpression(Precedence precedence);

    // 연산자로 이은 식. 조사로 부르는 문장(명단에 3을 추가)은 parseExpression이 이것을 이어서 만든다.
    std::shared_ptr<Expression> parseOperatorExpression(Precedence precedence);
    std::shared_ptr<Expression> parseFollowingOperators(std::shared_ptr<Expression> expression, Precedence precedence);

    struct ParticleArgument {
        std::shared_ptr<Token> particle;
        std::shared_ptr<Expression> value;
    };
    std::shared_ptr<Expression> parseSentence(std::shared_ptr<Expression> first);
    std::shared_ptr<Expression> parseSentenceValue();
    bool startsLogicalSentence() const;
    bool endsLogicalSentence(size_t position) const;
    void rejectParticleAfterJoinedSentence() const;
    std::shared_ptr<Expression> callWithParticles(
        const std::shared_ptr<IdentifierExpression>& function, const std::vector<ParticleArgument>& arguments) const;
    bool comparesInWords(const std::vector<ParticleArgument>& arguments, const Token& afterParticle) const;
    std::string methodAdvice(const std::string& name, const std::vector<ParticleArgument>& arguments) const;
    std::shared_ptr<Expression> parseCondition();
    std::shared_ptr<Expression> parseLogicalRight(Precedence precedence, bool linksClauses);
    std::shared_ptr<Expression> parseSharedEquality(const std::shared_ptr<Expression>& subject);
    std::shared_ptr<Expression> readComparisonWord(
        const std::shared_ptr<Expression>& subject, const std::shared_ptr<Expression>& value);
    std::shared_ptr<Expression> membership(const Token& word, const std::shared_ptr<Expression>& collection,
        const std::shared_ptr<Expression>& item);
    std::shared_ptr<Expression> negateCall(
        const std::shared_ptr<Expression>& function, const std::vector<ParticleArgument>& arguments);
    std::shared_ptr<Expression> finishComparison(const std::vector<ParticleArgument>& arguments,
        const std::shared_ptr<Expression>& value, size_t valueStart);
    void rejectSymbolInsideEquality(size_t valueStart) const;
    void adviseBound(const Token& word) const;
    void adviseEquality(const Token& word) const;
    bool startsComparison() const;
    bool isCallable(const std::string& name) const;
    static bool isLinkingWord(const Token& token);
    std::shared_ptr<Expression> parsePossessive(std::shared_ptr<Expression> owner);

    std::shared_ptr<Expression> parseInfixExpression(std::shared_ptr<Expression> left);

    std::shared_ptr<Expression> parseIndexExpression(std::shared_ptr<Expression> left);

    std::shared_ptr<Expression> parseCallInfixExpression(std::shared_ptr<Expression> left);

    std::shared_ptr<Expression> parseMemberAccessExpression(std::shared_ptr<Expression> left);


    std::shared_ptr<Expression> parsePrefixExpression();

    std::shared_ptr<Expression> parseGroupedExpression();

    std::shared_ptr<Expression> parseIdentifierExpression();
    std::shared_ptr<Expression> parseNameOrResult();
    std::shared_ptr<CallExpression> callWithoutArguments(const Token& word, VerbForm form) const;
    std::shared_ptr<CallExpression> parseVerbAlone();
    std::shared_ptr<Expression> parseInnerCondition();
    std::shared_ptr<Expression> parseTruth();
    std::shared_ptr<Expression> parsePick(std::shared_ptr<Expression> source);
    std::shared_ptr<Expression> callMethod(
        const Token& verb, const std::string& name, const std::vector<ParticleArgument>& arguments) const;
    void finishSentence(Statement& statement);

    std::shared_ptr<Expression> parseSelfExpression();

    std::shared_ptr<Expression> parseParentExpression();


    std::shared_ptr<Expression> parseIntegerLiteral();

    std::shared_ptr<Expression> parseFloatLiteral();

    std::shared_ptr<Expression> parseBooleanLiteral();

    std::shared_ptr<Expression> parseStringLiteral();
    std::shared_ptr<Expression> parseInterpolationExpression(
        const std::string& text, const Token& stringToken, int& innerDepth);

    std::shared_ptr<Expression> parseArrayLiteral();

    std::shared_ptr<Expression> parseHashMapLiteral();

    std::shared_ptr<Expression> parseNullLiteral();

    std::shared_ptr<Expression> parseLambdaExpression();

    std::shared_ptr<Expression> parsePostfixExpression(std::shared_ptr<Expression> left);

    bool isCompoundAssignToken(TokenType type);
};


#endif // PARSER_H
