#ifndef VALUE_SOURCE_H
#define VALUE_SOURCE_H

#include "syntax/ast/expressions.h"

// 담으려던 값이 어디서 왔는지. 타입이 다를 때 고치는 법이 달라진다.
enum class ValueSource : unsigned char {
    Plain,
    IntegerDivision, // 값이 정수라면 정수끼리 나눈 것이다
    Iteration, // 각각 반복이 꺼낸 원소
};

// 반복 정수 i = 0 부터 10 까지 2씩 에서 정수여야 하는 자리
enum class RangePart : unsigned char { Start, End, Step };

// 나눗셈이 든 계산의 결과가 정수라면 그 나눗셈은 모두 정수끼리 나눈 것이다.
inline ValueSource valueSourceOf(const Expression* written) {
    if (auto* unpacked = dynamic_cast<const UnpackedElement*>(written)) {
        return valueSourceOf(unpacked->written.get());
    }
    if (auto* prefix = dynamic_cast<const PrefixExpression*>(written)) {
        return valueSourceOf(prefix->right.get());
    }
    auto* infix = dynamic_cast<const InfixExpression*>(written);
    if (!infix) {
        return ValueSource::Plain;
    }
    if (infix->token->type == TokenType::SLASH) {
        return ValueSource::IntegerDivision;
    }
    const ValueSource left = valueSourceOf(infix->left.get());
    return left == ValueSource::Plain ? valueSourceOf(infix->right.get()) : left;
}

#endif // VALUE_SOURCE_H
