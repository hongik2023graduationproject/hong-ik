// VM: 클래스 연결, 인스턴스 만들기, 필드와 메서드
#include "common/josa.h"
#include "runtime/environment.h"
#include "runtime/error_message.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_match.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"
#include <algorithm>
#include <utility>

using namespace std;
using vm_internal::checkedConstant;
using vm_internal::valueMatchesTypeName;
using vm_internal::vmValueToObjectType;

namespace {
    // 같은 이름의 필드는 부모의 자리에 두고 타입과 기본값만 자식 것으로 바꾼다.
    void inheritFields(CompiledClassDef& child, const CompiledClassDef& parent) {
        auto names = parent.fieldNames;
        auto types = parent.fieldTypes;
        for (size_t i = 0; i < child.fieldNames.size(); i++) {
            const auto inherited = std::find(names.begin(), names.end(), child.fieldNames[i]);
            if (inherited != names.end()) {
                types[static_cast<size_t>(inherited - names.begin())] = child.fieldTypes[i];
            } else {
                names.push_back(child.fieldNames[i]);
                types.push_back(child.fieldTypes[i]);
            }
        }
        child.fieldNames = std::move(names);
        child.fieldTypes = std::move(types);

        auto defaults = parent.compiledFieldDefaults;
        for (auto& own : child.compiledFieldDefaults) {
            const auto inherited =
                std::ranges::find(defaults, own.field, &CompiledClassDef::CompiledFieldDefault::field);
            if (inherited != defaults.end()) {
                *inherited = std::move(own);
            } else {
                defaults.push_back(std::move(own));
            }
        }
        child.compiledFieldDefaults = std::move(defaults);
        child.declaredFields.insert(parent.declaredFields.begin(), parent.declaredFields.end());
    }

    void inheritMethods(CompiledClassDef& child, const CompiledClassDef& parent) {
        if (!child.compiledConstructor) {
            child.compiledConstructor = parent.compiledConstructor;
        }
        child.compiledMethods.insert(parent.compiledMethods.begin(), parent.compiledMethods.end());
    }
} // namespace

void VM::linkParentClass(CompiledClassDef& classDef) {
    const string& name = classDef.parentName;
    if (name.empty()) {
        return;
    }
    const auto found = globals.find(name);
    if (found == globals.end()) {
        throw RuntimeException(unknownParentMessage(name), currentLine());
    }
    auto parent = dynamic_pointer_cast<CompiledClassDef>(found->second.isObject() ? found->second.asObject() : nullptr);
    if (!parent) {
        throw RuntimeException(withJosa("'" + name + "'", "은", "는") + " 클래스가 아닙니다.", currentLine());
    }
    if (classDef.parent) {
        return; // 이미 이어 둔 클래스를 다시 정의할 때
    }

    classDef.parent = parent;
    inheritFields(classDef, *parent);
    inheritMethods(classDef, *parent);
}

void VM::fillFieldDefaults(const CompiledClassDef& classDef, const std::shared_ptr<Instance>& instance) {
    if (std::ranges::all_of(classDef.compiledFieldDefaults, [](const auto& field) { return !field.function; })) {
        return;
    }
    const NestedRun nested(*this);
    const size_t depth = frames.size();
    for (const auto& fieldDefault : classDef.compiledFieldDefaults) {
        if (!fieldDefault.function) {
            continue;
        }
        push(VMValue::Obj(instance));
        CallFrame frame;
        frame.function   = fieldDefault.function.get();
        frame.ip         = 0;
        frame.slotOffset = stack.size() - 1;
        frame.hasCallee  = false;
        pushFrame(std::move(frame));
        run(depth);
        pop();
    }
}

void VM::instantiateClass(CompiledClassDef* classDef, const std::shared_ptr<Object>& classObject, uint8_t argCount) {
    auto instance      = make_shared<Instance>();
    instance->classDef = dynamic_pointer_cast<ClassDef>(classObject);
    instance->fields   = make_shared<Environment>();
    for (auto& fieldName : classDef->fieldNames) {
        instance->fields->Set(fieldName, make_shared<Null>());
    }
    fillFieldDefaults(*classDef, instance);

    if (classDef->compiledConstructor) {
        auto* ctorFn = classDef->compiledConstructor.get();
        fillDefaults(ctorFn, argCount, "'" + classDef->name + "' 생성자");
        checkArgumentTypes(ctorFn, "생성자");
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
    throw RuntimeException(
        noMemberMessage(*obj.toObject(), memberName->value, /*called=*/false, isDeclaredFunction(memberName->value)),
        currentLine());
}

void VM::opSetMember() {
    auto& frame       = currentFrame();
    uint16_t nameIdx  = readUint16();
    auto* memberName  = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    const auto source = static_cast<ValueSource>(readByte());
    auto value        = pop();
    auto target       = pop();
    auto* instance    = target.isObject() ? dynamic_cast<Instance*>(target.asObject().get()) : nullptr;
    if (instance) {
        const auto& declared = instance->classDef->declaredFields;
        if (auto field = declared.find(memberName->value); field != declared.end()) {
            if (value.isNull() && !field->second.optional) {
                throw RuntimeException(assignment_error::kNull, currentLine());
            }
            if (!value.isNull() && !valueMatchesTypeName(value, field->second.typeName)) {
                throw RuntimeException(
                    typeMismatchMessage(memberName->value, field->second.typeName, vmValueToObjectType(value), source),
                    currentLine());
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
    throw RuntimeException(
        noMemberMessage(*obj.toObject(), methodName->value, /*called=*/true, isDeclaredFunction(methodName->value)),
        currentLine());
}

void VM::opPossess() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    uint16_t offset  = readUint16();
    const auto& name =
        static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get())->value;
    auto* instance = peek(0).isObject() ? dynamic_cast<Instance*>(peek(0).asObject().get()) : nullptr;
    auto* classDef = instance ? dynamic_cast<CompiledClassDef*>(instance->classDef.get()) : nullptr;
    if (!classDef) {
        // 이름을 찾지 못하면 뒤의 OP_GET_GLOBAL이 오류를 낸다. 사전이면 키를 읽는 법을 알려야 해서 먼저 본다.
        auto* map              = peek(0).isObject() ? dynamic_cast<HashMap*>(peek(0).asObject().get()) : nullptr;
        const bool readsGlobal = static_cast<OpCode>(frame.function->code[frame.ip]) == OpCode::OP_GET_GLOBAL;
        if (map && readsGlobal && !globals.contains(name) && !builtins.contains(name)) {
            throw RuntimeException(dictionaryNameMessage(*map, name, knownNames()), currentLine());
        }
        return;
    }
    if (auto field = instance->fields->Get(name)) {
        frame.ip += offset;
        pop();
        push(VMValue::fromObject(field));
    } else if (classDef->compiledMethods.contains(name)) {
        frame.ip += offset;
        callMethod(classDef, name, 0);
    }
}

void VM::callMethod(const CompiledClassDef* classDef, const string& name, uint8_t argCount) {
    auto it              = classDef->compiledMethods.find(name);
    const bool construct = name == "생성" && classDef->compiledConstructor; // 부모.생성(…)
    if (it == classDef->compiledMethods.end() && !construct) {
        throw RuntimeException("인스턴스에 '" + name + "' 메서드가 존재하지 않습니다.", currentLine());
    }
    checkLimits();
    auto* method = construct ? classDef->compiledConstructor.get() : it->second.get();
    fillDefaults(
        method, static_cast<int>(argCount), construct ? "'" + classDef->name + "' 생성자" : "메서드 '" + name + "'");
    checkArgumentTypes(method, construct ? "생성자" : "메서드", construct ? nullptr : &name);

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
        throw RuntimeException(kNoParentMessage, currentLine());
    }
    callMethod(parent, methodName->value, argCount);
}
