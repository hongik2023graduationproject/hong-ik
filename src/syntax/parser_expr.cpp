#include "common/utf8.h"
#include "syntax/ast/literals.h"
#include "syntax/interpolation.h"
#include "syntax/lexer.h"
#include "syntax/parse_error.h"
#include "syntax/parser.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

using namespace std;

// ── 문자열 보간 ─────────────────────────────────────────────────────────────────────────────
// 문자열 리터럴 안의 {식}은 파스 시점에 식으로 파싱해 InterpolatedStringLiteral로 만든다 (런타임 재해석 없음).
// 그래서 보간 안의 오류도 파스 오류(줄 번호 포함)로 나고, 타입 검사기·컴파일러·평가기는 일반 식처럼 다룬다.
//
// 규칙 (토큰 텍스트는 렉서가 \n \t \\ \" 이스케이프를 이미 푼 상태):
//   {식}        임의의 식 — 식별자·인덱싱·멤버 접근·산술·호출·중첩 문자열 등.
//               식 안의 문자열은 바깥 따옴표와 겹치므로 \" 로 쓴다: "{학생[\"이름\"]}"
//               값 → 문자열 변환은 출력()과 같은 형식이다.
//   {{ 와 }}    중괄호 글자 하나씩 ({ , }). 렉서는 \{ \} 도 {{ }} 로 바꿔 주므로 둘 다 쓸 수 있다.
//               예: "{{\"이름\": 1}}" 또는 "\{\"이름\": 1\}" → {"이름": 1}
//               사전 리터럴로 시작하는 식은 {{ 와 겹치므로 한 칸 띄운다: "{ {\"k\": 1}[\"k\"] }"
//   하위 호환   짝이 맞는 '}'가 없는 '{', 짝 없는 '}' 하나, 빈 {} ({ } 포함)는 글자 그대로 둔다
//               ("{" + 값 + "}" 처럼 나눠 쓰던 코드가 계속 동작).
//   짝이 맞는 '}'는 중괄호 깊이와 식 안의 "…" 문자열을 고려해 찾는다 ("{f({\"a\": 1})}" 가능).
namespace {
    bool isBlankText(const string& s) {
        return s.find_first_not_of(" \t\r\n") == string::npos;
    }

    // ParseError 메시지 앞의 "[줄 N] " 접두사를 뗀다 (감싸는 메시지가 줄 번호를 다시 붙이므로).
    string stripLinePrefix(const string& message) {
        if (message.rfind("[줄 ", 0) == 0) {
            auto close = message.find("] ");
            if (close != string::npos) {
                return message.substr(close + 2);
            }
        }
        return message;
    }
} // namespace

namespace {
    // 범위 안에서만 깃발을 바꾼다
    struct FlagScope {
        bool& flag;
        bool outer;
        FlagScope(bool& flag, bool value) : flag(flag), outer(std::exchange(flag, value)) {}
        ~FlagScope() {
            flag = outer;
        }
    };
} // namespace

shared_ptr<Expression> Parser::parseExpression(Precedence precedence) {
    if (precedence != Precedence::LOWEST) {
        auto expression      = parseOperatorExpression(precedence);
        const bool isLogical = precedence == Precedence::LOGICAL_AND || precedence == Precedence::LOGICAL_OR;
        if (!isLogical || !(startsLogicalSentence() || startsComparison())) {
            return expression;
        }
        joinsSentence_ = true;
        return parseFollowingOperators(parseSentence(std::move(expression)), precedence);
    }
    const FlagScope newExpression{readsSentenceValue_, false};
    if (expressionNesting_ == 0) {
        nestedExpressionDepth_ = 0; // 깊이는 문장마다 새로 센다
    }
    auto expression = parseSentenceValue();
    if (next_token == nullptr || next_token->type != TokenType::조사) {
        return expression;
    }
    const bool outerJoins = joinsSentence_;
    expression            = parseFollowingOperators(parseSentence(std::move(expression)), precedence);
    joinsSentence_        = outerJoins;
    rejectParticleAfterJoinedSentence();
    return expression;
}

// 조사나 식의 끝이 뒤에 오는 값
shared_ptr<Expression> Parser::parseSentenceValue() {
    const bool outerJoins = std::exchange(joinsSentence_, false);
    auto value            = parseOperatorExpression(Precedence::LOWEST);
    if (std::exchange(joinsSentence_, outerJoins)) {
        rejectParticleAfterJoinedSentence();
    }
    return value;
}

// 명단에 3이 포함 그리고 이름을 출력
void Parser::rejectParticleAfterJoinedSentence() const {
    if (next_token != nullptr && next_token->type == TokenType::조사) {
        throw ParseError("[줄 " + to_string(next_token->line)
                             + "] '그리고'나 '또는'으로 이은 문장 뒤에는 조사를 붙일 수 없습니다. 안쪽 문장은 괄호로 "
                               "묶습니다. (예: (명단에 \"영희\"가 포함 그리고 켜짐)을 출력)",
            next_token->line, next_token->column, next_token->endColumn);
    }
}

// 논리 연산자 뒤의 값이 새 문장의 시작인지: 켜짐 그리고 명단에 "영희"가 포함
// 첫 조사가 함수의 첫 자리일 때만 그렇다. '목록에 켜짐 그리고 밝음이 포함'은 전부터 이은 값 하나를 넘긴다.
bool Parser::startsLogicalSentence() const {
    if (next_token == nullptr || next_token->type != TokenType::조사) {
        return false;
    }
    int depth = 0;
    for (auto i = static_cast<size_t>(current_read_position) + 1; i + 1 < tokens.size(); i++) {
        const auto type = tokens[i]->type;
        if (type == TokenType::LPAREN || type == TokenType::LBRACKET || type == TokenType::LBRACE) {
            depth++;
        } else if (type == TokenType::RPAREN || type == TokenType::RBRACKET || type == TokenType::RBRACE) {
            depth--;
        }
        const bool endsExpression = type == TokenType::COMMA || type == TokenType::COLON || type == TokenType::NEW_LINE;
        if (depth < 0 || (depth == 0 && endsExpression)) {
            return false;
        }
        if (depth == 0 && type == TokenType::조사 && endsLogicalSentence(i + 1)) {
            return particles::canonical(next_token->text) == names_->functions.at(tokens[i + 1]->text).front();
        }
    }
    return false;
}

// 논리를 돌려주는 함수의 이름으로 문장이 끝나는지. 뒤에는 논리 연산자만 더 올 수 있다.
bool Parser::endsLogicalSentence(size_t position) const {
    if (tokens[position]->type != TokenType::IDENTIFIER || !names_->logicalSentences.contains(tokens[position]->text)) {
        return false;
    }
    const auto after = position + 1 < tokens.size() ? tokens[position + 1]->type : TokenType::END_OF_FILE;
    return after == TokenType::LOGICAL_AND || after == TokenType::LOGICAL_OR
        || (after != TokenType::조사 && !getPrecedence.contains(after));
}

shared_ptr<Expression> Parser::parseOperatorExpression(Precedence precedence) {
    if (!prefixParseFunctions.contains(current_token->type)) {
        throw UnknownPrefixParseFunctionException(*current_token);
    }

    if (++expressionNesting_ > kMaxExpressionDepth) {
        --expressionNesting_;
        throw ExpressionTooDeepException(*current_token, kMaxExpressionDepth);
    }
    struct NestingGuard {
        int& nesting;
        ~NestingGuard() {
            --nesting;
        }
    } nestingGuard{expressionNesting_};

    // 식의 AST 깊이 = max(왼쪽, 오른쪽 하위 식) + 1. 하위 parseExpression이 nestedExpressionDepth_에 남긴 값으로
    // 계산한다.
    const int outerNestedDepth = nestedExpressionDepth_;
    nestedExpressionDepth_     = 0;

    PrefixParseFunction prefixParseFunction = prefixParseFunctions[current_token->type];
    shared_ptr<Expression> expression       = (this->*prefixParseFunction)();
    nestedExpressionDepth_++;
    expression             = parseFollowingOperators(std::move(expression), precedence);
    nestedExpressionDepth_ = std::max(outerNestedDepth, nestedExpressionDepth_);
    return expression;
}

// expression 뒤에 이어지는 연산자를 읽는다. nestedExpressionDepth_는 expression의 깊이에서 시작해 이은 식의 깊이가
// 된다.
shared_ptr<Expression> Parser::parseFollowingOperators(shared_ptr<Expression> expression, Precedence precedence) {
    // 괄호 안은 새 식이다. == 오른쪽의 < 등은 우선순위 때문에 별도 호출에서 읽는다.
    bool compared = precedence == Precedence::EQUALS;
    int depth     = nestedExpressionDepth_;
    while (next_token != nullptr) {
        auto precIt         = getPrecedence.find(next_token->type);
        Precedence nextPrec = (precIt != getPrecedence.end()) ? precIt->second : Precedence::LOWEST;
        if (precedence >= nextPrec || (readsSentenceValue_ && isLinkingWord(*next_token))) {
            break;
        }
        if (nextPrec == Precedence::EQUALS || nextPrec == Precedence::LESS_GREATER) {
            if (compared) {
                throw ParseError("[줄 " + to_string(next_token->line)
                                     + "] 비교를 연달아 쓸 수 없습니다. '1 < 값 그리고 값 < 3'처럼 잇거나 "
                                       "'(값 == 1) == 참'처럼 괄호로 묶습니다.",
                    next_token->line, next_token->column, next_token->endColumn);
            }
            compared = true;
        } else if (nextPrec == Precedence::LOGICAL_AND || nextPrec == Precedence::LOGICAL_OR) {
            compared = false;
        }
        if (!infixParseFunctions.contains(next_token->type)) {
            throw UnknownInfixParseFunctionException(*next_token);
        }
        InfixParseFunction infixParseFunction = infixParseFunctions[next_token->type];
        setNextToken();
        nestedExpressionDepth_ = 0;
        expression             = (this->*infixParseFunction)(expression);
        depth                  = std::max(depth, nestedExpressionDepth_) + 1;
        if (depth > kMaxExpressionDepth) {
            throw ExpressionTooDeepException(*current_token, kMaxExpressionDepth);
        }
    }

    if (depth > kMaxExpressionDepth) {
        throw ExpressionTooDeepException(*current_token, kMaxExpressionDepth);
    }
    nestedExpressionDepth_ = depth;
    return expression;
}

namespace {
    ParseError particleError(const Token& at, const string& message) {
        return ParseError("[줄 " + to_string(at.line) + "] " + message, at.line, at.column, at.endColumn);
    }

    bool isResultCandidate(const shared_ptr<Token>& token, bool inCondition) {
        return token && token->type == TokenType::IDENTIFIER
            && (token->text == "결과" || (inCondition && token->text == "결과가"));
    }

    void checkResultBoundary(const Token& token) {
        if (token.text == "결과가") {
            throw particleError(token, "호출 결과를 비교할 때는 안쪽 호출을 괄호로 묶고 '가'를 밖에 씁니다. "
                                       "(예: (점수를 합산한 결과)가 100 이상이라면)");
        }
    }
    // 선언된 이름을 우선하며, 활용형은 호출 위치에서만 원래 함수로 해석한다.
    bool resolveVerb(IdentifierExpression& function, const KnownNames& names, VerbForm kind) {
        const auto& form = function.name;
        if (names.declared.contains(form) || names.functions.contains(form)) {
            return false;
        }
        const auto& index = names.originals[static_cast<size_t>(kind)];
        const auto found = index.find(form);
        if (found == index.end()) {
            return false;
        }
        const bool both = kind != VerbForm::Modifier
            && names.originals[0].contains(form) && names.originals[1].contains(form);
        if (both || found->second.empty()) {
            throw particleError(*function.token,
                "'" + form + "'의 원래 이름이 모호합니다. 함수 기본형에 괄호를 붙여 호출하세요.");
        }
        function.name = found->second;
        return true;
    }
} // namespace

// 인자 없는 함수를 활용해 부른 호출: 인사한다, 인사한 뒤, 정한 결과. 아니면 nullptr
shared_ptr<CallExpression> Parser::callWithoutArguments(const Token& word, VerbForm form) const {
    auto function   = make_shared<IdentifierExpression>();
    function->line  = word.line;
    function->name  = word.text;
    function->token = make_shared<Token>(word);
    const auto original = names_->originals[static_cast<size_t>(form)].find(word.text);
    const auto taken    = original == names_->originals[static_cast<size_t>(form)].end()
                            ? names_->functions.end() : names_->functions.find(original->second);
    if (taken == names_->functions.end() || !taken->second.empty() || !resolveVerb(*function, *names_, form)) {
        return nullptr;
    }
    auto call      = make_shared<CallExpression>();
    call->line     = word.line;
    call->function = std::move(function);
    return call;
}

// current_token이 인자 없는 함수를 활용한 문장 전체면 그 호출. 아니면 nullptr
shared_ptr<CallExpression> Parser::parseVerbAlone() {
    if (current_token->type != TokenType::IDENTIFIER || next_token == nullptr) {
        return nullptr;
    }
    const bool after = next_token->type == TokenType::IDENTIFIER && next_token->text == "뒤"
                    && next_next_token != nullptr && next_next_token->type == TokenType::NEW_LINE;
    if (!after && next_token->type != TokenType::NEW_LINE) {
        return nullptr;
    }
    using Ending = CallExpression::Ending;
    for (const auto& [form, ending] : {pair{VerbForm::Modifier, Ending::Link}, {VerbForm::Link, Ending::Link},
             {VerbForm::Final, Ending::Final}}) {
        if (after != (form == VerbForm::Modifier)) {
            continue;
        }
        if (auto call = callWithoutArguments(*current_token, form)) {
            call->ending = ending;
            if (after) {
                setNextToken();
            }
            return call;
        }
    }
    return nullptr;
}

// 만약 나이가 18보다 크다면, 만약 x가 7이라면: 조건을 한국어 문장으로 적었다. 이/가 뒤에는 함수 이름만 올 수 있다.
bool Parser::comparesInWords(const vector<ParticleArgument>& arguments, const Token& afterParticle) const {
    return readsCondition_ && arguments.size() == 1 && !isCallable(afterParticle.text)
        && particles::canonical(arguments[0].particle->text) == "이";
}

// 값과 조사를 늘어놓고 함수 이름으로 끝내는 호출: 명단에 "영희"를 추가. next_token은 첫 조사
shared_ptr<Expression> Parser::parseSentence(shared_ptr<Expression> first) {
    vector<ParticleArgument> arguments;
    auto value          = std::move(first);
    auto afterParticle  = current_token;
    const auto advisory = [&](const Token& at, const string& message) {
        return particleError(at, comparesInWords(arguments, *afterParticle)
                                     ? "값을 견줄 때는 ==, >=, < 같은 기호를 씁니다. (예: 만약 나이 >= 18 라면:) "
                                       "문장으로는 체력이 5 이상이라면, 체력이 5보다 크다면, 체력이 10이라면처럼 적습니다."
                                     : message);
    };
    while (next_token != nullptr && next_token->type == TokenType::조사) {
        const auto particle = particles::canonical(next_token->text);
        if (auto negation = negateCall(value, arguments)) {
            return negation;
        }
        for (const auto& argument : arguments) {
            if (particles::canonical(argument.particle->text) == particle) {
                throw advisory(*next_token, "조사 '" + particles::describe(particle)
                                                + "'이 두 번 나왔습니다. 안쪽 문장은 괄호로 묶습니다. "
                                                  "(예: (명단을 정렬)을 출력)");
            }
        }
        setNextToken();
        if (next_token && next_token->type == TokenType::고르기) {
            value = parsePick(std::move(value));
            if (!next_token || next_token->type != TokenType::조사) {
                if (!arguments.empty()) {
                    const auto& pending = *arguments.front().particle;
                    throw particleError(pending, "조사 '" + pending.text
                        + "'로 시작한 호출을 끝내지 않았습니다. 고른 결과를 괄호로 묶고 바깥 함수를 적습니다.");
                }
                return value;
            }
            afterParticle = current_token;
            continue;
        }
        arguments.push_back({current_token, std::move(value)});
        setNextToken();
        afterParticle         = current_token;
        const auto valueStart = static_cast<size_t>(current_read_position);
        if (endsLogicalSentence(valueStart)) {
            value = parseIdentifierExpression();
        } else {
            const FlagScope sentenceValue{readsSentenceValue_, true};
            value = parseSentenceValue();
        }
        if (readsCondition_ && (particle == "이" || particle == "에")) {
            if (auto comparison = finishComparison(arguments, value, valueStart)) {
                if (++nestedExpressionDepth_ > kMaxExpressionDepth) {
                    throw ExpressionTooDeepException(*current_token, kMaxExpressionDepth);
                }
                return comparison;
            }
        }
        if (isResultCandidate(next_token, readsCondition_)) {
            auto inner = dynamic_pointer_cast<IdentifierExpression>(value);
            if (inner && resolveVerb(*inner, *names_, VerbForm::Modifier)) {
                checkResultBoundary(*next_token);
                if (++nestedExpressionDepth_ > kMaxExpressionDepth) {
                    throw ExpressionTooDeepException(*current_token, kMaxExpressionDepth);
                }
                value = callWithParticles(inner, arguments);
                arguments.clear();
                setNextToken(); // 결과 뒤의 조사는 바깥 호출에 속한다.
                value = parseFollowingOperators(std::move(value), Precedence::LOWEST);
                if (!next_token || next_token->type != TokenType::조사) {
                    return value;
                }
            }
        }
    }

    if (dynamic_cast<CallExpression*>(value.get()) || dynamic_cast<MethodCallExpression*>(value.get())) {
        throw particleError(*current_token, "조사로 부르는 함수에는 괄호를 붙이지 않습니다. (예: 이름을 출력)");
    }
    auto function = dynamic_pointer_cast<IdentifierExpression>(value);
    if (!function) {
        throw advisory(*current_token,
            "조사로 부르는 문장은 함수 이름으로 끝납니다. 결과로 계산하려면 문장을 괄호로 묶습니다. "
            "(예: (점수를 반올림) + 1)");
    }
    adviseEquality(*current_token);
    if (comparesInWords(arguments, *afterParticle)) {
        throw advisory(*current_token, "");
    }
    if (++nestedExpressionDepth_ > kMaxExpressionDepth) {
        throw ExpressionTooDeepException(*current_token, kMaxExpressionDepth);
    }
    auto ending = CallExpression::Ending::None;
    if (readsStatement_ && expressionNesting_ == 0) {
        if (next_token && next_token->type == TokenType::IDENTIFIER && next_token->text == "뒤"
            && next_next_token && next_next_token->type == TokenType::NEW_LINE
            && resolveVerb(*function, *names_, VerbForm::Modifier)) {
            setNextToken();
            ending = CallExpression::Ending::Link;
        } else if (next_token && next_token->type == TokenType::NEW_LINE) {
            if (resolveVerb(*function, *names_, VerbForm::Link)) {
                ending = CallExpression::Ending::Link;
            } else if (resolveVerb(*function, *names_, VerbForm::Final) || function->name.ends_with("한다")) {
                ending = CallExpression::Ending::Final;
            }
        }
    }
    auto call = callWithParticles(function, arguments);
    if (auto* method = dynamic_cast<MethodCallExpression*>(call.get())) {
        method->ending = ending;
    } else {
        static_cast<CallExpression&>(*call).ending = ending;
    }
    return call;
}

namespace {
    // 오류 문장의 예에 그대로 보일 만큼 짧은 식. 아니면 빈 문자열
    string shortText(const Expression& expression) {
        if (auto* name = dynamic_cast<const IdentifierExpression*>(&expression)) {
            return name->name;
        }
        if (auto* member = dynamic_cast<const MemberAccessExpression*>(&expression)) {
            const string object = shortText(*member->object);
            return object.empty() ? "" : object + "." + member->member;
        }
        if (auto* number = dynamic_cast<const IntegerLiteral*>(&expression)) {
            return number->token->text;
        }
        if (auto* number = dynamic_cast<const FloatLiteral*>(&expression)) {
            return number->token->text;
        }
        if (auto* text = dynamic_cast<const StringLiteral*>(&expression)) {
            return text->value.find_first_of("\"\\\n") == string::npos ? "\"" + text->value + "\"" : "";
        }
        return "";
    }

    bool namesValue(const Expression& expression) {
        return !shortText(expression).empty()
            && (dynamic_cast<const IdentifierExpression*>(&expression)
                || dynamic_cast<const MemberAccessExpression*>(&expression));
    }
} // namespace

// 저금에 3을 입금한다, 저금을 비운다. 받는 객체를 정할 수 없으면 nullptr
shared_ptr<Expression> Parser::callMethod(
    const Token& verb, const string& name, const vector<ParticleArgument>& arguments) const {
    const bool takesArguments = names_->methods.at(name);
    if (names_->functionVariables.contains(name) || arguments.size() != (takesArguments ? 2 : 1)) {
        return nullptr;
    }
    const auto takes = [&](const ParticleArgument& argument, const string& particle) {
        return particles::canonical(argument.particle->text) == particle;
    };
    auto receiver = arguments.end();
    for (const char* particle : {"이", "에게", "에", "에서"}) {
        if (receiver == arguments.end()) {
            receiver = ranges::find_if(arguments, [&](const auto& argument) { return takes(argument, particle); });
        }
    }
    if (!takesArguments && takes(arguments[0], "을")) {
        receiver = arguments.begin();
    }
    if (receiver == arguments.end()) {
        return nullptr;
    }
    auto call    = make_shared<MethodCallExpression>();
    call->line   = verb.line;
    call->object = receiver->value;
    call->method = name;
    call->verb   = make_shared<Token>(verb);
    for (auto argument = arguments.begin(); argument != arguments.end(); ++argument) {
        if (argument != receiver) {
            call->arguments.push_back(argument->value);
        }
    }
    return call;
}

// 메서드를 조사로 부른 문장에 보여 줄 말: 통장에 500을 입금 → 통장.입금(500)
string Parser::methodAdvice(const string& name, const vector<ParticleArgument>& arguments) const {
    const auto owner = [&] {
        for (const char* particle : {"에", "에게", "에서", "이", "을", "와", "로"}) {
            for (const auto& argument : arguments) {
                if (particles::canonical(argument.particle->text) == particle && namesValue(*argument.value)) {
                    return argument.value;
                }
            }
        }
        return shared_ptr<Expression>{};
    }();
    string passed;
    for (const auto& argument : arguments) {
        if (argument.value != owner) {
            const string text = shortText(*argument.value);
            passed += (passed.empty() ? "" : ", ") + (text.empty() ? "…" : text);
        }
    }
    if (passed.empty() && names_->methods.at(name)) {
        passed = "…";
    }
    return withJosa("'" + name + "'", "은", "는") + " 메서드라서 점과 괄호로 부릅니다. (예: "
         + (owner ? shortText(*owner) : "객체") + "." + name + "(" + passed + "))";
}

// 조사를 보고 인자를 매개변수 순서로 놓는다
shared_ptr<Expression> Parser::callWithParticles(
    const shared_ptr<IdentifierExpression>& function, const vector<ParticleArgument>& arguments) const {
    auto call           = make_shared<CallExpression>();
    call->function      = function;
    call->line          = function->line;
    call->withParticles = true;

    const string& name = function->name;
    const auto found   = names_->functions.find(name);
    const auto taken   = found == names_->functions.end() ? vector<string>{} : found->second;
    const auto refuse  = [&](const Token& particle, const string& accepted) {
        return particleError(particle, withJosa("'" + name + "'", "은", "는") + " '" + particle.text
                                           + "'를 받지 않습니다. 받는 조사: " + accepted);
    };
    const bool namesMethod =
        found == names_->functions.end() && names_->methods.contains(name) && !particles::exampleCalls().contains(name);
    if (namesMethod) {
        if (auto method = callMethod(*function->token, name, arguments)) {
            return method;
        }
        const bool mayBeFunction = arguments.size() == 1 && particles::canonical(arguments[0].particle->text) == "을";
        if (!mayBeFunction) {
            throw particleError(*function->token, methodAdvice(name, arguments));
        }
        if (namesValue(*arguments[0].value)) {
            call->methodAdvice = methodAdvice(name, arguments);
        }
    }
    if (ranges::all_of(taken, &string::empty)) {
        if (arguments.size() != 1) {
            const bool declared = found != names_->functions.end();
            if (!declared && !names_->unreadImports.empty()) {
                throw particleError(*function->token,
                    withJosa("'" + name + "'", "이", "가")
                        + " 받는 조사를 알 수 없습니다. 파일을 열 수 없습니다: " + names_->unreadImports.front());
            }
            const string subject = withJosa("'" + name + "'", "은", "는");
            const auto& examples = particles::exampleCalls();
            if (const auto example = examples.find(name); !declared && example != examples.end()) {
                throw particleError(*function->token,
                    subject + " 값 " + to_string(arguments.size())
                        + "개를 조사로 받지 않습니다. 괄호로 부릅니다. (예: " + example->second + ")");
            }
            throw particleError(
                *function->token, subject
                                      + " 조사를 정하지 않은 함수입니다. 괄호로 부르거나, 선언에 조사를 적습니다. "
                                        "(예: 함수 보내기(문자 내용 을, 문자 사람 에게):)");
        }
        if (particles::canonical(arguments[0].particle->text) != "을") {
            throw refuse(*arguments[0].particle, particles::describe("을"));
        }
        call->arguments.push_back(arguments[0].value);
        return call;
    }

    call->arguments.resize(taken.size());
    size_t used = 0;
    for (const auto& [particle, value] : arguments) {
        const auto place = ranges::find(taken, particles::canonical(particle->text));
        if (place == taken.end()) {
            string accepted;
            for (const string& each : taken) {
                if (!each.empty()) {
                    accepted += (accepted.empty() ? "" : ", ") + particles::describe(each);
                }
            }
            throw refuse(*particle, accepted);
        }
        const auto index       = static_cast<size_t>(place - taken.begin());
        call->arguments[index] = value;
        used                   = max(used, index + 1);
    }
    for (size_t i = 0; i < used; i++) {
        if (!call->arguments[i]) {
            throw particleError(*function->token,
                "'" + name + "'에 "
                    + (taken[i].empty() ? to_string(i + 1) + "번째로" : "'" + particles::describe(taken[i]) + "'로")
                    + " 넘길 값이 없습니다.");
        }
    }
    call->arguments.resize(used);
    return call;
}

// 명단의 길이, 철수의 잔액
shared_ptr<Expression> Parser::parsePossessive(shared_ptr<Expression> owner) {
    skipToken(TokenType::의);
    if (current_token->type != TokenType::IDENTIFIER
        || (next_token != nullptr && next_token->type == TokenType::LPAREN)) {
        throw particleError(*current_token, "'의' 뒤에는 괄호 없이 필드나 함수 이름만 적습니다. (예: 명단의 길이)");
    }
    // 부모의 메서드는 자기 클래스가 아니라 부모 클래스에서 찾아야 해서 '.'로만 부른다.
    if (auto* parent = dynamic_cast<IdentifierExpression*>(owner.get()); parent && parent->name == "부모") {
        throw particleError(*current_token, "'부모' 뒤에는 '의' 대신 점을 씁니다. (예: 부모.소개())");
    }
    auto possessive   = make_shared<PossessiveExpression>();
    possessive->line  = current_token->line;
    possessive->owner = std::move(owner);
    possessive->name  = dynamic_pointer_cast<IdentifierExpression>(parseIdentifierExpression());
    return possessive;
}

shared_ptr<Expression> Parser::parseInfixExpression(shared_ptr<Expression> left) {
    auto infixExpression   = make_shared<InfixExpression>();
    infixExpression->line  = current_token->line;
    infixExpression->token = current_token;
    infixExpression->left  = std::move(left);

    Precedence precedence = getPrecedence[current_token->type];
    // ** (거듭제곱)은 우결합성: 2 ** 3 ** 2 → 2 ** (3 ** 2)
    if (current_token->type == TokenType::POWER) {
        precedence = static_cast<Precedence>(static_cast<int>(precedence) - 1);
    }
    const bool linksClauses = isLinkingWord(*current_token);
    if (linksClauses) {
        const bool both        = current_token->type == TokenType::LOGICAL_AND;
        infixExpression->token = make_shared<Token>(*current_token);
        infixExpression->token->text = both ? "그리고" : "또는";
    }
    setNextToken();

    const bool isLogical   = precedence == Precedence::LOGICAL_AND || precedence == Precedence::LOGICAL_OR;
    infixExpression->right = isLogical && readsCondition_ && !readsSentenceValue_
                               ? parseLogicalRight(precedence, linksClauses)
                               : parseExpression(precedence);

    return infixExpression;
}

shared_ptr<Expression> Parser::parsePrefixExpression() {
    auto prefixExpression   = make_shared<PrefixExpression>();
    prefixExpression->line  = current_token->line;
    prefixExpression->token = current_token;
    setNextToken();

    const bool signedNumber = prefixExpression->token->type == TokenType::MINUS
                           && (current_token->type == TokenType::INTEGER || current_token->type == TokenType::FLOAT);
    // -명단의 길이 는 -(명단의 길이), -3의 절대값 은 (-3)의 절대값
    prefixExpression->right = parseExpression(signedNumber ? Precedence::PREFIX : Precedence::POWER_P);
    return prefixExpression;
}

shared_ptr<Expression> Parser::parseGroupedExpression() {
    skipToken(TokenType::LPAREN);
    auto expression = parseExpression(Precedence::LOWEST);

    // 튜플 체크: (a, b, c)
    if (next_token != nullptr && next_token->type == TokenType::COMMA) {
        auto tuple  = make_shared<TupleLiteral>();
        tuple->line = expression ? expression->line : 0;
        tuple->elements.push_back(expression);
        setNextToken(); // expression 뒤로
        while (current_token->type == TokenType::COMMA && anotherItemFollows(TokenType::RPAREN)) {
            tuple->elements.push_back(parseExpression(Precedence::LOWEST));
            setNextToken();
        }
        checkToken(TokenType::RPAREN);
        return tuple;
    }

    setNextToken();
    checkToken(TokenType::RPAREN);
    return expression;
}

shared_ptr<Expression> Parser::parseIdentifierExpression() {
    checkToken(TokenType::IDENTIFIER);

    auto identifier_expression   = make_shared<IdentifierExpression>();
    identifier_expression->line  = current_token->line;
    identifier_expression->name  = current_token->text;
    identifier_expression->token = current_token;
    return identifier_expression;
}

// 이름, 또는 인자 없는 함수를 부른 '정한 결과'
shared_ptr<Expression> Parser::parseNameOrResult() {
    if (isResultCandidate(next_token, readsCondition_)) {
        if (auto call = callWithoutArguments(*current_token, VerbForm::Modifier)) {
            checkResultBoundary(*next_token);
            setNextToken();
            return call;
        }
    }
    return parseIdentifierExpression();
}

shared_ptr<Expression> Parser::parseSelfExpression() {
    auto identifier_expression   = make_shared<IdentifierExpression>();
    identifier_expression->line  = current_token ? current_token->line : 0;
    identifier_expression->name  = "자기";
    identifier_expression->token = current_token;
    return identifier_expression;
}

shared_ptr<Expression> Parser::parseParentExpression() {
    auto identifier_expression   = make_shared<IdentifierExpression>();
    identifier_expression->line  = current_token ? current_token->line : 0;
    identifier_expression->name  = "부모";
    identifier_expression->token = current_token;
    return identifier_expression;
}

// object.member 또는 object.method(args)
shared_ptr<Expression> Parser::parseMemberAccessExpression(shared_ptr<Expression> left) {
    skipToken(TokenType::DOT);

    auto* target = dynamic_cast<IdentifierExpression*>(left.get());
    const bool parentConstructor =
        target && target->name == "부모" && current_token != nullptr && current_token->type == TokenType::생성;
    if (!parentConstructor) {
        checkToken(TokenType::IDENTIFIER);
    }
    string memberName = current_token->text;

    // 메서드 호출 체크: object.method(args)
    if (next_token != nullptr && next_token->type == TokenType::LPAREN) {
        auto methodCall    = make_shared<MethodCallExpression>();
        methodCall->line   = current_token->line;
        methodCall->object = std::move(left);
        methodCall->method = memberName;
        setNextToken();
        skipToken(TokenType::LPAREN);
        if (current_token != nullptr && current_token->type != TokenType::RPAREN) {
            do {
                methodCall->arguments.push_back(parseExpression(Precedence::LOWEST));
                setNextToken();
            } while (current_token->type == TokenType::COMMA && anotherItemFollows(TokenType::RPAREN));
        }
        checkToken(TokenType::RPAREN);
        return methodCall;
    }

    auto memberAccess    = make_shared<MemberAccessExpression>();
    memberAccess->line   = current_token->line;
    memberAccess->object = std::move(left);
    memberAccess->member = memberName;
    return memberAccess;
}

// 함수명(인자1, 인자2) - LPAREN이 infix로 동작
shared_ptr<Expression> Parser::parseCallInfixExpression(shared_ptr<Expression> left) {
    auto call_expression      = make_shared<CallExpression>();
    call_expression->function = std::move(left);
    call_expression->line =
        call_expression->function ? call_expression->function->line : (current_token ? current_token->line : 0);

    skipToken(TokenType::LPAREN);
    if (current_token != nullptr && current_token->type != TokenType::RPAREN) {
        do {
            call_expression->arguments.push_back(parseExpression(Precedence::LOWEST));
            setNextToken();
        } while (current_token->type == TokenType::COMMA && anotherItemFollows(TokenType::RPAREN));
    }
    checkToken(TokenType::RPAREN);

    return call_expression;
}

shared_ptr<Expression> Parser::parseIndexExpression(shared_ptr<Expression> left) {
    skipToken(TokenType::LBRACKET);

    // Check for slice: [:end]
    if (current_token && current_token->type == TokenType::COLON) {
        auto slice    = make_shared<SliceExpression>();
        slice->object = std::move(left);
        slice->line   = slice->object ? slice->object->line : 0;
        slice->start  = nullptr;
        setNextToken(); // skip ':'
        if (current_token && current_token->type != TokenType::RBRACKET) {
            slice->end = parseExpression(Precedence::LOWEST);
            setNextToken();
        }
        checkToken(TokenType::RBRACKET);
        return slice;
    }

    auto expr = parseExpression(Precedence::LOWEST);
    setNextToken();

    // Check for slice: [start:] or [start:end]
    if (current_token && current_token->type == TokenType::COLON) {
        auto slice    = make_shared<SliceExpression>();
        slice->object = std::move(left);
        slice->line   = slice->object ? slice->object->line : 0;
        slice->start  = std::move(expr);
        setNextToken(); // skip ':'
        if (current_token && current_token->type != TokenType::RBRACKET) {
            slice->end = parseExpression(Precedence::LOWEST);
            setNextToken();
        }
        checkToken(TokenType::RBRACKET);
        return slice;
    }

    // Regular index expression
    auto index_expression   = make_shared<IndexExpression>();
    index_expression->name  = std::move(left);
    index_expression->line  = index_expression->name ? index_expression->name->line : 0;
    index_expression->index = std::move(expr);
    checkToken(TokenType::RBRACKET);

    return index_expression;
}

shared_ptr<Expression> Parser::parseIntegerLiteral() {
    auto integerLiteral   = make_shared<IntegerLiteral>();
    integerLiteral->line  = current_token->line;
    integerLiteral->token = current_token;
    try {
        integerLiteral->value = stoll(current_token->text);
    } catch (const std::exception&) {
        throw ParseError("[줄 " + to_string(current_token->line) + "] 정수 " + withJosa(current_token->text, "은", "는")
                             + " 너무 큽니다. 9223372036854775807까지 쓸 수 있습니다.",
            current_token->line, current_token->column, current_token->endColumn);
    }
    return integerLiteral;
}

shared_ptr<Expression> Parser::parseFloatLiteral() {
    auto floatLiteral   = make_shared<FloatLiteral>();
    floatLiteral->line  = current_token->line;
    floatLiteral->token = current_token;
    try {
        floatLiteral->value = stod(current_token->text);
    } catch (const std::exception&) {
        throw runtime_error("실수 리터럴 파싱 실패: " + current_token->text);
    }
    return floatLiteral;
}

shared_ptr<Expression> Parser::parseBooleanLiteral() {
    auto booleanLiteral   = make_shared<BooleanLiteral>();
    booleanLiteral->line  = current_token->line;
    booleanLiteral->token = current_token;
    booleanLiteral->value = current_token->type == TokenType::TRUE;
    return booleanLiteral;
}

shared_ptr<Expression> Parser::parseStringLiteral() {
    auto token        = current_token;
    const string& raw = token->text;

    vector<string> literals;
    vector<shared_ptr<Expression>> expressions;
    string current;
    int innerDepth = 0;

    for (size_t i = 0; i < raw.size();) {
        const char c = raw[i];
        if ((c == '{' || c == '}') && i + 1 < raw.size() && raw[i + 1] == c) {
            current += c; // {{ → {, }} → }
            i += 2;
            continue;
        }
        if (c == '{') {
            const size_t close = interpolation::findEnd(raw, i);
            if (close == string::npos) {
                current += c;
                i++;
                continue;
            }
            const string inner = raw.substr(i + 1, close - i - 1);
            if (isBlankText(inner)) {
                current += raw.substr(i, close - i + 1);
            } else {
                expressions.push_back(parseInterpolationExpression(inner, *token, innerDepth));
                literals.push_back(std::move(current));
                current.clear();
            }
            i = close + 1;
            continue;
        }
        current += c;
        i++;
    }
    literals.push_back(std::move(current));

    if (expressions.empty()) {
        auto stringLiteral   = make_shared<StringLiteral>();
        stringLiteral->line  = token->line;
        stringLiteral->token = token;
        stringLiteral->value = std::move(literals.front());
        return stringLiteral;
    }

    auto interpolated         = make_shared<InterpolatedStringLiteral>();
    interpolated->line        = token->line;
    interpolated->token       = token;
    interpolated->literals    = std::move(literals);
    interpolated->expressions = std::move(expressions);
    // 보간 식의 깊이를 바깥 식 깊이에 더한다 (kMaxExpressionDepth가 보간 안까지 합쳐 적용되도록).
    nestedExpressionDepth_ = std::max(nestedExpressionDepth_, innerDepth);
    return interpolated;
}

// {…} 안의 텍스트를 새 렉서·파서로 식 하나로 파싱한다. 토큰 위치는 바깥 문자열 토큰의 위치로 맞춘다.
shared_ptr<Expression> Parser::parseInterpolationExpression(
    const string& text, const Token& stringToken, int& innerDepth) {
    static const string kBraceHint = " (중괄호를 글자로 쓰려면 {{ 와 }} 또는 \\{ 와 \\}를 쓰세요.)";
    const auto fail                = [&](const string& reason) -> ParseError {
        // 중첩 보간의 오류를 다시 감쌀 때는 안내 문구를 한 번만 붙인다
        const bool hasHint = reason.find(kBraceHint) != string::npos;
        return ParseError("[줄 " + to_string(stringToken.line) + "] 문자열 보간 {" + text
                              + "} 안의 식을 해석할 수 없습니다: " + reason + (hasHint ? "" : kBraceHint),
            stringToken.line, stringToken.column, stringToken.endColumn);
    };

    const size_t first   = text.find_first_not_of(" \t\r\n");
    const size_t last    = text.find_last_not_of(" \t\r\n");
    const string trimmed = text.substr(first, last - first + 1);

    Parser sub;
    try {
        Lexer lexer;
        sub.tokens = lexer.TokenizeExpression(utf8::toCodePoints(trimmed));
    } catch (const ParseError& e) {
        throw fail(stripLinePrefix(e.what()));
    }
    sub.names_ = names_;
    sub.tokens = particles::separate(sub.tokens, *names_);
    for (auto& t : sub.tokens) {
        t->line      = stringToken.line;
        t->column    = stringToken.column;
        t->endColumn = stringToken.endColumn;
    }
    if (sub.tokens.empty()) {
        throw fail("식이 비어 있습니다.");
    }
    // 파서는 문장 끝 NEW_LINE이 있다고 가정한다 (식이 덜 끝났을 때 nullptr 토큰을 보지 않도록).
    sub.tokens.push_back(make_shared<Token>(
        Token{TokenType::NEW_LINE, "\n", stringToken.line, stringToken.column, stringToken.endColumn}));

    shared_ptr<Expression> expression;
    try {
        sub.initialization();
        sub.expressionNesting_ = expressionNesting_; // 재귀 한도는 바깥과 합쳐 센다
        expression             = sub.parseExpression(Precedence::LOWEST);
        sub.setNextToken();
    } catch (const ExpressionTooDeepException&) {
        throw;
    } catch (const ParseError& e) {
        throw fail(stripLinePrefix(e.what()));
    }
    if (sub.current_token != nullptr && sub.current_token->type != TokenType::NEW_LINE
        && sub.current_token->type != TokenType::END_OF_FILE) {
        throw fail("식 뒤에 " + withJosa(describeToken(*sub.current_token), "이", "가") + " 더 있습니다.");
    }
    innerDepth = std::max(innerDepth, sub.nestedExpressionDepth_);
    return expression;
}

// 쉼표를 건너뛴다. 닫는 괄호 바로 앞의 쉼표면 false (끝에 쉼표를 남겨도 된다).
bool Parser::anotherItemFollows(TokenType closing) {
    skipToken(TokenType::COMMA);
    return current_token != nullptr && current_token->type != closing;
}

shared_ptr<Expression> Parser::parseArrayLiteral() {
    auto arrayLiteral  = make_shared<ArrayLiteral>();
    arrayLiteral->line = current_token ? current_token->line : 0;

    skipToken(TokenType::LBRACKET);
    if (current_token != nullptr && current_token->type != TokenType::RBRACKET) {
        do {
            auto element = parseExpression(Precedence::LOWEST);
            arrayLiteral->elements.push_back(element);
            setNextToken();
        } while (current_token != nullptr && current_token->type == TokenType::COMMA
                 && anotherItemFollows(TokenType::RBRACKET));
    }

    checkToken(TokenType::RBRACKET);
    return arrayLiteral;
}

shared_ptr<Expression> Parser::parseHashMapLiteral() {
    auto hashMapLiteral  = make_shared<HashMapLiteral>();
    hashMapLiteral->line = current_token ? current_token->line : 0;

    skipToken(TokenType::LBRACE);
    if (current_token != nullptr && current_token->type != TokenType::RBRACE) {
        do {
            auto key = parseExpression(Precedence::LOWEST);
            hashMapLiteral->keys.push_back(key);
            setNextToken();
            skipToken(TokenType::COLON);
            auto value = parseExpression(Precedence::LOWEST);
            hashMapLiteral->values.push_back(value);
            setNextToken();
        } while (current_token != nullptr && current_token->type == TokenType::COMMA
                 && anotherItemFollows(TokenType::RBRACE));
    }
    checkToken(TokenType::RBRACE);

    return hashMapLiteral;
}

shared_ptr<Expression> Parser::parseNullLiteral() {
    auto nullLiteral   = make_shared<NullLiteral>();
    nullLiteral->line  = current_token->line;
    nullLiteral->token = current_token;
    return nullLiteral;
}

// 람다: 함수(타입 이름, ...) 표현식
shared_ptr<Expression> Parser::parseLambdaExpression() {
    const long long startLine = current_token ? current_token->line : 0;
    skipToken(TokenType::함수);
    skipToken(TokenType::LPAREN);

    auto lambda  = make_shared<LambdaExpression>();
    lambda->line = startLine;

    // 파라미터 파싱
    if (current_token->type != TokenType::RPAREN) {
        do {
            lambda->parameterTypes.push_back(current_token);
            setNextToken();

            rejectLoneParameter(*lambda->parameterTypes.back());
            checkDeclaredName();
            auto ident   = make_shared<IdentifierExpression>();
            ident->name  = current_token->text;
            ident->token = current_token;
            lambda->parameters.push_back(ident);
            skipToken(TokenType::IDENTIFIER);
        } while (current_token->type == TokenType::COMMA && (skipToken(TokenType::COMMA), true));
    }
    skipToken(TokenType::RPAREN);

    // 리턴 타입 (선택)
    if (current_token != nullptr && current_token->type == TokenType::RIGHT_ARROW) {
        skipToken(TokenType::RIGHT_ARROW);
        rejectNothingAsReturnType();
        lambda->returnType = current_token;
        setNextToken();
    }

    // 본문: 단일 표현식. 뒤에 오는 조사는 바깥 문장의 것이다: 명단을 함수(정수 x) x * x로 매핑
    lambda->body = parseOperatorExpression(Precedence::LOWEST);

    return lambda;
}

// 후위 표현식: 변수++ 또는 변수--
shared_ptr<Expression> Parser::parsePostfixExpression(shared_ptr<Expression> left) {
    const bool isWholeStatement = readsStatement_ && expressionNesting_ == 1 && next_token != nullptr
                               && next_token->type == TokenType::NEW_LINE && isPlace(*left);
    if (!isWholeStatement && !dynamic_cast<IdentifierExpression*>(left.get())) {
        throw ParseError("[줄 " + to_string(current_token->line) + "] 증감 연산자는 변수에만 사용할 수 있습니다.",
            current_token->line, current_token->column, current_token->endColumn);
    }
    auto postfix   = make_shared<PostfixExpression>();
    postfix->line  = current_token->line;
    postfix->token = current_token;
    postfix->left  = std::move(left);
    return postfix;
}
