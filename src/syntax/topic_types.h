#pragma once

#include "syntax/ast/generator.h"
#include "syntax/ast/literals.h"
#include "syntax/parse_error.h"
#include "syntax/token_split.h"
#include <map>
#include <vector>

// 주제 선언을 기호 선언과 같은 AST로 완성한다. 검사 모드와 무관하며 식을 실행하지 않는다.
namespace topic_types {
    using Scope = std::map<std::string, std::pair<std::string, bool>>; // 타입, 함수 여부

    class Resolver {
        std::vector<Scope> scopes;

        std::string lookup(const std::string& name, bool call) const {
            for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                if (const auto pos = it->find(name); pos != it->end()) {
                    return pos->second.second == call ? pos->second.first : "";
                }
            }
            if (!call) return "";
            if (name == "길이" || name == "정수변환") return "정수";
            if (name == "정렬" || name == "걸러내기" || name == "분리") return "배열";
            if (name == "포함" || name == "파일존재") return "논리";
            return "";
        }

        std::string infer(const Expression* expr) const {
            if (dynamic_cast<const IntegerLiteral*>(expr)) return "정수";
            if (dynamic_cast<const FloatLiteral*>(expr)) return "실수";
            if (dynamic_cast<const BooleanLiteral*>(expr)) return "논리";
            if (dynamic_cast<const StringLiteral*>(expr) || dynamic_cast<const InterpolatedStringLiteral*>(expr))
                return "문자";
            if (dynamic_cast<const ArrayLiteral*>(expr)) return "배열";
            if (dynamic_cast<const HashMapLiteral*>(expr)) return "사전";
            if (auto id = dynamic_cast<const IdentifierExpression*>(expr)) return lookup(id->name, false);
            if (auto call = dynamic_cast<const CallExpression*>(expr)) {
                auto id = dynamic_cast<const IdentifierExpression*>(call->function.get());
                return id ? lookup(id->name, true) : "";
            }
            if (auto field = dynamic_cast<const PossessiveExpression*>(expr)) {
                // 객체의 '길이'는 임의의 타입인 필드일 수 있다.
                const auto owner = infer(field->owner.get());
                if (field->name->name == "길이" && (owner == "배열" || owner == "문자" || owner == "사전"))
                    return lookup("길이", true);
                return "";
            }
            if (auto unary = dynamic_cast<const PrefixExpression*>(expr)) {
                return unary->token->type == TokenType::BANG ? "논리" : infer(unary->right.get());
            }
            auto binary = dynamic_cast<const InfixExpression*>(expr);
            if (!binary) return "";
            switch (binary->token->type) {
            case TokenType::EQUAL:
            case TokenType::NOT_EQUAL:
            case TokenType::LESS_THAN:
            case TokenType::LESS_EQUAL:
            case TokenType::GREATER_THAN:
            case TokenType::GREATER_EQUAL:
            case TokenType::LOGICAL_AND:
            case TokenType::LOGICAL_OR:
                return "논리";
            default:
                break;
            }
            const auto left = infer(binary->left.get());
            const auto right = infer(binary->right.get());
            if (binary->token->type == TokenType::PLUS && left == right && (left == "문자" || left == "배열"))
                return left;
            if (left == "정수" && right == "정수") return "정수";
            if ((left == "정수" || left == "실수") && (right == "정수" || right == "실수")) return "실수";
            return "";
        }

        void block(const std::shared_ptr<BlockStatement>& body, Scope locals = {}) {
            if (!body) return;
            scopes.push_back(std::move(locals));
            visit(body->statements);
            scopes.pop_back();
        }

        static Scope parameters(const auto& names, const auto& types, const auto& optional) {
            Scope vars;
            for (size_t i = 0; i < names.size(); ++i)
                vars[names[i]->name] = {optional[i] ? "" : types[i]->text, false};
            return vars;
        }

        void function(const FunctionStatement& fn) {
            block(fn.body, parameters(fn.parameters, fn.parameterTypes, fn.parameterOptionals));
        }

        void visit(const std::vector<std::shared_ptr<Statement>>& statements) {
            for (const auto& stmt : statements) {
                if (auto decl = dynamic_cast<InitializationStatement*>(stmt.get())) {
                    auto& token = *decl->type;
                    if (token.text == "<추론>") {
                        const auto type = infer(decl->value.get());
                        if (type.empty()) {
                            const auto& at = *decl->nameToken;
                            std::string reason = "처음 값의 타입을 정할 수 없습니다. 타입을 직접 적습니다. (예: 정수 합 = 점수의 합계)";
                            const auto* value = decl->value.get();
                            if (dynamic_cast<const NullLiteral*>(value)) {
                                reason = "'없음'만으로 타입을 정할 수 없습니다. (예: 정수? " + decl->name + " = 없음)";
                            } else if (auto id = dynamic_cast<const IdentifierExpression*>(value);
                                       id && id->name == "길" && !lookup("길이", false).empty()) {
                                reason = "'길이다'는 '길'과 '이다'로 읽습니다. '길이'를 뜻하면 (길이)이다로 적습니다.";
                            } else if (auto field = dynamic_cast<const PossessiveExpression*>(value);
                                       field && field->name->name == "길") {
                                const auto owner = infer(field->owner.get());
                                if (owner == "배열" || owner == "문자" || owner == "사전")
                                    reason = "'길이다'는 '길'과 '이다'로 읽습니다. 길이를 구하려면 "
                                             "'정수 " + decl->name + " = 대상의 길이'처럼 적습니다.";
                            }
                            throw ParseError("[줄 " + std::to_string(at.line) + "] " + reason,
                                at.line, at.column, at.endColumn);
                        }
                        token = *wordToken(token, type, token.column, token.endColumn);
                    }
                    scopes.back()[decl->name] = {decl->isOptional ? "" : token.text, false};
                } else if (auto fn = dynamic_cast<FunctionStatement*>(stmt.get())) {
                    const auto result = fn->returnType && !fn->returnTypeOptional && !containsYield(fn->body.get())
                        ? fn->returnType->text : "";
                    scopes.back()[fn->name] = {result, true};
                    function(*fn);
                } else if (auto cond = dynamic_cast<IfStatement*>(stmt.get())) {
                    block(cond->consequence);
                    block(cond->then);
                } else if (auto loop = dynamic_cast<WhileStatement*>(stmt.get())) {
                    block(loop->body);
                } else if (auto range = dynamic_cast<ForRangeStatement*>(stmt.get())) {
                    block(range->body, {{range->varName, {range->varType->text, false}}});
                } else if (auto each = dynamic_cast<ForEachStatement*>(stmt.get())) {
                    block(each->body, {{each->elementName, {each->elementOptional ? "" : each->elementType->text, false}}});
                } else if (auto match = dynamic_cast<MatchStatement*>(stmt.get())) {
                    for (const auto& body : match->caseBodies) block(body);
                    block(match->defaultBody);
                } else if (auto attempt = dynamic_cast<TryCatchStatement*>(stmt.get())) {
                    block(attempt->tryBody);
                    block(attempt->catchBody, {{attempt->errorName, {"문자", false}}});
                } else if (auto unpack = dynamic_cast<UnpackStatement*>(stmt.get())) {
                    visit(unpack->targets);
                } else if (auto cls = dynamic_cast<ClassStatement*>(stmt.get())) {
                    block(cls->constructorBody, parameters(cls->constructorParams, cls->constructorParamTypes,
                                                           cls->constructorParamOptionals));
                    for (auto& method : cls->methods) function(*method);
                }
            }
        }

    public:
        Scope resolve(const Scope& previous, const std::vector<std::shared_ptr<Statement>>& statements) {
            scopes.push_back(previous);
            visit(statements);
            return std::move(scopes.front());
        }
    };
}
