#pragma once

#include "syntax/ast/expressions.h"
#include "syntax/ast/statements.h"
#include "syntax/parse_error.h"

namespace verb_chain {
    using Ending = CallExpression::Ending;

    // 문장의 어미와 그 서술어
    inline std::pair<Ending, const Token*> endingOf(const Statement& statement) {
        if (statement.ending) {
            return {statement.ending->text.ends_with("다") ? Ending::Final : Ending::Link, statement.ending.get()};
        }
        const auto* expr = dynamic_cast<const ExpressionStatement*>(&statement);
        const auto* method = expr ? dynamic_cast<const MethodCallExpression*>(expr->expression.get()) : nullptr;
        if (method && method->verb) {
            return {method->ending, method->verb.get()};
        }
        const auto* call = expr ? dynamic_cast<const CallExpression*>(expr->expression.get()) : nullptr;
        if (!call || call->ending == Ending::None) {
            return {Ending::None, nullptr};
        }
        return {call->ending, static_cast<const IdentifierExpression&>(*call->function).token.get()};
    }
}

// 각 문장 목록에서만 연결한다. 들여쓰기 경계를 넘어 다음 문장을 찾지 않는다.
inline void validateVerbChain(const std::vector<std::shared_ptr<Statement>>& statements) {
    const Token* pending = nullptr;
    for (const auto& statement : statements) {
        const auto [ending, word] = verb_chain::endingOf(*statement);
        if (pending && ending == verb_chain::Ending::None) {
            break;
        }
        pending = ending == verb_chain::Ending::Link ? word : nullptr;
    }
    if (pending) {
        throw ParseError("[줄 " + std::to_string(pending->line)
            + "] 연결 어미 뒤에는 같은 블록에서 문장을 이어 쓰고 종결형으로 끝내세요.",
            pending->line, pending->column, pending->endColumn);
    }
}
