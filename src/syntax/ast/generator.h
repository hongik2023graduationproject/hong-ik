#ifndef AST_GENERATOR_H
#define AST_GENERATOR_H

#include "syntax/ast/statements.h"

// 본문 어딘가에 Kind 문장이 있는가? 안쪽에 따로 선언한 함수는 보지 않는다.
template <typename Kind>
bool containsStatement(const Statement* statement) {
    if (!statement) {
        return false;
    }
    if (dynamic_cast<const Kind*>(statement)) {
        return true;
    }
    if (auto* block = dynamic_cast<const BlockStatement*>(statement)) {
        for (const auto& inner : block->statements) {
            if (containsStatement<Kind>(inner.get())) {
                return true;
            }
        }
        return false;
    }
    if (auto* branch = dynamic_cast<const IfStatement*>(statement)) {
        return containsStatement<Kind>(branch->consequence.get()) || containsStatement<Kind>(branch->then.get());
    }
    if (auto* loop = dynamic_cast<const WhileStatement*>(statement)) {
        return containsStatement<Kind>(loop->body.get());
    }
    if (auto* loop = dynamic_cast<const ForEachStatement*>(statement)) {
        return containsStatement<Kind>(loop->body.get());
    }
    if (auto* loop = dynamic_cast<const ForRangeStatement*>(statement)) {
        return containsStatement<Kind>(loop->body.get());
    }
    if (auto* attempt = dynamic_cast<const TryCatchStatement*>(statement)) {
        return containsStatement<Kind>(attempt->tryBody.get()) || containsStatement<Kind>(attempt->catchBody.get());
    }
    if (auto* match = dynamic_cast<const MatchStatement*>(statement)) {
        for (const auto& body : match->caseBodies) {
            if (containsStatement<Kind>(body.get())) {
                return true;
            }
        }
        return containsStatement<Kind>(match->defaultBody.get());
    }
    return false;
}

// 함수 본문 어딘가에 '생산'이 있으면 제너레이터다.
inline bool containsYield(const Statement* statement) {
    return containsStatement<YieldStatement>(statement);
}

#endif // AST_GENERATOR_H
