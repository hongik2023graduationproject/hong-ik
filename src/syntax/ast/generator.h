#ifndef AST_GENERATOR_H
#define AST_GENERATOR_H

#include "syntax/ast/statements.h"

// 함수 본문 어딘가에 '생산'이 있으면 제너레이터다. 안쪽에 따로 선언한 함수의 '생산'은 세지 않는다.
inline bool containsYield(const Statement* statement) {
    if (!statement) {
        return false;
    }
    if (dynamic_cast<const YieldStatement*>(statement)) {
        return true;
    }
    if (auto* block = dynamic_cast<const BlockStatement*>(statement)) {
        for (const auto& inner : block->statements) {
            if (containsYield(inner.get())) {
                return true;
            }
        }
        return false;
    }
    if (auto* branch = dynamic_cast<const IfStatement*>(statement)) {
        return containsYield(branch->consequence.get()) || containsYield(branch->then.get());
    }
    if (auto* loop = dynamic_cast<const WhileStatement*>(statement)) {
        return containsYield(loop->body.get());
    }
    if (auto* loop = dynamic_cast<const ForEachStatement*>(statement)) {
        return containsYield(loop->body.get());
    }
    if (auto* loop = dynamic_cast<const ForRangeStatement*>(statement)) {
        return containsYield(loop->body.get());
    }
    if (auto* attempt = dynamic_cast<const TryCatchStatement*>(statement)) {
        return containsYield(attempt->tryBody.get()) || containsYield(attempt->catchBody.get());
    }
    if (auto* match = dynamic_cast<const MatchStatement*>(statement)) {
        for (const auto& body : match->caseBodies) {
            if (containsYield(body.get())) {
                return true;
            }
        }
        return containsYield(match->defaultBody.get());
    }
    return false;
}

#endif // AST_GENERATOR_H
