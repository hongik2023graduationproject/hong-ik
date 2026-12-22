// VM — opcode 핸들러 구현 (Phase 2-2 분할: 실행 루프·스택·binaryOp는 vm.cpp 참조)
#include "common/josa.h"
#include "common/utf8.h"
#include "runtime/checked_int.h"
#include "runtime/environment.h"
#include "runtime/name_error.h"
#include "runtime/path_utils.h"
#include "runtime/runtime_exception.h"
#include "runtime/slice_utils.h"
#include "runtime/type_match.h"
#include "syntax/source.h"
#include "vm/compiler.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace std;
using vm_internal::checkedConstant;
using vm_internal::vmValueToObjectType;

void VM::opNegate() {
    auto operand = pop();
    if (operand.isInt()) {
        auto negated = checked_int::neg(operand.asInt());
        if (!negated) {
            throw RuntimeException(checked_int::kOverflowMessage, currentLine());
        }
        push(VMValue::Int(*negated));
    } else if (operand.isFloat()) {
        push(VMValue::Float(-operand.asFloat()));
    } else {
        throw RuntimeException("'-' 전위 연산자가 지원되지 않는 타입입니다.", currentLine());
    }
}

void VM::opNot() {
    auto operand = pop();
    if (operand.isBool()) {
        push(VMValue::Bool(!operand.asBool()));
    } else {
        throw RuntimeException("'!' 전위 연산자가 지원되지 않는 타입입니다.", currentLine());
    }
}

void VM::opGetGlobal() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    // 컴파일러는 이 위치에 항상 String 상수를 넣는다(이 invariant는 우리가 직접 만든다).
    // dynamic_cast 비용은 매 전역 접근마다 발생하므로 static_cast로 줄인다.
    auto* name = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto it    = globals.find(name->value);
    if (it != globals.end()) {
        push(it->second);
        return;
    }
    auto bit = builtins.find(name->value);
    if (bit != builtins.end()) {
        push(VMValue::Obj(bit->second));
        return;
    }
    throw RuntimeException(unknownNameMessage(name->value), currentLine());
}

void VM::opSetGlobal() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* name       = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto it          = globals.find(name->value);
    if (it == globals.end()) {
        throw RuntimeException(assignment_error::kUndeclared + name->value, currentLine());
    }
    if (!importedTypes_.empty()) {
        if (auto type = importedTypes_.find(name->value); type != importedTypes_.end()) {
            checkDeclaredType(type->second, assignment_error::kAssignment);
        }
    }
    it->second = peek(0);
}

void VM::requireParentClass(const string& name) {
    const auto parent = globals.find(name);
    if (parent == globals.end()) {
        throw RuntimeException(unknownParentMessage(name), currentLine());
    }
    if (!parent->second.isObject() || !dynamic_cast<CompiledClassDef*>(parent->second.asObject().get())) {
        throw RuntimeException(withJosa("'" + name + "'", "은", "는") + " 클래스가 아닙니다.", currentLine());
    }
}

void VM::opDefineGlobal() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* name       = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto val         = pop();
    // 상속 해결: CompiledClassDef의 부모 참조 설정
    if (val.isObject()) {
        if (auto* ccd = dynamic_cast<CompiledClassDef*>(val.asObject().get())) {
            if (!ccd->parentName.empty()) {
                requireParentClass(ccd->parentName);
            }
            if (!ccd->parentName.empty() && !ccd->parent) {
                auto parentIt = globals.find(ccd->parentName);
                if (parentIt != globals.end() && parentIt->second.isObject()) {
                    auto parentCcd = dynamic_pointer_cast<CompiledClassDef>(parentIt->second.asObject());
                    if (parentCcd) {
                        ccd->parent = parentCcd;
                        // 부모 필드 병합
                        vector<string> mergedFieldNames            = parentCcd->fieldNames;
                        vector<shared_ptr<Token>> mergedFieldTypes = parentCcd->fieldTypes;
                        for (size_t i = 0; i < ccd->fieldNames.size(); i++) {
                            bool found = false;
                            for (size_t j = 0; j < mergedFieldNames.size(); j++) {
                                if (mergedFieldNames[j] == ccd->fieldNames[i]) {
                                    mergedFieldTypes[j] = ccd->fieldTypes[i];
                                    found               = true;
                                    break;
                                }
                            }
                            if (!found) {
                                mergedFieldNames.push_back(ccd->fieldNames[i]);
                                mergedFieldTypes.push_back(ccd->fieldTypes[i]);
                            }
                        }
                        ccd->fieldNames = mergedFieldNames;
                        ccd->fieldTypes = mergedFieldTypes;
                        ccd->declaredFields.insert(parentCcd->declaredFields.begin(), parentCcd->declaredFields.end());
                        // 부모 생성자 상속 (자식에 없으면)
                        if (!ccd->compiledConstructor && parentCcd->compiledConstructor) {
                            ccd->compiledConstructor = parentCcd->compiledConstructor;
                        }
                        // 부모 메서드 병합
                        for (auto& [mname, mfn] : parentCcd->compiledMethods) {
                            if (ccd->compiledMethods.find(mname) == ccd->compiledMethods.end()) {
                                ccd->compiledMethods[mname] = mfn;
                            }
                        }
                    }
                }
            }
        }
    }
    globals[name->value] = val;
}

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

void VM::opCall() {
    checkLimits();
    call(readByte());
}

// 스택의 [부를 값, 인자…]로 호출을 시작한다.
void VM::call(uint8_t argCount) {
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
    throw RuntimeException(
        "호출할 수 없는 객체입니다: " + typeToKorean(vmValueToObjectType(callee)) + " 타입", currentLine());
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

VMValue VM::callValue(const shared_ptr<Object>& callee, const vector<shared_ptr<Object>>& args) {
    checkLimits();
    if (nestedRuns_ >= NESTED_RUNS_MAX) {
        throw RuntimeException("함수를 넘겨받는 호출이 너무 깊게 중첩되었습니다.", currentLine());
    }
    struct NestedRunGuard {
        int& count;
        explicit NestedRunGuard(int& count) : count(++count) {}
        ~NestedRunGuard() {
            count--;
        }
    } guard(nestedRuns_);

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

void VM::pushFrame(CallFrame frame) {
    if (frames.size() >= FRAMES_MAX) {
        throw RuntimeException("최대 호출 프레임 수(" + to_string(FRAMES_MAX) + ")를 초과했습니다.", currentLine());
    }
    frames.push_back(std::move(frame));
}

void VM::callFunction(CompiledFunction* fn, uint8_t argCount, Closure* closure) {
    fillDefaults(fn, argCount);
    checkArgumentTypes(fn);
    CallFrame newFrame;
    newFrame.function    = fn;
    newFrame.ip          = 0;
    newFrame.slotOffset  = stack.size() - fn->arity;
    newFrame.closure     = closure;
    newFrame.isGenerator = fn->hasYield;
    pushFrame(std::move(newFrame));
}

static bool valueMatchesTypeName(const VMValue& value, const string& typeName) {
    return value.isObject() ? matchesTypeName(*value.asObject(), typeName)
                            : declTypeMatches(typeName, vmValueToObjectType(value));
}

void VM::checkArgumentTypes(CompiledFunction* fn) {
    for (size_t i = 0; i < fn->paramTypeChecks.size(); i++) {
        const ObjectType expected = fn->paramTypeChecks[i];
        const string& typeName    = fn->paramTypeNames[i];
        if (expected == ObjectType::NULL_OBJ && typeName.empty()) {
            continue;
        }
        const auto& arg          = stack[stack.size() - fn->arity + i];
        if (arg.isMissing()) {
            continue; // 기본값을 계산한 뒤 함수 앞머리에서 검사한다
        }
        const ObjectType argType = vmValueToObjectType(arg);
        if (argType == ObjectType::NULL_OBJ) {
            if (fn->paramOptionals[i]) {
                continue;
            }
            throw RuntimeException(
                "함수 인자 타입 오류: " + to_string(i + 1) + "번째 인자 (선택적 타입이 아닌 매개변수에 '없음' 전달)",
                currentLine());
        }
        const bool matches =
            typeName.empty()
                ? argType == expected || (expected == ObjectType::FUNCTION && argType == ObjectType::BUILTIN_FUNCTION)
                : valueMatchesTypeName(arg, typeName);
        if (!matches) {
            throw RuntimeException("함수 인자 타입 오류: " + to_string(i + 1) + "번째 인자 ("
                                       + (typeName.empty() ? typeToKorean(expected) : typeName) + " 필요, "
                                       + typeToKorean(argType) + " 전달)",
                currentLine());
        }
    }
}

void VM::instantiateClass(CompiledClassDef* classDef, const std::shared_ptr<Object>& classObject, uint8_t argCount) {
    auto instance      = make_shared<Instance>();
    instance->classDef = dynamic_pointer_cast<ClassDef>(classObject);
    instance->fields   = make_shared<Environment>();
    for (auto& fieldName : classDef->fieldNames) {
        instance->fields->Set(fieldName, make_shared<Null>());
    }

    if (classDef->compiledConstructor) {
        auto* ctorFn = classDef->compiledConstructor.get();
        fillDefaults(ctorFn, argCount);
        checkArgumentTypes(ctorFn);
        // 스택: [classDef, arg1, arg2, ..., defaults...]
        // 생성자 로컬: [자기(slot0), param1, param2, ...]
        stack[stack.size() - ctorFn->arity - 1] = VMValue::Obj(instance);

        CallFrame ctorFrame;
        ctorFrame.function   = ctorFn;
        ctorFrame.ip         = 0;
        ctorFrame.slotOffset = stack.size() - ctorFn->arity - 1;
        ctorFrame.hasCallee  = false; // 클래스가 있던 자리를 인스턴스가 차지해 slot 0이 되었다
        pushFrame(std::move(ctorFrame));
    } else {
        if (argCount > 0) {
            throw RuntimeException(kNoConstructorMessage, currentLine());
        }
        pop();
        push(VMValue::Obj(instance));
    }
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
            throw RuntimeException(
                "함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다. ("
                    + (fn.returnTypeName.empty() ? typeToKorean(fn.returnTypeCheck) : fn.returnTypeName) + " 필요, "
                    + typeToKorean(resultType) + " 반환)",
                currentLine());
        }
    }
    size_t slotOffset = currentFrame().slotOffset;
    bool hasCallee    = currentFrame().hasCallee;
    bool wasGenerator = currentFrame().isGenerator;
    auto yieldValues  = std::move(currentFrame().yieldBuffer);
    frames.pop_back();

    // 시도 블록 안에서 리턴하면 OP_TRY_END를 지나지 않으므로, 끝난 프레임이 등록한 핸들러를 여기서 버린다.
    // 남겨 두면 이후 다른 프레임의 예외가 사라진 프레임의 catchIp로 점프한다.
    while (!exceptionHandlers.empty()
           && exceptionHandlers.back().frameDepth > static_cast<int>(frames.size())) {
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

void VM::opBuildArray() {
    uint16_t count = readUint16();
    auto array     = make_shared<Array>();
    array->elements.reserve(count);
    for (uint16_t i = 0; i < count; i++) {
        array->elements.push_back(pop().toObject());
    }
    std::reverse(array->elements.begin(), array->elements.end());
    push(VMValue::Obj(array));
}

void VM::opBuildHashMap() {
    uint16_t count = readUint16();
    auto hashmap   = make_shared<HashMap>();
    vector<pair<shared_ptr<Object>, shared_ptr<Object>>> pairs;
    for (uint16_t i = 0; i < count; i++) {
        auto value = pop().toObject();
        auto key   = pop().toObject();
        pairs.emplace_back(std::move(key), std::move(value));
    }
    for (auto it = pairs.rbegin(); it != pairs.rend(); ++it) {
        auto* strKey = dynamic_cast<String*>(it->first.get());
        if (!strKey) {
            throw RuntimeException("사전의 키는 문자열이어야 합니다.", currentLine());
        }
        hashmap->pairs[strKey->value] = it->second;
    }
    push(VMValue::Obj(hashmap));
}

void VM::opBuildTuple() {
    uint16_t count = readUint16();
    auto tuple     = make_shared<Tuple>();
    tuple->elements.reserve(count);
    // 스택은 LIFO이므로 pop 순서가 역순이다. insert(begin(),...)는 O(N²)이므로
    // push_back으로 채운 뒤 한 번에 reverse한다 (opBuildArray와 동일한 패턴).
    for (uint16_t i = 0; i < count; i++) {
        tuple->elements.push_back(pop().toObject());
    }
    std::reverse(tuple->elements.begin(), tuple->elements.end());
    push(VMValue::Obj(tuple));
}

namespace {
    // VMValue 인덱스에서 정수 추출 — INT 태그 직접, OBJECT 태그의 Integer도 수용(방어적; 정상 경로에선 안 나타남)
    bool vmIndexAsInt(const VMValue& v, long long& out) {
        if (v.isInt()) {
            out = v.asInt();
            return true;
        }
        if (v.isObject()) {
            if (auto* i = dynamic_cast<Integer*>(v.asObject().get())) {
                out = i->value;
                return true;
            }
        }
        return false;
    }
} // namespace

void VM::opIndexGet() {
    auto index      = pop();
    auto collection = pop();
    // 스칼라 인덱스의 toObject() 힙 할당 제거 (spec D4) — 태그 직접 검사, 시맨틱·메시지 불변
    Object* colObj = collection.isObject() ? collection.asObject().get() : nullptr;
    if (auto* arr = colObj ? dynamic_cast<Array*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("배열 인덱스는 정수여야 합니다.", currentLine());
        }
        long long actualIdx = idxVal;
        if (actualIdx < 0) {
            actualIdx = static_cast<long long>(arr->elements.size()) + actualIdx;
        }
        if (actualIdx < 0 || actualIdx >= static_cast<long long>(arr->elements.size())) {
            throw RuntimeException("배열의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 배열 크기 "
                                       + to_string(arr->elements.size()),
                currentLine());
        }
        push(VMValue::fromObject(arr->elements[actualIdx]));
    } else if (auto* str = colObj ? dynamic_cast<String*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("문자열 인덱스는 정수여야 합니다.", currentLine());
        }
        const auto& cps     = str->codePoints();
        long long len       = static_cast<long long>(cps.size());
        long long actualIdx = idxVal;
        if (actualIdx < 0) {
            actualIdx = len + actualIdx;
        }
        if (actualIdx < 0 || actualIdx >= len) {
            throw RuntimeException(
                "문자열의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 문자열 길이 " + to_string(len),
                currentLine());
        }
        push(VMValue::Obj(make_shared<String>(cps[actualIdx])));
    } else if (auto* hm = colObj ? dynamic_cast<HashMap*>(colObj) : nullptr) {
        String* key = index.isObject() ? dynamic_cast<String*>(index.asObject().get()) : nullptr;
        if (!key) {
            throw RuntimeException("사전 키는 문자열이어야 합니다.", currentLine());
        }
        auto it = hm->pairs.find(key->value);
        if (it == hm->pairs.end()) {
            throw RuntimeException(missingKeyMessage(key->value), currentLine());
        }
        push(VMValue::fromObject(it->second));
    } else if (auto* tup = colObj ? dynamic_cast<Tuple*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("튜플 인덱스는 정수여야 합니다.", currentLine());
        }
        const auto size           = static_cast<long long>(tup->elements.size());
        const long long actualIdx = idxVal < 0 ? idxVal + size : idxVal;
        if (actualIdx < 0 || actualIdx >= size) {
            throw RuntimeException(
                "튜플의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 튜플 크기 " + to_string(size),
                currentLine());
        }
        push(VMValue::fromObject(tup->elements[actualIdx]));
    } else {
        throw RuntimeException("인덱스 연산이 지원되지 않는 형식입니다.", currentLine());
    }
}

void VM::opIndexSet() {
    auto value      = pop();
    auto index      = pop();
    auto collection = pop();
    Object* colObj  = collection.isObject() ? collection.asObject().get() : nullptr;
    if (auto* arr = colObj ? dynamic_cast<Array*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("배열 인덱스는 정수여야 합니다.", currentLine());
        }
        long long actualIdx = idxVal;
        if (actualIdx < 0) {
            actualIdx += static_cast<long long>(arr->elements.size());
        }
        if (actualIdx < 0 || actualIdx >= static_cast<long long>(arr->elements.size())) {
            throw RuntimeException("배열의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 배열 크기 "
                                       + to_string(arr->elements.size()),
                currentLine());
        }
        arr->elements[actualIdx] = value.toObject(); // 원소 저장은 Object — 후보 ③(별도 사이클) 전까지 유지
    } else if (auto* hm = colObj ? dynamic_cast<HashMap*>(colObj) : nullptr) {
        String* key = index.isObject() ? dynamic_cast<String*>(index.asObject().get()) : nullptr;
        if (!key) {
            throw RuntimeException("사전 키는 문자열이어야 합니다.", currentLine());
        }
        hm->pairs[key->value] = value.toObject();
    } else {
        throw RuntimeException("인덱스 대입이 지원되지 않는 형식입니다.", currentLine());
    }
    push(value);
}

void VM::opSlice() {
    uint8_t flags = readByte();
    bool hasStart = flags & 0x01;
    bool hasEnd   = flags & 0x02;

    shared_ptr<Object> endObj   = hasEnd ? pop().toObject() : nullptr;
    shared_ptr<Object> startObj = hasStart ? pop().toObject() : nullptr;
    auto collectionObj          = pop().toObject();

    long long s = 0, e = 0;
    if (auto* arr = dynamic_cast<Array*>(collectionObj.get())) {
        long long len = static_cast<long long>(arr->elements.size());
        if (const char* err = slice_utils::normalizeSliceBounds(startObj.get(), endObj.get(), len, s, e)) {
            throw RuntimeException(err, currentLine());
        }
        auto result = make_shared<Array>();
        for (long long i = s; i < e; i++) {
            result->elements.push_back(arr->elements[i]);
        }
        push(VMValue::Obj(result));
    } else if (auto* str = dynamic_cast<String*>(collectionObj.get())) {
        long long len = static_cast<long long>(utf8::codePointCount(str->value));
        if (const char* err = slice_utils::normalizeSliceBounds(startObj.get(), endObj.get(), len, s, e)) {
            throw RuntimeException(err, currentLine());
        }
        if (s >= e) {
            push(VMValue::Obj(make_shared<String>("")));
        } else {
            push(VMValue::Obj(make_shared<String>(
                utf8::substringCodePoints(str->value, static_cast<size_t>(s), static_cast<size_t>(e)))));
        }
    } else {
        throw RuntimeException("슬라이스 연산이 지원되지 않는 형식입니다.", currentLine());
    }
}

void VM::opGetMember() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* memberName = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto obj         = pop();
    if (obj.isObject()) {
        if (auto* inst = dynamic_cast<Instance*>(obj.asObject().get())) {
            auto val = inst->fields->Get(memberName->value);
            if (val) {
                push(VMValue::fromObject(val));
                return;
            }
            throw RuntimeException("인스턴스에 '" + memberName->value + "' 필드가 존재하지 않습니다.", currentLine());
        }
    }
    if (long long length = 0; memberName->value == "길이" && tryLengthOf(obj, length)) {
        push(VMValue::Int(length));
        return;
    }
    throw RuntimeException("멤버 접근은 인스턴스에서만 사용할 수 있습니다.", currentLine());
}

void VM::opSetMember() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* memberName = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto value       = pop();
    auto target      = pop();
    auto* instance   = target.isObject() ? dynamic_cast<Instance*>(target.asObject().get()) : nullptr;
    if (instance) {
        const auto& declared = instance->classDef->declaredFields;
        if (auto field = declared.find(memberName->value); field != declared.end()) {
            if (value.isNull() ? !field->second.optional : !valueMatchesTypeName(value, field->second.typeName)) {
                throw RuntimeException(
                    value.isNull() ? assignment_error::kNull : assignment_error::kAssignment, currentLine());
            }
        }
        instance->fields->Set(memberName->value, value.toObject());
        push(std::move(value));
        return;
    }
    throw RuntimeException("멤버 설정은 인스턴스에서만 사용할 수 있습니다.", currentLine());
}

void VM::opInvoke() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    uint8_t argCount = readByte();
    auto* methodName = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto& obj        = peek(argCount);

    // 내장 타입에 대한 메서드 호출 지원
    if (obj.isObject()
        && (dynamic_cast<String*>(obj.asObject().get()) || dynamic_cast<Array*>(obj.asObject().get())
            || dynamic_cast<HashMap*>(obj.asObject().get()) || dynamic_cast<Tuple*>(obj.asObject().get()))) {
        auto bit = builtins.find(methodName->value);
        if (bit != builtins.end()) {
            builtinArgs_.clear();
            builtinArgs_.push_back(peek(argCount).toObject()); // target이 args[0]
            for (int i = 0; i < argCount; i++) {
                builtinArgs_.push_back(peek(argCount - 1 - i).toObject());
            }
            stack.resize(stack.size() - argCount - 1); // 인자들 + target 제거
            auto result = runBuiltin(bit->second.get());
            push(VMValue::fromObject(result));
            return;
        }
    }

    if (obj.isObject()) {
        if (auto* inst = dynamic_cast<Instance*>(obj.asObject().get())) {
            auto* ccd = dynamic_cast<CompiledClassDef*>(inst->classDef.get());
            if (ccd) {
                // 메서드가 없으면 함수를 담은 필드인지 본다: 단추.할일(…)
                if (!ccd->compiledMethods.contains(methodName->value)) {
                    if (auto field = inst->fields->Get(methodName->value);
                        field && field->type != ObjectType::NULL_OBJ) {
                        obj = VMValue::fromObject(field);
                        call(argCount);
                        return;
                    }
                }
                callMethod(ccd, methodName->value, argCount);
                return;
            }
            throw RuntimeException("VM에서 지원하지 않는 클래스 형식입니다.", currentLine());
        }
    }
    throw RuntimeException("메서드 호출은 인스턴스에서만 사용할 수 있습니다.", currentLine());
}

void VM::callMethod(const CompiledClassDef* classDef, const string& name, uint8_t argCount) {
    auto it              = classDef->compiledMethods.find(name);
    const bool construct = name == "생성" && classDef->compiledConstructor; // 부모.생성(…)
    if (it == classDef->compiledMethods.end() && !construct) {
        throw RuntimeException("인스턴스에 '" + name + "' 메서드가 존재하지 않습니다.", currentLine());
    }
    checkLimits();
    auto* method = construct ? classDef->compiledConstructor.get() : it->second.get();
    fillDefaults(method, static_cast<int>(argCount));
    checkArgumentTypes(method);

    CallFrame frame;
    frame.function    = method;
    frame.ip          = 0;
    frame.slotOffset  = stack.size() - method->arity - 1;
    frame.hasCallee   = false;
    frame.isGenerator = method->hasYield;
    pushFrame(std::move(frame));
}

void VM::opInvokeParent() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    uint8_t argCount = readByte();
    auto* methodName = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto owner       = frame.function->ownerClass.lock();
    auto* parent     = owner ? dynamic_cast<CompiledClassDef*>(owner->parent.get()) : nullptr;
    if (!parent) {
        throw RuntimeException("부모 클래스가 없는 클래스에서는 '부모'를 쓸 수 없습니다.", currentLine());
    }
    callMethod(parent, methodName->value, argCount);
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

void VM::opClosure() {
    auto& frame       = currentFrame();
    uint16_t constIdx = readUint16();
    // 컴파일러는 OP_CLOSURE 위치에 항상 CompiledFunction 상수를 둔다.
    auto fn =
        static_pointer_cast<CompiledFunction>(checkedConstant(frame.function->constants, constIdx, currentLine()));
    auto closure = make_shared<Closure>(fn);

    uint8_t upvalueCount = readByte();
    closure->upvalues.resize(upvalueCount);

    for (uint8_t i = 0; i < upvalueCount; i++) {
        uint8_t isLocal = readByte();
        uint16_t index  = readUint16();
        if (isLocal) {
            // enclosing 함수의 로컬 변수를 캡처
            closure->upvalues[i] = captureUpvalue(frame.slotOffset + index);
        } else {
            // enclosing 함수의 업밸류를 체이닝
            if (frame.closure) {
                closure->upvalues[i] = frame.closure->upvalues[index];
            }
        }
    }
    push(VMValue::Obj(closure));
}

shared_ptr<Upvalue> VM::captureUpvalue(size_t stackIndex) {
    auto position = lower_bound(openUpvalues_.begin(), openUpvalues_.end(), stackIndex,
        [](const shared_ptr<Upvalue>& upvalue, size_t index) { return upvalue->stackIndex < index; });
    if (position != openUpvalues_.end() && (*position)->stackIndex == stackIndex) {
        return *position;
    }
    auto upvalue        = make_shared<Upvalue>();
    upvalue->stackIndex = stackIndex;
    openUpvalues_.insert(position, upvalue);
    return upvalue;
}

void VM::closeUpvaluesFrom(size_t stackIndex) {
    while (!openUpvalues_.empty() && openUpvalues_.back()->stackIndex >= stackIndex) {
        auto upvalue = std::move(openUpvalues_.back());
        openUpvalues_.pop_back();
        if (upvalue->stackIndex < stack.size()) {
            upvalue->closed = stack[upvalue->stackIndex];
        }
        upvalue->isOpen = false;
        if (closedUpvalues_.size() >= closedUpvaluesPruneAt_) {
            std::erase_if(closedUpvalues_, [](const weak_ptr<Upvalue>& weak) { return weak.expired(); });
            closedUpvaluesPruneAt_ = std::max<size_t>(64, closedUpvalues_.size() * 2);
        }
        closedUpvalues_.push_back(upvalue);
    }
}

void VM::opGetUpvalue() {
    const auto& upvalue = currentFrame().closure->upvalues.at(readUint16());
    push(upvalue->isOpen ? stack.at(upvalue->stackIndex) : upvalue->closed);
}

void VM::opSetUpvalue() {
    const auto& upvalue = currentFrame().closure->upvalues.at(readUint16());
    (upvalue->isOpen ? stack.at(upvalue->stackIndex) : upvalue->closed) = peek(0);
}

void VM::opJumpIfPassed() {
    const size_t slot     = currentFrame().slotOffset + readUint16();
    const uint16_t offset = readUint16();
    if (!stack.at(slot).isMissing()) {
        currentFrame().ip += offset;
    }
}

void VM::opRangeContinues() {
    const size_t slot = currentFrame().slotOffset + readUint16();
    const auto value  = stack.at(slot).asInt();
    const auto end    = stack.at(slot + 1).asInt();
    const auto step   = stack.at(slot + 2).asInt();
    if (step == 0) {
        throw RuntimeException(kZeroStepMessage, currentLine());
    }
    push(VMValue::Bool(step > 0 ? value < end : value > end));
}

void VM::opRangeCheck() {
    auto endVal   = pop();
    auto startVal = pop();
    auto subject  = pop();
    bool result   = false;
    if (subject.isInt() && startVal.isInt() && endVal.isInt()) {
        auto sv       = subject.asInt();
        auto sv_start = startVal.asInt();
        auto sv_end   = endVal.asInt();
        result        = (sv >= sv_start && sv <= sv_end);
    } else {
        // float/mixed numeric range
        auto toDouble = [](const VMValue& v) -> double {
            if (v.isFloat()) {
                return v.asFloat();
            }
            if (v.isInt()) {
                return static_cast<double>(v.asInt());
            }
            return 0.0;
        };
        if ((subject.isInt() || subject.isFloat()) && (startVal.isInt() || startVal.isFloat())
            && (endVal.isInt() || endVal.isFloat())) {
            double sv       = toDouble(subject);
            double sv_start = toDouble(startVal);
            double sv_end   = toDouble(endVal);
            result          = (sv >= sv_start && sv <= sv_end);
        }
    }
    push(VMValue::Bool(result));
}

void VM::opTypeCheck() {
    uint16_t typeIdx = readUint16();
    auto subject     = pop();
    auto typeNameObj = checkedConstant(currentFrame().function->constants, typeIdx, currentLine());
    string typeName  = typeNameObj->ToString();
    bool result      = false;
    // Map VMValue tag to ObjectType for comparison
    ObjectType subjectType;
    switch (subject.kind()) {
    case ValueTag::INT:
        subjectType = ObjectType::INTEGER;
        break;
    case ValueTag::FLOAT:
        subjectType = ObjectType::FLOAT;
        break;
    case ValueTag::BOOL:
        subjectType = ObjectType::BOOLEAN;
        break;
    case ValueTag::NULL_V:
    case ValueTag::MISSING:
        subjectType = ObjectType::NULL_OBJ;
        break;
    case ValueTag::OBJECT:
        subjectType = subject.asObject()->type;
        break;
    }
    static const unordered_map<string, ObjectType> typeMap = {
        {"\xEC\xA0\x95\xEC\x88\x98", ObjectType::INTEGER}, // 정수
        {"\xEC\x8B\xA4\xEC\x88\x98", ObjectType::FLOAT}, // 실수
        {"\xEB\xAC\xB8\xEC\x9E\x90", ObjectType::STRING}, // 문자
        {"\xEB\x85\xBC\xEB\xA6\xAC", ObjectType::BOOLEAN}, // 논리
        {"\xEB\xB0\xB0\xEC\x97\xB4", ObjectType::ARRAY}, // 배열
        {"\xEC\x82\xAC\xEC\xA0\x84", ObjectType::HASH_MAP}, // 사전
    };
    auto it = typeMap.find(typeName);
    if (it != typeMap.end()) {
        result = (subjectType == it->second);
    }
    push(VMValue::Bool(result));
}

// 평가된 논리 연산자 피연산자는 논리여야 한다 (런타임 일관성 D4). peek — pop 안 함.
// 단락 평가로 평가되지 않은 피연산자는 검사 대상이 아니다 (evaluator 시맨틱 합치).
void VM::opAssertBool() {
    if (!peek(0).isBool()) {
        throw RuntimeException("논리 연산자(&&, ||)의 피연산자는 논리 타입이어야 합니다.", currentLine());
    }
}

// 스택 맨 위의 값이 명령에 적힌 타입 이름에 맞는지 본다. 값은 그대로 둔다 (다음 명령이 변수에 넣는다).
void VM::checkDeclaredType(const char* mismatchMessage) {
    const uint16_t typeIdx = readUint16();
    checkDeclaredType(
        static_cast<String*>(checkedConstant(currentFrame().function->constants, typeIdx, currentLine()).get())->value,
        mismatchMessage);
}

void VM::checkDeclaredType(const string& declared, const char* mismatchMessage) {
    const bool optional  = declared.ends_with('?');
    const VMValue& value = peek(0);
    if (value.isNull()) {
        if (!optional) {
            throw RuntimeException(assignment_error::kNull, currentLine());
        }
        return;
    }
    const bool matches = valueMatchesTypeName(value, optional ? declared.substr(0, declared.size() - 1) : declared);
    if (!matches) {
        throw RuntimeException(mismatchMessage, currentLine());
    }
}

void VM::opImport() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* filename   = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());

    // 경로 탐색 방지 (FileRead/FileWrite와 동일한 정책; 완전한 샌드박스는 아님)
    const string& path = filename->value;
    if (const char* pathError = path_utils::userPathError(path)) {
        throw RuntimeException(pathError, currentLine());
    }

    string source;
    if (ioCtx && ioCtx->fileRead) {
        // 웹처럼 파일을 따로 관리하는 환경에서는 그 환경의 파일을 읽는다.
        if (!importedFiles.insert(path).second) {
            push(VMValue::Null());
            return;
        }
        try {
            source = ioCtx->fileRead(path);
        } catch (const std::exception&) {
            importedFiles.erase(path); // 못 읽은 파일은 다시 시도할 수 있어야 한다
            throw RuntimeException("파일을 열 수 없습니다: " + path, currentLine());
        }
    } else {
        // 같은 파일을 다른 경로로 두 번 가져오지 않도록 정규화한 경로로 기억한다.
        std::error_code ignored;
        const auto canonicalPath = std::filesystem::weakly_canonical(path, ignored);
        const string key         = canonicalPath.empty() ? path : canonicalPath.string();
        if (importedFiles.contains(key)) {
            push(VMValue::Null());
            return;
        }
        ifstream importFile(path);
        if (!importFile.is_open()) {
            throw RuntimeException("파일을 열 수 없습니다: " + path, currentLine());
        }
        importedFiles.insert(key);
        stringstream importBuffer;
        importBuffer << importFile.rdbuf();
        source = importBuffer.str();
    }

    auto parsed = parseSource(source);
    if (!parsed.errors.empty()) {
        throw RuntimeException(
            "가져온 파일 " + path + "에 문법 오류가 있습니다: " + parsed.errors.front(), currentLine());
    }

    Compiler importCompiler(path);
    auto importedFn = importCompiler.Compile(parsed.program);
    for (const auto& [name, typeName] : importCompiler.declaredGlobalTypes()) {
        importedTypes_[name] = typeName;
    }

    // Store ownership
    importedModules.push_back(importedFn);

    // Execute imported code in current VM context
    CallFrame importFrame;
    importFrame.function   = importedFn.get();
    importFrame.ip         = 0;
    importFrame.slotOffset = stack.size();
    importFrame.hasCallee  = false;
    frames.push_back(importFrame);
}

void VM::opYield() {
    auto value = pop();
    currentFrame().yieldBuffer.push_back(value);
}

void VM::opInterpolate() {
    uint16_t count = readUint16();
    vector<VMValue> segments;
    segments.reserve(count);
    // insert(begin(),...) O(N²) → push_back + reverse O(N)
    for (uint16_t i = 0; i < count; i++) {
        segments.push_back(pop());
    }
    std::reverse(segments.begin(), segments.end());
    string result;
    for (auto& seg : segments) {
        result += seg.toString();
    }
    push(VMValue::Obj(make_shared<String>(result)));
}
