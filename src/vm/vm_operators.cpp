// VM: 값 하나를 계산하거나 타입을 확인하는 명령
#include "runtime/case_bound.h"
#include "runtime/checked_int.h"
#include "runtime/error_message.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_match.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"
#include <algorithm>

using namespace std;
using vm_internal::checkedConstant;
using vm_internal::valueMatchesTypeName;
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
        throw RuntimeException(kNotBooleanMessage, currentLine());
    }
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

// 평가된 논리 연산자 피연산자는 논리여야 한다 (런타임 일관성 D4). peek — pop 안 함.
// 단락 평가로 평가되지 않은 피연산자는 검사 대상이 아니다 (evaluator 시맨틱 합치).
void VM::opAssertBool() {
    if (!peek(0).isBool()) {
        throw RuntimeException(kLogicalOperandMessage, currentLine());
    }
}

void VM::opRangeCheck() {
    auto endVal   = pop();
    auto startVal = pop();
    auto subject  = pop();
    bool result   = false;
    for (const auto* bound : {&startVal, &endVal}) {
        if (!bound->isInt() && !bound->isFloat()) {
            throw RuntimeException(caseRangeMessage(vmValueToObjectType(*bound)), currentLine());
        }
    }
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
        if (subject.isInt() || subject.isFloat()) {
            double sv       = toDouble(subject);
            double sv_start = toDouble(startVal);
            double sv_end   = toDouble(endVal);
            result          = (sv >= sv_start && sv <= sv_end);
        }
    }
    push(VMValue::Bool(result));
}

void VM::opBoundCheck() {
    const auto bound   = static_cast<CaseBound>(readByte());
    const auto limit   = pop();
    const auto subject = pop();
    const auto isNumber = [](const VMValue& value) { return value.isInt() || value.isFloat(); };
    const auto number   = [](const VMValue& value) {
        return value.isInt() ? static_cast<double>(value.asInt()) : value.asFloat();
    };
    if (!isNumber(limit)) {
        throw RuntimeException(caseRangeMessage(vmValueToObjectType(limit)), currentLine());
    }
    const bool holds = subject.isInt() && limit.isInt() ? withinBound(bound, subject.asInt(), limit.asInt())
                     : isNumber(subject)                ? withinBound(bound, number(subject), number(limit))
                                                        : false;
    push(VMValue::Bool(holds));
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

// 스택 맨 위의 값이 명령에 적힌 타입 이름에 맞는지 본다. 값은 그대로 둔다 (다음 명령이 변수에 넣는다).
void VM::opDeclCheck() {
    const string* declared = &readName();
    const uint16_t nameIdx = readUint16();
    const auto source      = static_cast<ValueSource>(readByte());
    if (declared->empty()) {
        const auto imported = importedTypes_.find(nameAt(nameIdx));
        if (imported == importedTypes_.end()) {
            return;
        }
        declared = &imported->second;
    }

    const bool optional  = declared->ends_with('?');
    const VMValue& value = peek(0);
    if (value.isNull()) {
        if (!optional) {
            throw RuntimeException(assignment_error::kNull, currentLine());
        }
        return;
    }
    const string typeName = optional ? declared->substr(0, declared->size() - 1) : *declared;
    if (!valueMatchesTypeName(value, typeName)) {
        throw RuntimeException(
            typeMismatchMessage(nameAt(nameIdx), typeName, vmValueToObjectType(value), source), currentLine());
    }
}

void VM::opRangePartCheck() {
    const auto part = static_cast<RangePart>(readByte());
    if (!peek(0).isInt()) {
        throw RuntimeException(rangePartMessage(part, vmValueToObjectType(peek(0))), currentLine());
    }
}
