// VM: 점프, 반복, 예외 처리 명령
#include "runtime/runtime_exception.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"

using namespace std;

void VM::opJump() {
    uint16_t offset = readUint16();
    currentFrame().ip += offset;
}

void VM::opJumpIfFalse() {
    uint16_t offset = readUint16();
    auto condition  = pop();
    if (!condition.isBool()) {
        throw RuntimeException(kConditionMessage, currentLine());
    }
    if (!condition.asBool()) {
        currentFrame().ip += offset;
    }
}

void VM::opJumpIfPassed() {
    const size_t slot     = currentFrame().slotOffset + readUint16();
    const uint16_t offset = readUint16();
    if (!stack.at(slot).isMissing()) {
        currentFrame().ip += offset;
    }
}

void VM::opLoop() {
    uint16_t offset = readUint16();
    // OP_LOOP는 while/repeat류의 역방향 점프. 매 cycle마다 카운터/타임아웃 검사.
    // 점프한 뒤에는 앞 문장의 줄을 가리키므로 점프하기 전에 검사한다.
    if (limiter) {
        limiter->incrementLoopCounter();
        checkLimits();
    }
    currentFrame().ip -= offset;
}

void VM::opRangeContinues() {
    const size_t slot = currentFrame().slotOffset + readUint16();
    const auto value  = stack.at(slot).asInt();
    const auto end    = stack.at(slot + 1).asInt();
    const auto step   = stack.at(slot + 2).asInt();
    const bool includesEnd = readByte() != 0;
    if (step == 0) {
        throw RuntimeException(kZeroStepMessage, currentLine());
    }
    push(VMValue::Bool((step > 0 ? value < end : value > end) || (includesEnd && value == end)));
}

void VM::opIterInit() {
    auto iterable = pop().toObject();
    if (auto* tuple = dynamic_cast<Tuple*>(iterable.get())) {
        auto elements      = make_shared<Array>();
        elements->elements = tuple->elements;
        iterable           = elements;
    } else if (auto* map = dynamic_cast<HashMap*>(iterable.get())) {
        auto keys = make_shared<Array>();
        for (const auto& [key, value] : map->pairs) {
            keys->elements.push_back(make_shared<String>(key));
        }
        iterable = keys;
    }
    if (!dynamic_cast<Array*>(iterable.get()) && !dynamic_cast<String*>(iterable.get())) {
        throw RuntimeException(kNotIterableMessage, currentLine());
    }
    auto iter      = make_shared<IteratorState>();
    iter->iterable = iterable;
    iter->index    = 0;
    if (auto* str = dynamic_cast<String*>(iterable.get())) {
        iter->codePoints = str->codePoints();
    }
    push(VMValue::Obj(iter));
}

void VM::opIterNext() {
    uint16_t exitOffset = readUint16();
    auto& iterVal       = peek(0);
    if (!iterVal.isObject()) {
        throw RuntimeException("유효하지 않은 이터레이터입니다.", currentLine());
    }
    auto* iter = dynamic_cast<IteratorState*>(iterVal.asObject().get());
    if (!iter) {
        throw RuntimeException("유효하지 않은 이터레이터입니다.", currentLine());
    }

    bool exhausted = false;
    if (auto* arr = dynamic_cast<Array*>(iter->iterable.get())) {
        exhausted = iter->index >= arr->elements.size();
    } else if (auto* str = dynamic_cast<String*>(iter->iterable.get())) {
        exhausted = iter->index >= iter->codePoints.size();
    } else {
        exhausted = true;
    }
    if (exhausted) {
        currentFrame().ip += exitOffset;
    } else if (limiter) {
        // for-each는 OP_LOOP를 거치지 않으므로 여기서 카운터/타임아웃을 직접 검사한다.
        limiter->incrementLoopCounter();
        checkLimits();
    }
}

void VM::opIterValue() {
    auto& iterVal = peek(0);
    if (!iterVal.isObject()) {
        throw RuntimeException("유효하지 않은 이터레이터입니다.", currentLine());
    }
    auto* iter = dynamic_cast<IteratorState*>(iterVal.asObject().get());
    if (!iter) {
        throw RuntimeException("유효하지 않은 이터레이터입니다.", currentLine());
    }

    if (auto* arr = dynamic_cast<Array*>(iter->iterable.get())) {
        if (iter->index >= arr->elements.size()) {
            throw RuntimeException("이터레이터 인덱스가 범위 밖입니다.", currentLine());
        }
        push(VMValue::fromObject(arr->elements[iter->index]));
    } else if (auto* str = dynamic_cast<String*>(iter->iterable.get())) {
        if (iter->index >= iter->codePoints.size()) {
            throw RuntimeException("이터레이터 인덱스가 범위 밖입니다.", currentLine());
        }
        push(VMValue::Obj(make_shared<String>(iter->codePoints[iter->index])));
    } else {
        // 미지원 iterable에서 silent push 누락으로 스택이 영구 disalign되는 것을 막는다.
        throw RuntimeException("지원되지 않는 이터러블 타입입니다.", currentLine());
    }
    iter->index++;
}

void VM::opTryBegin() {
    uint16_t catchOffset = readUint16();
    ExceptionHandler handler;
    handler.catchIp    = currentFrame().ip + catchOffset;
    handler.frameDepth = static_cast<int>(frames.size());
    handler.stackDepth = stack.size();
    exceptionHandlers.push_back(handler);
}

void VM::opTryEnd() {
    if (!exceptionHandlers.empty()) {
        exceptionHandlers.pop_back();
    }
}
