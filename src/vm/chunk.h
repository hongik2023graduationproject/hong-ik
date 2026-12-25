#ifndef CHUNK_H
#define CHUNK_H

#include "runtime/object.h"
#include "vm/opcode.h"
#include "vm/vm_value.h"
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

struct CompiledClassDef;

struct CompiledFunction : public Object {
    std::vector<uint8_t> code;
    std::vector<std::shared_ptr<Object>> constants;
    std::vector<long long> lines;   // lines[i] = 소스 줄 번호 for code[i]
    long long currentLine = 0; // 컴파일 중인 문장·식의 줄. 줄을 0으로 넘긴 명령에 붙인다

    std::string name;
    std::vector<std::string> localNames; // 이 함수와 바깥 함수의 지역 변수. 잘못 적은 이름을 짐작할 때 쓴다
    std::string source; // 가져온 파일의 이름. 실행한 파일이면 빈 문자열
    int arity = 0;
    int localCount = 0;
    int defaultCount = 0;
    std::vector<std::shared_ptr<Object>>
        defaultValues; // 리터럴 기본값. 필수 매개변수와 함수 앞머리에서 계산하는 기본값은 nullptr
    bool hasYield = false;

    // 런타임 타입 체크용
    std::vector<ObjectType> paramTypeChecks;    // 매개변수 타입 (NULL_OBJ = 체크 안 함)
    std::vector<std::string> paramTypeNames; // 키워드가 아닌 타입 이름(클래스·튜플). 나머지는 빈 문자열
    std::vector<bool> paramOptionals;           // 매개변수 옵션 여부
    ObjectType returnTypeCheck = ObjectType::NULL_OBJ;  // 반환 타입 (NULL_OBJ = 체크 안 함)
    bool returnTypeOptional = false;
    std::string returnTypeName; // 키워드가 아닌 반환 타입 이름(클래스·튜플). 나머지는 빈 문자열
    std::weak_ptr<CompiledClassDef> ownerClass; // 이 코드가 적힌 클래스 (부모.메서드() 탐색용)

    CompiledFunction() { type = ObjectType::FUNCTION; }

    std::string ToString() override {
        return displayName();
    }

    std::string displayName() const {
        return name.empty() || name.starts_with("<") ? "<함수>" : "<함수 " + name + ">";
    }

    size_t emitByte(uint8_t byte, long long line) {
        code.push_back(byte);
        lines.push_back(line > 0 ? line : currentLine);
        return code.size() - 1;
    }

    size_t emitOp(OpCode op, long long line) {
        return emitByte(static_cast<uint8_t>(op), line);
    }

    void emitUint16(uint16_t operand, long long line) {
        emitByte(static_cast<uint8_t>((operand >> 8) & 0xff), line);
        emitByte(static_cast<uint8_t>(operand & 0xff), line);
    }

    size_t emitOpAndUint16(OpCode op, uint16_t operand, long long line) {
        emitOp(op, line);
        emitUint16(operand, line);
        return code.size() - 3;
    }

    uint16_t addConstant(std::shared_ptr<Object> value) {
        if (constants.size() >= 65535) {
            throw std::runtime_error("상수 개수가 최대치(65535)를 초과했습니다.");
        }
        constants.push_back(std::move(value));
        return static_cast<uint16_t>(constants.size() - 1);
    }

    // 2바이트 피연산자에 들어가는 값인지 확인한다. 넘치면 조용히 잘려 엉뚱한 곳으로 점프하므로 컴파일을 멈춘다.
    static uint16_t checkedOperand(size_t value, const char* message) {
        if (value > 0xffff) {
            throw std::runtime_error(message);
        }
        return static_cast<uint16_t>(value);
    }

    // 점프 명령 emit (placeholder 오프셋)
    size_t emitJump(OpCode op, long long line) {
        emitByte(static_cast<uint8_t>(op), line);
        emitByte(0xff, line); // placeholder
        emitByte(0xff, line);
        return code.size() - 2; // 오프셋 위치 반환
    }

    // 점프 오프셋을 현재 위치로 패치
    void patchJump(size_t offset) {
        size_t jump =
            checkedOperand(code.size() - offset - 2, "조건문이나 반복문의 본문이 너무 깁니다. 함수로 나눠 주세요.");
        code[offset]     = static_cast<uint8_t>((jump >> 8) & 0xff);
        code[offset + 1] = static_cast<uint8_t>(jump & 0xff);
    }

    // 루프 점프 emit (뒤로)
    void emitLoop(size_t loopStart, long long line) {
        emitByte(static_cast<uint8_t>(OpCode::OP_LOOP), line);
        size_t offset = checkedOperand(code.size() - loopStart + 2, "반복문의 본문이 너무 깁니다. 함수로 나눠 주세요.");
        emitByte(static_cast<uint8_t>((offset >> 8) & 0xff), line);
        emitByte(static_cast<uint8_t>(offset & 0xff), line);
    }
};

// 클로저가 잡은 변수. 변수가 살아 있는 동안은 스택 자리를 가리키고(열림), 변수가 사라질 때 값을 옮겨 받는다(닫힘).
// 같은 변수를 잡은 클로저들은 업밸류 하나를 나눠 쓴다.
struct Upvalue {
    size_t stackIndex = 0;
    bool isOpen       = true;
    VMValue closed;
};

// 클로저: 함수 + 캡처된 업밸류
// NOTE: Closure와 CompiledFunction이 동일한 ObjectType::FUNCTION 타입을 사용함.
// 이는 트리워킹 인터프리터의 Function과의 호환성을 위한 의도적 설계임.
struct Closure : public Object {
    std::shared_ptr<CompiledFunction> function;
    std::vector<std::shared_ptr<Upvalue>> upvalues;

    Closure(std::shared_ptr<CompiledFunction> fn) : function(std::move(fn)) {
        type = ObjectType::FUNCTION;
    }
    ~Closure() override {
        for (auto& upvalue : upvalues) {
            if (upvalue && upvalue.use_count() == 1) {
                upvalue->closed.releaseObject();
            }
        }
        ReleaseQueue::drain();
    }
    std::string ToString() override {
        return function->displayName();
    }
};

// VM용 클래스 정의 - 컴파일된 생성자/메서드 포함
struct CompiledClassDef : public ClassDef {
    std::string parentName;
    struct CompiledFieldDefault {
        std::string field;
        std::shared_ptr<CompiledFunction> function; // 기본값을 계산해 필드에 담는다. 기본값이 없으면 nullptr
    };
    std::vector<CompiledFieldDefault> compiledFieldDefaults; // 계산할 순서. 물려받은 필드가 앞에 온다
    std::shared_ptr<CompiledFunction> compiledConstructor;
    std::map<std::string, std::shared_ptr<CompiledFunction>> compiledMethods;

    CompiledClassDef() { type = ObjectType::CLASS_DEF; }

    std::string ToString() override {
        return "클래스 " + name;
    }
};

#endif // CHUNK_H
