#ifndef EQUALITY_H
#define EQUALITY_H

#include "runtime/object.h"
#include "runtime/runtime_exception.h"

// 두 값이 같은지. 숫자는 정수와 실수를 섞어 비교하고, 배열·튜플·사전은 내용으로, 인스턴스와 함수는 같은 객체인지로
// 비교한다. 종류가 다르면 다르다. 비교문의 '경우', 포함, 찾기와 컬렉션의 ==가 함께 쓴다.
inline bool valuesEqual(const Object& a, const Object& b, int depth = 0) {
    constexpr int kMaxDepth = 500;
    if (depth > kMaxDepth) {
        throw RuntimeException("너무 깊게 중첩되었거나 자기 자신을 담은 값은 비교할 수 없습니다.");
    }
    if (&a == &b) {
        return true;
    }
    const auto isNumber = [](const Object& o) { return o.type == ObjectType::INTEGER || o.type == ObjectType::FLOAT; };
    if (isNumber(a) && isNumber(b)) {
        if (a.type == b.type && a.type == ObjectType::INTEGER) {
            return static_cast<const Integer&>(a).value == static_cast<const Integer&>(b).value;
        }
        const auto number = [](const Object& o) {
            return o.type == ObjectType::INTEGER ? static_cast<double>(static_cast<const Integer&>(o).value)
                                                 : static_cast<const Float&>(o).value;
        };
        return number(a) == number(b);
    }
    if (a.type != b.type) {
        return false;
    }
    const auto sameElements = [depth](const auto& left, const auto& right) {
        if (left.size() != right.size()) {
            return false;
        }
        for (size_t i = 0; i < left.size(); i++) {
            if (!valuesEqual(*left[i], *right[i], depth + 1)) {
                return false;
            }
        }
        return true;
    };
    switch (a.type) {
    case ObjectType::NULL_OBJ:
        return true;
    case ObjectType::BOOLEAN:
        return static_cast<const Boolean&>(a).value == static_cast<const Boolean&>(b).value;
    case ObjectType::STRING:
        return static_cast<const String&>(a).value == static_cast<const String&>(b).value;
    case ObjectType::ARRAY:
        return sameElements(static_cast<const Array&>(a).elements, static_cast<const Array&>(b).elements);
    case ObjectType::TUPLE:
        return sameElements(static_cast<const Tuple&>(a).elements, static_cast<const Tuple&>(b).elements);
    case ObjectType::HASH_MAP:
        {
            const auto& left  = static_cast<const HashMap&>(a).pairs;
            const auto& right = static_cast<const HashMap&>(b).pairs;
            if (left.size() != right.size()) {
                return false;
            }
            for (const auto& [key, value] : left) {
                const auto found = right.find(key);
                if (found == right.end() || !valuesEqual(*value, *found->second, depth + 1)) {
                    return false;
                }
            }
            return true;
        }
    default:
        return false;
    }
}

// 비교문의 '경우'에 맞는지. 클래스를 적으면 그 클래스나 자식의 객체가 맞는다.
inline bool matchesCase(const Object& subject, const Object& value) {
    if (subject.type == ObjectType::INSTANCE && value.type == ObjectType::CLASS_DEF) {
        return static_cast<const Instance&>(subject).isA(static_cast<const ClassDef&>(value).name);
    }
    return valuesEqual(subject, value);
}

// ==와 !=를 쓸 수 있는, 숫자·글자·논리가 아닌 쌍: 같은 종류의 컬렉션이나 인스턴스끼리
inline bool isComparableByEquality(const Object& a, const Object& b) {
    return a.type == b.type
        && (a.type == ObjectType::ARRAY || a.type == ObjectType::TUPLE || a.type == ObjectType::HASH_MAP
            || a.type == ObjectType::INSTANCE);
}

#endif // EQUALITY_H
