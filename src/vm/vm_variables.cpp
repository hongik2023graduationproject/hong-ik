// VM: 전역 변수, 업밸류, 가져오기 명령
#include "runtime/error_message.h"
#include "runtime/import_reader.h"
#include "runtime/path_utils.h"
#include "runtime/runtime_exception.h"
#include "syntax/source.h"
#include "vm/compiler.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace std;
using vm_internal::checkedConstant;
using vm_internal::vmValueToObjectType;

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
    throw RuntimeException(unknownNameMessage(name->value, knownNames()), currentLine());
}

vector<string> VM::variableNames() {
    vector<string> names = currentFrame().function->localNames;
    for (const auto& [name, value] : globals) {
        names.push_back(name);
    }
    return names;
}

vector<string> VM::knownNames() {
    vector<string> names = variableNames();
    for (const auto& [name, builtin] : builtins) {
        names.push_back(name);
    }
    return names;
}

bool VM::isDeclaredFunction(const string& name) const {
    const auto found = globals.find(name);
    return found != globals.end() && vmValueToObjectType(found->second) == ObjectType::FUNCTION;
}

void VM::opSetGlobal() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* name       = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto it          = globals.find(name->value);
    if (it == globals.end()) {
        throw RuntimeException(
            undeclaredAssignmentMessage(name->value, vmValueToObjectType(peek(0)), variableNames()), currentLine());
    }
    it->second = peek(0);
}

void VM::opDeclareGlobal() {
    const string& name = nameAt(readUint16());
    if (declaredGlobals_.contains(name)) {
        throw RuntimeException(assignment_error::kRedeclared + name, currentLine());
    }
}

void VM::opDefineGlobal() {
    auto& frame      = currentFrame();
    uint16_t nameIdx = readUint16();
    auto* name       = static_cast<String*>(checkedConstant(frame.function->constants, nameIdx, currentLine()).get());
    auto val         = pop();
    if (val.isObject()) {
        if (auto* classDef = dynamic_cast<CompiledClassDef*>(val.asObject().get())) {
            linkParentClass(*classDef);
        }
    }
    globals[name->value] = val;
    declaredGlobals_.insert(name->value);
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
        if (!importFile.is_open() || std::filesystem::is_directory(path)) {
            throw RuntimeException("파일을 열 수 없습니다: " + path, currentLine());
        }
        importedFiles.insert(key);
        stringstream importBuffer;
        importBuffer << importFile.rdbuf();
        source = importBuffer.str();
    }

    auto parsed = parseSource(source, importReader(ioCtx));
    if (!parsed.errors.empty()) {
        throw RuntimeException(
            "가져온 파일 " + path + "에 문법 오류가 있습니다: " + parsed.errors.front(), currentLine());
    }

    Compiler importCompiler(path);
    shared_ptr<CompiledFunction> importedFn;
    try {
        importedFn = importCompiler.Compile(parsed.program);
    } catch (RuntimeException& e) {
        e.setSource(path);
        throw;
    }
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
