#ifndef AST_DECLARATIONS_H
#define AST_DECLARATIONS_H

#include "syntax/ast/statements.h"

// 문장이 바로 선언하는 변수들. 안쪽 블록의 선언은 세지 않는다.
inline std::vector<const InitializationStatement*> declarationsIn(const Statement& statement) {
    if (auto* declaration = dynamic_cast<const InitializationStatement*>(&statement)) {
        return {declaration};
    }
    std::vector<const InitializationStatement*> declarations;
    if (auto* unpack = dynamic_cast<const UnpackStatement*>(&statement)) {
        for (const auto& target : unpack->targets) {
            if (auto* declaration = dynamic_cast<const InitializationStatement*>(target.get())) {
                declarations.push_back(declaration);
            }
        }
    }
    return declarations;
}

#endif // AST_DECLARATIONS_H
