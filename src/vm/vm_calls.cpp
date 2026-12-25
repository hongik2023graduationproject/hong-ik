// VM: 호출과 반환
#include "runtime/error_message.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_match.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"

using namespace std;
using vm_internal::valueMatchesTypeName;
using vm_internal::vmValueToObjectType;

void VM::opCall() {
    checkLimits();
    const uint8_t argCount = readByte();
    call(argCount, readName());
}

void VM::opCallWithParticles() {
    checkLimits();
    const uint8_t argCount = readByte();
    const string& name     = readName();
    auto& callee           = peek(argCount);
    if (callee.isObject()) {
        if (auto* builtin = dynamic_cast<Builtin*>(callee.asObject().get())) {
            if (const string error = builtin->particleCallError(*peek(argCount - 1).toObject()); !error.empty()) {
                throw RuntimeException(error, currentLine());
            }
        }
    }
    call(argCount, name);
}

// 통장을 비우기: 부를 함수는 없고 앞말이 그 메서드를 가진 객체면, 이름을 찾지 못했다는 오류보다 먼저 알린다.
void VM::opAdviseMethod() {
    const string name   = readName();
    const string advice = readName();
    const auto owner    = pop();
    auto* instance      = owner.isObject() ? dynamic_cast<Instance*>(owner.asObject().get()) : nullptr;
    auto* classDef      = instance ? dynamic_cast<CompiledClassDef*>(instance->classDef.get()) : nullptr;
    if (classDef && classDef->compiledMethods.contains(name) && !globals.contains(name)) {
        throw RuntimeException(advice, currentLine());
    }
}

// 스택의 [부를 값, 인자…]로 호출을 시작한다. name은 부를 수 없는 값일 때 오류 문장에 쓴다.
void VM::call(uint8_t argCount, const string& name) {
    auto& callee = peek(argCount);
    if (callee.isObject()) {
        auto calleeObject = callee.asObject();
        if (auto* builtin = dynamic_cast<Builtin*>(calleeObject.get())) {
            callBuiltin(builtin, argCount);
            return;
        }
        if (auto* closure = dynamic_cast<Closure*>(calleeObject.get())) {
            callFunction(closure->function.get(), argCount, closure);
            return;
        }
        if (auto* function = dynamic_cast<CompiledFunction*>(calleeObject.get())) {
            callFunction(function, argCount, nullptr);
            return;
        }
        if (auto* classDef = dynamic_cast<CompiledClassDef*>(calleeObject.get())) {
            instantiateClass(classDef, calleeObject, argCount);
            return;
        }
    }
    throw RuntimeException(notCallableMessage(name, vmValueToObjectType(callee)), currentLine());
}

void VM::callBuiltin(Builtin* builtin, uint8_t argCount) {
    // '길이' fast path: 인자 vector·결과 Integer 할당·std::function 디스패치 생략 (spec D3)
    if (argCount == 1 && builtin == lengthBuiltin_.get()) {
        long long len;
        if (tryLengthOf(peek(0), len)) {
            stack.resize(stack.size() - 2); // 인자 + callee 제거
            push(VMValue::Int(len));
            return;
        }
    }
    // 제네릭 경로: 버퍼 재사용 (const& 시그니처라 호출 복사 없음, spec D2)
    builtinArgs_.clear();
    for (int i = 0; i < argCount; i++) {
        builtinArgs_.push_back(peek(argCount - 1 - i).toObject());
    }
    stack.resize(stack.size() - argCount - 1); // 인자들 + callee 제거
    auto result = runBuiltin(builtin);
    // builtin은 void 의미를 Null 객체로 반환한다 (nullptr 반환 안 함). fromObject가 NULL_OBJ를
    // VMValue::Null()로 정규화.
    push(VMValue::fromObject(result));
}

shared_ptr<Object> VM::runBuiltin(Builtin* builtin) {
    if (auto* higherOrder = dynamic_cast<HigherOrderBuiltin*>(builtin)) {
        return runHigherOrder(higherOrder->kind, builtinArgs_);
    }
    if (builtin == sortBuiltin_.get() && builtinArgs_.size() == 2) {
        return runHigherOrder(HigherOrderBuiltin::Kind::SortBy, builtinArgs_);
    }
    return builtin->function(builtinArgs_);
}

shared_ptr<Object> HigherOrderBuiltin::function(const vector<shared_ptr<Object>>&) {
    throw RuntimeException("고차 함수는 VM이 직접 실행합니다.", 0);
}

shared_ptr<Object> VM::runHigherOrder(HigherOrderBuiltin::Kind kind, vector<shared_ptr<Object>> args) {
    using Kind         = HigherOrderBuiltin::Kind;
    const string name  = kind == Kind::Map    ? "매핑"
                       : kind == Kind::Filter ? "걸러내기"
                       : kind == Kind::Reduce ? "줄이기"
                                              : "정렬";
    const size_t arity = kind == Kind::Reduce ? 3 : 2;
    if (args.size() != arity) {
        throw RuntimeException(name + " 함수는 인자를 " + to_string(arity) + "개 받습니다 (배열, 함수"
                                   + (kind == Kind::Reduce ? ", 초기값)." : ")."),
            currentLine());
    }
    auto* array = dynamic_cast<Array*>(args[0].get());
    if (!array) {
        throw RuntimeException(name + " 함수의 첫 번째 인자는 배열이어야 합니다.", currentLine());
    }

    // 콜백이 원본 배열을 바꿔도 안전하도록 원소를 복사해 돈다.
    const auto elements = array->elements;
    if (kind == Kind::Reduce) {
        auto accumulator = args[2];
        for (const auto& element : elements) {
            accumulator = callValue(args[1], {accumulator, element}).toObject();
        }
        return accumulator;
    }

    auto result = make_shared<Array>();
    for (const auto& element : elements) {
        VMValue value = callValue(args[1], {element});
        if (kind == Kind::Map || kind == Kind::SortBy) {
            result->elements.push_back(value.toObject());
            continue;
        }
        if (!value.isBool()) {
            throw RuntimeException("걸러내기 함수의 조건은 논리 값을 돌려줘야 합니다.", currentLine());
        }
        if (value.asBool()) {
            result->elements.push_back(element);
        }
    }
    return kind == Kind::SortBy ? sortedByKeys(elements, result->elements) : result;
}

VM::NestedRun::NestedRun(VM& vm) : count(vm.nestedRuns_) {
    if (count >= NESTED_RUNS_MAX) {
        throw RuntimeException(kTooManyCallsMessage, vm.currentLine());
    }
    count++;
}

VM::NestedRun::~NestedRun() {
    count--;
}

VMValue VM::callValue(const shared_ptr<Object>& callee, const vector<shared_ptr<Object>>& args) {
    checkLimits();
    const NestedRun nested(*this);

    const size_t depth = frames.size();
    push(VMValue::fromObject(callee));
    for (const auto& arg : args) {
        push(VMValue::fromObject(arg));
    }
    call(static_cast<uint8_t>(args.size()));
    if (frames.size() > depth) {
        run(depth);
    }
    return pop();
}

void VM::callFunction(CompiledFunction* fn, uint8_t argCount, Closure* closure) {
    fillDefaults(fn, argCount, functionLabel(fn->name));
    checkArgumentTypes(fn, "함수");
    CallFrame newFrame;
    newFrame.function    = fn;
    newFrame.ip          = 0;
    newFrame.slotOffset  = stack.size() - fn->arity;
    newFrame.closure     = closure;
    newFrame.isGenerator = fn->hasYield;
    pushFrame(std::move(newFrame));
}

void VM::checkArgumentTypes(CompiledFunction* fn, const char* callee, const string* method) {
    for (size_t i = 0; i < fn->paramTypeChecks.size(); i++) {
        const ObjectType expected = fn->paramTypeChecks[i];
        const string& typeName    = fn->paramTypeNames[i];
        if (expected == ObjectType::NULL_OBJ && typeName.empty()) {
            continue;
        }
        const auto& arg = stack[stack.size() - fn->arity + i];
        if (arg.isMissing()) {
            continue; // 기본값을 계산한 뒤 함수 앞머리에서 검사한다
        }
        const ObjectType argType = vmValueToObjectType(arg);
        const bool matches =
            argType == ObjectType::NULL_OBJ ? fn->paramOptionals[i]
            : typeName.empty()
                ? argType == expected || (expected == ObjectType::FUNCTION && argType == ObjectType::BUILTIN_FUNCTION)
                : valueMatchesTypeName(arg, typeName);
        if (!matches) {
            throw RuntimeException(argumentTypeMessage(method ? callee + (" '" + *method + "'") : callee, i + 1,
                                       typeName.empty() ? typeToKorean(expected) : typeName, argType),
                currentLine());
        }
    }
}

void VM::pushFrame(CallFrame frame) {
    if (frames.size() >= FRAMES_MAX) {
        throw RuntimeException(kTooManyCallsMessage, currentLine());
    }
    frames.push_back(std::move(frame));
}

std::optional<std::shared_ptr<Object>> VM::opReturn() {
    auto result = pop();
    // 반환 타입 체크 (제너레이터 함수는 제외)
    const auto& fn     = *currentFrame().function;
    const bool hasType = fn.returnTypeCheck != ObjectType::NULL_OBJ || !fn.returnTypeName.empty();
    if (hasType && !currentFrame().isGenerator) {
        const ObjectType resultType = vmValueToObjectType(result);
        const bool matches          = resultType == ObjectType::NULL_OBJ ? fn.returnTypeOptional
                                    : fn.returnTypeName.empty() ? resultType == fn.returnTypeCheck
                                                                      || (fn.returnTypeCheck == ObjectType::FUNCTION
                                                                          && resultType == ObjectType::BUILTIN_FUNCTION)
                                                                : valueMatchesTypeName(result, fn.returnTypeName);
        if (!matches) {
            // 잘못 돌려준 것은 부른 쪽의 오류다. 이 함수 안의 '실패'가 가로채지 않게 한다.
            while (
                !exceptionHandlers.empty() && exceptionHandlers.back().frameDepth >= static_cast<int>(frames.size())) {
                exceptionHandlers.pop_back();
            }
            const string declared = fn.returnTypeName.empty() ? typeToKorean(fn.returnTypeCheck) : fn.returnTypeName;
            throw RuntimeException(returnTypeMessage(fn.name, declared, resultType), currentLine());
        }
    }
    size_t slotOffset = currentFrame().slotOffset;
    bool hasCallee    = currentFrame().hasCallee;
    bool wasGenerator = currentFrame().isGenerator;
    auto yieldValues  = std::move(currentFrame().yieldBuffer);
    frames.pop_back();

    // 시도 블록 안에서 리턴하면 OP_TRY_END를 지나지 않으므로, 끝난 프레임이 등록한 핸들러를 여기서 버린다.
    // 남겨 두면 이후 다른 프레임의 예외가 사라진 프레임의 catchIp로 점프한다.
    while (!exceptionHandlers.empty() && exceptionHandlers.back().frameDepth > static_cast<int>(frames.size())) {
        exceptionHandlers.pop_back();
    }

    // 현재 프레임의 로컬 스택 정리
    closeUpvaluesFrom(slotOffset);
    while (stack.size() > slotOffset) {
        stack.pop_back();
    }

    if (frames.empty()) {
        if (wasGenerator) {
            auto arr = make_shared<Array>();
            for (auto& yv : yieldValues) {
                arr->elements.push_back(yv.toObject());
            }
            return std::shared_ptr<Object>(arr);
        }
        return result.toObject();
    }

    // OP_CALL로 호출된 경우 callee가 slotOffset-1에 있으므로 제거
    if (hasCallee && !stack.empty() && stack.size() > currentFrame().slotOffset) {
        stack.pop_back(); // callee 제거
    }

    if (wasGenerator) {
        auto arr = make_shared<Array>();
        for (auto& yv : yieldValues) {
            arr->elements.push_back(yv.toObject());
        }
        push(VMValue::Obj(arr));
    } else {
        push(result);
    }
    return std::nullopt;
}

void VM::opYield() {
    auto value = pop();
    currentFrame().yieldBuffer.push_back(value);
}
