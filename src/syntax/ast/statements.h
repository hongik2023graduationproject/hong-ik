#ifndef STATEMENTS_H
#define STATEMENTS_H

#include "syntax/ast/expressions.h"
#include "syntax/ast/node.h"
#include <memory>

class Statement : public Node {
public:
    std::shared_ptr<Token> ending; // 한국어로 쓴 대입문의 서술어: 줄인다, 줄이고. 없으면 nullptr
};

class ImportStatement : public Statement {
public:
    std::string filename;

    std::string String() override {
        return "가져오기 \"" + filename + "\"";
    }
};

class InitializationStatement : public Statement {
public:
    std::shared_ptr<Token> type;
    std::string name;
    std::shared_ptr<Token> nameToken;  // 이름 토큰 (LSP 위치용, 없으면 nullptr)
    std::shared_ptr<Expression> value;
    bool isOptional = false;

    std::string String() override {
        std::string optStr = isOptional ? "?" : "";
        return "[" + type->text + optStr + "] " + name + " = " + value->String();
    }
};

class AssignmentStatement : public Statement {
public:
    std::string name;
    std::shared_ptr<Expression> value;

    std::string String() override {
        return name + " = " + value->String();
    }
};

class ExpressionStatement : public Statement {
public:
    std::shared_ptr<Expression> expression;

    ExpressionStatement() = default;
    explicit ExpressionStatement(std::shared_ptr<Expression> expression) : expression(std::move(expression)) {}

    std::string String() override {
        if (expression == nullptr) {
            return "";
        }
        return expression->String();
    }
};

class ReturnStatement : public Statement {
public:
    std::shared_ptr<Expression> expression;

    std::string String() override {
        return "return " + expression->String();
    }
};

class BlockStatement : public Statement {
public:
    std::vector<std::shared_ptr<Statement>> statements;

    std::string String() override {
        std::string s;
        for (auto& stm : statements) {
            s += "  " + stm->String() + '\n';
        }
        return s;
    }
};

class IfStatement : public Statement {
public:
    std::shared_ptr<Expression> condition;
    std::shared_ptr<BlockStatement> consequence;
    std::shared_ptr<BlockStatement> then;

    std::string String() override {
        std::string s = "만약 " + condition->String() + " 라면\n" + consequence->String();
        if (then != nullptr) {
            s += "아니면\n" + then->String();
        }
        return s;
    }
};

class WhileStatement : public Statement {
public:
    std::shared_ptr<Expression> condition;
    std::shared_ptr<BlockStatement> body;

    std::string String() override {
        std::string s = "반복 " + condition->String() + " 동안\n" + body->String();
        return s;
    }
};

class BreakStatement : public Statement {
public:
    std::string String() override {
        return "중단";
    }
};

class ContinueStatement : public Statement {
public:
    std::string String() override {
        return "계속";
    }
};

class CompoundAssignmentStatement : public Statement {
public:
    std::string name;
    std::shared_ptr<Token> op;
    std::shared_ptr<Expression> value;

    std::string String() override {
        return name + " " + op->text + " " + value->String();
    }
};

class ForEachStatement : public Statement {
public:
    std::shared_ptr<Token> elementType;
    bool elementOptional = false;
    std::string elementName;
    std::shared_ptr<Token> nameToken;  // 이름 토큰 (LSP 위치용, 없으면 nullptr)
    std::shared_ptr<Expression> iterable;
    std::shared_ptr<BlockStatement> body;

    std::string String() override {
        std::string s = "각각 [" + elementType->text + "]" + elementName + " ";
        s += iterable->String() + " 에서\n" + body->String();
        return s;
    }
};

class TryCatchStatement : public Statement {
public:
    std::shared_ptr<BlockStatement> tryBody;
    std::string errorName;
    std::shared_ptr<BlockStatement> catchBody;

    std::string String() override {
        std::string s = "시도\n" + tryBody->String();
        s += "실패 " + errorName + "\n" + catchBody->String();
        return s;
    }
};

class FunctionStatement : public Statement {
public:
    std::vector<std::shared_ptr<Token>> parameterTypes;
    std::vector<std::shared_ptr<IdentifierExpression>> parameters;
    std::vector<std::shared_ptr<Expression>> defaultValues;
    std::vector<bool> parameterOptionals;
    std::vector<std::string> parameterParticles; // 적은 그대로(을, 에게 …). 적지 않은 매개변수는 빈 문자열, 메서드는 빈 목록
    std::string name;
    std::shared_ptr<Token> nameToken;  // 이름 토큰 (LSP 위치용, 없으면 nullptr)
    std::shared_ptr<BlockStatement> body;
    std::shared_ptr<Token> returnType;
    bool returnTypeOptional = false;

    std::string String() override {
        std::string str = "함수: ";

        for (size_t i = 0; i < parameterTypes.size(); i++) {
            str += "[" + parameterTypes[i]->text + "]" + parameters[i]->String() + ", ";
        }
        str += name;

        if (returnType != nullptr) {
            str += " -> ";
            str += "[" + returnType->text + "]";
        }

        str += " {\n";
        str += body->String();
        str += "}\n";
        return str;
    }
};

class MatchStatement : public Statement {
public:
    std::shared_ptr<Expression> subject;
    std::vector<std::shared_ptr<Expression>> caseValues;
    std::vector<std::shared_ptr<BlockStatement>> caseBodies;
    std::vector<std::shared_ptr<Expression>> caseGuards; // 조건 가드 (만약 ...)
    std::shared_ptr<BlockStatement> defaultBody;

    std::string String() override {
        std::string s = "비교 " + subject->String() + ":\n";
        for (size_t i = 0; i < caseValues.size(); i++) {
            s += "  경우 " + caseValues[i]->String();
            if (i < caseGuards.size() && caseGuards[i]) {
                s += " 만약 " + caseGuards[i]->String();
            }
            s += ":\n" + caseBodies[i]->String();
        }
        if (defaultBody) {
            s += "  기본:\n" + defaultBody->String();
        }
        return s;
    }
};

class ForRangeStatement : public Statement {
public:
    std::shared_ptr<Token> varType;
    std::string varName;
    std::shared_ptr<Token> nameToken;  // 이름 토큰 (LSP 위치용, 없으면 nullptr)
    std::shared_ptr<Expression> startExpr;
    std::shared_ptr<Expression> endExpr;
    bool includesEnd = true; // '전까지'면 거짓
    std::shared_ptr<Expression> stepExpr; // '3씩'. 없으면 1
    std::shared_ptr<BlockStatement> body;

    std::string String() override {
        std::string s = "반복 " + varType->text + " " + varName + " = ";
        s += startExpr->String() + " 부터 " + endExpr->String() + (includesEnd ? " 까지" : " 전까지") + ":\n";
        s += body->String();
        return s;
    }
};

class ClassStatement : public Statement {
public:
    std::string name;
    std::shared_ptr<Token> nameToken;  // 이름 토큰 (LSP 위치용, 없으면 nullptr)
    std::string parentName;
    std::vector<std::shared_ptr<Token>> fieldTypes;
    std::vector<std::string> fieldNames;
    std::vector<bool> fieldOptionals;
    std::vector<std::shared_ptr<Token>> fieldNameTokens;  // fieldNames와 1:1
    std::vector<std::shared_ptr<Expression>> fieldDefaults; // fieldNames와 1:1, 기본값이 없으면 nullptr
    std::vector<std::shared_ptr<Token>> constructorParamTypes;
    std::vector<std::shared_ptr<IdentifierExpression>> constructorParams;
    std::vector<bool> constructorParamOptionals;
    std::vector<std::shared_ptr<Expression>> constructorDefaults;
    std::shared_ptr<BlockStatement> constructorBody;
    std::vector<std::shared_ptr<FunctionStatement>> methods;

    std::string String() override {
        std::string s = "클래스 " + name + ":\n";
        for (size_t i = 0; i < fieldTypes.size(); i++) {
            s += "  " + fieldTypes[i]->text + " " + fieldNames[i]
               + (fieldDefaults[i] ? " = " + fieldDefaults[i]->String() : "") + "\n";
        }
        return s;
    }
};

class YieldStatement : public Statement {
public:
    std::shared_ptr<Expression> expression;

    std::string String() override {
        return "생산 " + expression->String();
    }
};

// 대상.필드 = 값, 대상.필드 += 값
class MemberAssignmentStatement : public Statement {
public:
    std::shared_ptr<Expression> object;
    std::string member;
    std::shared_ptr<Token> op; // 복합 대입 연산자. '='이면 nullptr
    std::shared_ptr<Expression> value;

    std::string String() override {
        return object->String() + "." + member + " " + (op ? op->text : "=") + " " + value->String();
    }
};

class IndexAssignmentStatement : public Statement {
public:
    std::shared_ptr<Token> op; // 복합 대입 연산자. '='이면 nullptr
    std::shared_ptr<Expression> collection;
    std::shared_ptr<Expression> index;
    std::shared_ptr<Expression> value;

    std::string String() override {
        return collection->String() + "[" + index->String() + "] " + (op ? op->text : "=") + " " + value->String();
    }
};

// a, b = 값, 정수 a, 정수 b = 값
class UnpackStatement : public Statement {
public:
    std::shared_ptr<Expression> value;
    std::vector<std::shared_ptr<Statement>> targets; // 값이 UnpackedElement인 선언이나 대입

    std::string String() override {
        std::string s;
        for (const auto& target : targets) {
            s += (s.empty() ? "" : "; ") + target->String();
        }
        return s + " <- " + value->String();
    }
};

#endif // STATEMENTS_H
