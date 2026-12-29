#pragma once

#include "syntax/ast/expressions.h"
#include "syntax/ast/statements.h"
#include "syntax/parse_error.h"

// 각 문장 목록에서만 연결한다. 들여쓰기 경계를 넘어 다음 호출을 찾지 않는다.
inline void validateVerbChain(const std::vector<std::shared_ptr<Statement>>& statements) {
    const Token* pending = nullptr;
    for (const auto& statement : statements) {
        const auto* expr = dynamic_cast<const ExpressionStatement*>(statement.get());
        const auto* call = expr ? dynamic_cast<const CallExpression*>(expr->expression.get()) : nullptr;
        if (pending && (!call || call->ending == CallExpression::Ending::None)) {
            break;
        }
        pending = nullptr;
        if (call && call->ending == CallExpression::Ending::Link) {
            pending = static_cast<const IdentifierExpression&>(*call->function).token.get();
        }
    }
    if (pending) {
        throw ParseError("[줄 " + std::to_string(pending->line)
            + "] 연결 어미 뒤에는 같은 블록에서 호출을 이어 쓰고 '한다'로 끝내세요.",
            pending->line, pending->column, pending->endColumn);
    }
}
