#ifndef OPCODE_H
#define OPCODE_H

#include <cstdint>
#include <string>

enum class OpCode : uint8_t {
    // 상수 및 리터럴
    OP_CONSTANT, // [uint16 index] constants[index]를 스택에 push
    OP_NULL, // Null을 push
    OP_TRUE, // Boolean(true) push
    OP_FALSE, // Boolean(false) push

    // 산술 (이항)
    OP_ADD,
    OP_SUB,
    OP_MUL,
    OP_DIV,
    OP_MOD,
    OP_POW,
    OP_BITWISE_AND,
    OP_BITWISE_OR,

    // 비교
    OP_EQUAL,
    OP_NOT_EQUAL,
    OP_LESS,
    OP_GREATER,
    OP_LESS_EQUAL,
    OP_GREATER_EQUAL,

    // 논리
    OP_AND,
    OP_OR,

    // 단항
    OP_NEGATE,
    OP_NOT,

    // 변수
    OP_GET_LOCAL, // [uint16 slot]
    OP_SET_LOCAL, // [uint16 slot]
    OP_GET_GLOBAL, // [uint16 nameIdx]
    OP_SET_GLOBAL, // [uint16 nameIdx]
    OP_DECLARE_GLOBAL, // [uint16 nameIdx] 이번 실행에서 이미 선언한 이름이면 예외. 가져온 파일의 이름도 본다
    OP_DEFINE_GLOBAL, // [uint16 nameIdx]

    // 제어 흐름
    OP_JUMP, // [uint16 offset]
    OP_JUMP_IF_FALSE, // [uint16 offset]
    OP_JUMP_IF_PASSED, // [uint16 slot] [uint16 offset] 매개변수를 넘겨받았으면 기본값 계산을 건너뛴다
    OP_LOOP, // [uint16 offset] (뒤로 점프)

    // 함수 및 호출
    OP_CALL, // [uint8 argCount] [uint16 nameIdx] 부른 이름은 오류 문장에 쓴다. 이름 없이 불렀으면 빈 문자열
    OP_ADVISE_METHOD, // [uint16 nameIdx] [uint16 adviceIdx] pop 객체. 그 메서드만 있고 부를 함수가 없으면 안내를 낸다
    OP_CALL_WITH_PARTICLES, // [uint8 argCount] [uint16 nameIdx] 조사로 불러도 되는지 확인하고 OP_CALL처럼 부른다
    OP_RETURN,
    OP_CLOSURE, // [uint16 constIdx] [upvalue count * (uint8 isLocal, uint16 index)]
    OP_GET_UPVALUE, // [uint16 slot]
    OP_SET_UPVALUE, // [uint16 slot]
    OP_CLOSE_UPVALUES, // [uint16 slot] slot부터의 지역 변수를 잡은 업밸류에 값을 옮긴다. 스택은 그대로 둔다

    // 자료 구조
    OP_BUILD_ARRAY, // [uint16 count]
    OP_BUILD_HASHMAP, // [uint16 count] (key-value 쌍 수)
    OP_BUILD_TUPLE, // [uint16 count]
    OP_UNPACK, // [uint16 count] 스택 맨 위의 튜플·배열이 원소 count개인지 확인하고 튜플로 바꾼다
    OP_INDEX_GET, // pop index, pop collection
    OP_INDEX_SET, // pop value, pop index, pop collection; set collection[index] = value
    OP_SLICE, // [uint8 flags] flags: bit0=has_start, bit1=has_end

    // 클래스 및 인스턴스
    OP_GET_MEMBER, // [uint16 nameIdx]
    OP_SET_MEMBER, // [uint16 nameIdx] [uint8 ValueSource] pop value, pop instance, push value
    OP_INVOKE, // [uint16 nameIdx] [uint8 argCount]
    OP_POSSESS, // [uint16 nameIdx] [uint16 offset] 맨 위 객체에 그 필드나 메서드가 있으면 값으로 바꾸고 건너뛴다
    OP_INVOKE_PARENT, // [uint16 nameIdx] [uint8 argCount] 메서드를 정의한 클래스의 부모에서 찾는다

    // 예외 처리
    OP_TRY_BEGIN, // [uint16 catchOffset]
    OP_TRY_END,

    // 반복자 (각각)
    OP_ITER_INIT,
    OP_ITER_NEXT, // [uint16 exitOffset]
    OP_ITER_VALUE,

    // 스택
    OP_POP,
    OP_DUP,
    OP_SWAP,
    OP_DUP2, // 위의 두 값을 순서대로 복사 (배열[번호] += 값)

    // 문자열 보간
    OP_INTERPOLATE, // [uint16 segmentCount]

    // 패턴 매칭
    // [uint16 slot] [uint8 끝 값 포함] slot의 변수, 다음 slot의 끝, 그다음 slot의 간격으로 반복을 이어 갈지 push
    OP_RANGE_CONTINUES,
    OP_CASE_EQUAL, // pop value, pop subject → push bool. OP_EQUAL과 달리 종류가 다르면 오류 없이 false
    OP_RANGE_CHECK, // pop end, pop start, pop subject → push bool (start <= subject <= end)
    OP_BOUND_CHECK, // [uint8 CaseBound] pop limit, pop subject → push bool (경우 5 이상)
    OP_TYPE_CHECK, // [uint16 typeIdx] pop subject → push bool (subject의 타입이 typeIdx와 일치)
    OP_DECL_CHECK, // [uint16 typeIdx] [uint16 nameIdx] [uint8 ValueSource] peek 값이 선언 타입에 맞는지. 타입이 빈
    // 문자열이면 가져온 파일의 전역 변수라서 실행할 때 타입을 찾는다
    OP_RANGE_PART_CHECK, // [uint8 RangePart] peek 값이 정수인지
    OP_ASSERT_BOOL, // peek 값이 논리가 아니면 예외 — &&/|| 피연산자 검사 (런타임 일관성 D4)

    OP_IMPORT, // [uint16 nameIdx] 파일을 가져와 실행하고 그 결과(이미 가져왔으면 없음)를 push

    OP_YIELD, // pop value, add to frame's yield buffer

    // 융합 명령 (vm/peephole.cpp 산출 — 컴파일러가 직접 emit하지 않는다)
    OP_SET_LOCAL_POP, // [uint16 slot] SET_LOCAL 후 즉시 POP
    OP_SET_GLOBAL_POP, // [uint16 nameIdx]
    OP_SET_UPVALUE_POP, // [uint16 slot]
    OP_SET_MEMBER_POP, // [uint16 nameIdx] [uint8 ValueSource]
};

#endif // OPCODE_H
