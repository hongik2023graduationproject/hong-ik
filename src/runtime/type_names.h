#ifndef TYPE_NAMES_H
#define TYPE_NAMES_H

#include "runtime/object_type.h"
#include "syntax/token_type.h"
#include <string>

// TokenType(한글 키워드) → ObjectType 변환
inline ObjectType tokenTypeToObjectType(TokenType tt) {
    switch (tt) {
    case TokenType::정수: return ObjectType::INTEGER;
    case TokenType::실수: return ObjectType::FLOAT;
    case TokenType::문자: return ObjectType::STRING;
    case TokenType::논리: return ObjectType::BOOLEAN;
    case TokenType::배열: return ObjectType::ARRAY;
    case TokenType::사전: return ObjectType::HASH_MAP;
    case TokenType::함수: return ObjectType::FUNCTION;
    default: return ObjectType::NULL_OBJ; // 클래스 등 알 수 없는 타입
    }
}

// ObjectType → 한글 타입명
inline std::string typeToKorean(ObjectType ot) {
    switch (ot) {
    case ObjectType::INTEGER: return "정수";
    case ObjectType::FLOAT: return "실수";
    case ObjectType::STRING: return "문자";
    case ObjectType::BOOLEAN: return "논리";
    case ObjectType::ARRAY: return "배열";
    case ObjectType::HASH_MAP: return "사전";
    case ObjectType::FUNCTION: return "함수";
    case ObjectType::NULL_OBJ: return "없음";
    case ObjectType::INSTANCE: return "인스턴스";
    case ObjectType::CLASS_DEF: return "클래스";
    case ObjectType::RETURN_VALUE: return "반환값";
    case ObjectType::BUILTIN_FUNCTION: return "내장함수";
    case ObjectType::TUPLE: return "튜플";
    case ObjectType::ITERATOR: return "이터레이터";
    case ObjectType::GENERATOR: return "제너레이터";
    case ObjectType::BREAK_SIGNAL: return "중단";
    case ObjectType::CONTINUE_SIGNAL: return "계속";
    }
    return "알 수 없음";
}

inline constexpr const char* kNotIterableMessage =
    "각각 반복문은 배열, 튜플, 사전, 문자열 또는 제너레이터만 지원합니다.";
inline constexpr const char* kYieldOutsideMessage  = "'생산'은 제너레이터 함수 내에서만 사용할 수 있습니다.";
inline constexpr const char* kConditionMessage     = "조건식의 결과는 논리(참/거짓) 값이어야 합니다.";
inline constexpr const char* kNoConstructorMessage = "생성자가 없는 클래스에는 인자를 넘길 수 없습니다.";
inline constexpr const char* kZeroStepMessage = "반복 간격은 0일 수 없습니다.";

// 선언 타입명(한글) ↔ 값 타입 호환 — 공통 선언 호환 규칙 (런타임 일관성 spec D1).
// Optional/클래스 검사는 호출측에서 처리. 승격 없음 (정수↔실수 불일치).
inline bool declTypeMatches(const std::string& typeName, ObjectType valueType) {
    switch (valueType) {
    case ObjectType::INTEGER: return typeName == "정수";
    case ObjectType::FLOAT: return typeName == "실수";
    case ObjectType::STRING: return typeName == "문자";
    case ObjectType::BOOLEAN: return typeName == "논리";
    case ObjectType::ARRAY: return typeName == "배열";
    case ObjectType::HASH_MAP: return typeName == "사전";
    case ObjectType::TUPLE:
        return typeName == "튜플";
    case ObjectType::FUNCTION:
    case ObjectType::BUILTIN_FUNCTION:
        return typeName == "함수";
    default: return false;
    }
}

#endif // TYPE_NAMES_H
