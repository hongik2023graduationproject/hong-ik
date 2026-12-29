#ifndef EXPRESSIONS_H
#define EXPRESSIONS_H

#include "syntax/ast/node.h"
#include "syntax/token.h"
#include <memory>
#include <vector>

class Expression : public Node {};

// UnpackStatement의 값에서 index번째 원소
class UnpackedElement : public Expression {
public:
    size_t index;
    std::shared_ptr<Expression> written; // 그 자리에 적은 식. 값을 늘어놓지 않았으면 nullptr

    explicit UnpackedElement(size_t index) : index(index) {}

    std::string String() override {
        return "<" + std::to_string(index + 1) + "번째 값>";
    }
};

class InfixExpression : public Expression {
public:
    std::shared_ptr<Token> token;
    std::shared_ptr<Expression> left;
    std::shared_ptr<Expression> right;

    InfixExpression() = default;
    InfixExpression(std::shared_ptr<Token> token, std::shared_ptr<Expression> left, std::shared_ptr<Expression> right)
        : token(std::move(token)), left(std::move(left)), right(std::move(right)) {}

    std::string String() override {
        std::string l  = left ? left->String() : "<null>";
        std::string r  = right ? right->String() : "<null>";
        std::string op = token ? token->text : "?";
        return "(" + l + " " + op + " " + r + ")";
    }
};

class PrefixExpression : public Expression {
public:
    std::shared_ptr<Token> token;
    std::shared_ptr<Expression> right;

    std::string String() override {
        std::string op = token ? token->text : "?";
        std::string r  = right ? right->String() : "<null>";
        return "(" + op + r + ")";
    }
};

class IdentifierExpression : public Expression {
public:
    std::string name;
    std::shared_ptr<Token> token; // 이름 토큰 (LSP 위치용, 없으면 nullptr)

    std::string String() override {
        return name;
    }
};

// 함수 호출을 위한 표현식
class CallExpression : public Expression {
public:
    std::shared_ptr<Expression> function;
    std::vector<std::shared_ptr<Expression>> arguments;
    enum class Ending { None, Link, Final };
    Ending ending = Ending::None;
    bool withParticles = false; // 명단에 3을 추가
    std::string methodAdvice; // 통장을 비우기: 통장이 메서드 '비우기'를 가진 객체일 때 알릴 말

    std::string String() override {
        std::string s = ":" + (function ? function->String() : "<null>");
        s += " (";
        for (auto& arg : arguments) {
            s += arg->String();
            s += ", ";
        }
        s += ")";
        return s;
    }
};

class MemberAccessExpression : public Expression {
public:
    std::shared_ptr<Expression> object;
    std::string member;

    std::string String() override {
        return (object ? object->String() : "<null>") + "." + member;
    }
};

class MethodCallExpression : public Expression {
public:
    std::shared_ptr<Expression> object;
    std::string method;
    std::vector<std::shared_ptr<Expression>> arguments;
    std::shared_ptr<Token> verb; // 조사로 부른 문장의 서술어. 점과 괄호로 불렀으면 nullptr
    CallExpression::Ending ending = CallExpression::Ending::None;

    std::string String() override {
        std::string s = (object ? object->String() : "<null>") + "." + method + "(";
        for (size_t i = 0; i < arguments.size(); i++) {
            if (i > 0) {
                s += ", ";
            }
            s += arguments[i]->String();
        }
        s += ")";
        return s;
    }
};

// 철수의 잔액: 객체에 그 이름의 필드나 메서드가 있으면 그것, 없으면 함수 호출 잔액(철수)
class PossessiveExpression : public Expression {
public:
    std::shared_ptr<Expression> owner;
    std::shared_ptr<IdentifierExpression> name;

    std::string String() override {
        return owner->String() + "의 " + name->name;
    }
};

class IndexExpression : public Expression {
public:
    std::shared_ptr<Expression> name;
    std::shared_ptr<Expression> index;

    std::string String() override {
        return name->String() + "[" + index->String() + "]";
    }
};

class SliceExpression : public Expression {
public:
    std::shared_ptr<Expression> object;
    std::shared_ptr<Expression> start; // nullptr if omitted
    std::shared_ptr<Expression> end; // nullptr if omitted

    std::string String() override {
        std::string s = object ? object->String() : "<null>";
        s += "[";
        if (start) {
            s += start->String();
        }
        s += ":";
        if (end) {
            s += end->String();
        }
        s += "]";
        return s;
    }
};

// 후위 표현식 (변수++ 또는 변수--)
class PostfixExpression : public Expression {
public:
    std::shared_ptr<Token> token; // ++ 또는 --
    std::shared_ptr<Expression> left; // 피연산자 (식별자)

    std::string String() override {
        std::string l  = left ? left->String() : "<null>";
        std::string op = token ? token->text : "?";
        return "(" + l + op + ")";
    }
};

class LambdaExpression : public Expression {
public:
    std::vector<std::shared_ptr<Token>> parameterTypes;
    std::vector<std::shared_ptr<IdentifierExpression>> parameters;
    std::shared_ptr<Expression> body;
    std::shared_ptr<Token> returnType;

    std::string String() override {
        std::string s = "함수(";
        for (size_t i = 0; i < parameterTypes.size(); i++) {
            if (i > 0) {
                s += ", ";
            }
            s += (parameterTypes[i] ? parameterTypes[i]->text + " " : "") + parameters[i]->name;
        }
        s += ") ";
        if (body) {
            s += body->String();
        }
        return s;
    }
};

// 범위 패턴: 1~5 (1 이상 5 이하)
class RangePatternExpression : public Expression {
public:
    std::shared_ptr<Expression> start;
    std::shared_ptr<Expression> end;

    std::string String() override {
        return start->String() + "~" + end->String();
    }
};

// 경계 패턴: 5 이상, 5 미만
class BoundPatternExpression : public Expression {
public:
    TokenType op = TokenType::GREATER_EQUAL;
    std::string word;
    std::shared_ptr<Expression> value;

    std::string String() override {
        return value->String() + " " + word;
    }
};

// 타입 패턴: 정수, 실수, 문자, 논리, 배열, 사전
class TypePatternExpression : public Expression {
public:
    std::shared_ptr<Token> typeToken;

    std::string String() override {
        return typeToken->text;
    }
};

#endif // EXPRESSIONS_H
