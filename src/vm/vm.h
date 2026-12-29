#ifndef VM_H
#define VM_H

#include "runtime/built_in.h"
#include "runtime/execution_limiter.h"
#include "runtime/io_interface.h"
#include "runtime/object.h"
#include "vm/chunk.h"
#include "vm/opcode.h"
#include "vm/vm_value.h"
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// VM 호출 프레임
struct CallFrame {
    CompiledFunction* function;
    size_t ip; // 명령 포인터
    size_t slotOffset; // 스택 내 로컬 시작 위치
    bool hasCallee   = true; // OP_CALL은 true, OP_INVOKE는 false
    Closure* closure = nullptr; // 클로저인 경우 업밸류 접근용
    bool isGenerator = false;
    std::vector<VMValue> yieldBuffer;
};

// 예외 핸들러
struct ExceptionHandler {
    size_t catchIp;
    int frameDepth;
    size_t stackDepth;
};

// 이터레이터 상태
struct IteratorState : public Object {
    std::shared_ptr<Object> iterable;
    size_t index = 0;
    std::vector<std::string> codePoints; // UTF-8 code points for string iteration

    IteratorState() {
        type = ObjectType::ITERATOR;
    }
    std::string ToString() override {
        return "<이터레이터>";
    }
};

// 매핑·걸러내기·줄이기. 인자로 받은 함수를 VM이 다시 불러야 하므로 다른 내장 함수와 달리 VM이 직접 실행한다.
struct HigherOrderBuiltin final : public Builtin {
    enum class Kind { Map, Filter, Reduce, SortBy };
    Kind kind;

    explicit HigherOrderBuiltin(Kind kind) : kind(kind) {}
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>&) override;
};

class VM {
public:
    // ioCtx와 limiter 둘 다 옵션이며 nullptr이면 각각 기본 stdio / 제한 없음.
    // 인자 순서는 Evaluator(IOContext*, ExecutionLimiter*)와 동일하다.
    explicit VM(IOContext* ioCtx = nullptr, ExecutionLimiter* limiter = nullptr);
    ~VM();
    VM(const VM&)            = delete;
    VM& operator=(const VM&) = delete;

    std::shared_ptr<Object> Execute(std::shared_ptr<CompiledFunction> topLevel);

private:
    static constexpr size_t STACK_MAX    = 65536;
    static constexpr size_t FRAMES_MAX   = 1000;
    static constexpr int NESTED_RUNS_MAX = 200; // 고차 함수의 콜백은 C++ 스택을 쓴다

    std::shared_ptr<CompiledFunction> topLevelFn; // 소유권 유지
    std::vector<VMValue> stack;
    std::vector<CallFrame> frames;
    std::unordered_map<std::string, VMValue> globals;
    std::unordered_set<std::string>
        declaredGlobals_; // 이번 Execute에서 선언한 이름. REPL은 입력마다 다시 선언할 수 있다
    std::unordered_map<std::string, std::shared_ptr<Builtin>> builtins;
    // 빌트인 경계 최적화 (spec D2·D3)
    std::shared_ptr<Builtin> sortBuiltin_; // 기준 함수를 받은 '정렬'은 고차 함수로 실행한다
    std::shared_ptr<Builtin> lengthBuiltin_; // '길이' fast path 식별용 (identity 비교)
    std::vector<std::shared_ptr<Object>>
        builtinArgs_; // 빌트인 인자 버퍼 재사용. VM에 다시 들어오는 고차 함수는 복사해서 쓴다
    bool tryLengthOf(const VMValue& arg, long long& out);
    std::vector<ExceptionHandler> exceptionHandlers;
    std::set<std::string> importedFiles;
    std::unordered_map<std::string, std::string> importedTypes_; // 가져온 파일이 선언한 전역 변수의 타입
    std::vector<std::shared_ptr<CompiledFunction>> importedModules; // keep compiled imports alive
    IOContext* ioCtx          = nullptr;
    ExecutionLimiter* limiter = nullptr;

    int nestedRuns_ = 0;
    std::vector<std::shared_ptr<Upvalue>> openUpvalues_; // stackIndex 오름차순
    // 자기 자신을 부르는 안쪽 함수는 클로저와 업밸류가 서로를 잡아 참조 카운트로 풀리지 않는다. 닫힌 업밸류를
    // 기억해 두었다가 소멸자에서 비운다 (평가기의 capturedEnvs와 같은 방식).
    std::vector<std::weak_ptr<Upvalue>> closedUpvalues_;
    size_t closedUpvaluesPruneAt_ = 64;

    // 실행 루프. 프레임 수가 stopDepth로 돌아오면 반환값을 스택에 둔 채 멈춘다 (0이면 프로그램 끝까지).
    std::shared_ptr<Object> run(size_t stopDepth = 0);
    // 내장 함수나 기본값 계산이 사용자 함수를 부르는 길
    VMValue callValue(const std::shared_ptr<Object>& callee, const std::vector<std::shared_ptr<Object>>& args);

    // 실행 제한 검사 (limiter가 null이면 no-op)
    void checkLimits();

    // C++ 스택을 쓰며 다시 들어온 실행이 한도를 넘지 않는지 센다.
    class NestedRun {
    public:
        explicit NestedRun(VM& vm);
        ~NestedRun();
        NestedRun(const NestedRun&)            = delete;
        NestedRun& operator=(const NestedRun&) = delete;

    private:
        int& count;
    };

    // 스택 연산
    void push(VMValue value);
    VMValue pop();
    VMValue& peek(int distance = 0);

    // 명령 읽기
    uint8_t readByte();
    uint16_t readUint16();
    const std::string& nameAt(uint16_t index);
    const std::string& readName();
    CallFrame& currentFrame();

    // 이항 연산
    VMValue binaryOp(OpCode op, const VMValue& left, const VMValue& right, long long line);

    // 기본 매개변수 채우기
    void fillDefaults(CompiledFunction* fn, int argCount, const std::string& callee);

    // 에러
    long long currentLine();
    void unwindTo(const ExceptionHandler& handler, const std::string& message);

    // 연산과 타입 확인 (vm_operators.cpp)
    void opNegate();
    void opNot();
    void opInterpolate();
    void opAssertBool();
    void opRangeCheck();
    void opBoundCheck();
    void opTypeCheck();
    void opDeclCheck();
    void opRangePartCheck();

    // 점프, 반복, 예외 처리 (vm_control.cpp)
    void opJump();
    void opJumpIfFalse();
    void opJumpIfPassed();
    void opLoop();
    void opRangeContinues();
    void opIterInit();
    void opIterNext();
    void opIterValue();
    void opTryBegin();
    void opTryEnd();

    // 변수와 가져오기 (vm_variables.cpp)
    void opGetGlobal();
    std::vector<std::string> variableNames();
    std::vector<std::string> knownNames();
    bool isDeclaredFunction(const std::string& name) const;
    void opSetGlobal();
    void opDeclareGlobal();
    void opDefineGlobal();
    void opClosure();
    std::shared_ptr<Upvalue> captureUpvalue(size_t stackIndex);
    void closeUpvaluesFrom(size_t stackIndex);
    void opGetUpvalue();
    void opSetUpvalue();
    void opImport();

    // 호출과 반환 (vm_calls.cpp)
    void opCall();
    void opAdviseMethod();
    void opCallWithParticles();
    void call(uint8_t argCount, const std::string& name = "");
    void callBuiltin(Builtin* builtin, uint8_t argCount);
    std::shared_ptr<Object> runBuiltin(Builtin* builtin);
    std::shared_ptr<Object> runHigherOrder(HigherOrderBuiltin::Kind kind, std::vector<std::shared_ptr<Object>> args);
    void callFunction(CompiledFunction* fn, uint8_t argCount, Closure* closure);
    // method: 메서드를 부를 때만 그 이름
    void checkArgumentTypes(CompiledFunction* fn, const char* callee, const std::string* method = nullptr);
    void pushFrame(CallFrame frame);
    std::optional<std::shared_ptr<Object>> opReturn();
    void opYield();

    // 클래스와 인스턴스 (vm_classes.cpp)
    void linkParentClass(CompiledClassDef& classDef);
    void fillFieldDefaults(const CompiledClassDef& classDef, const std::shared_ptr<Instance>& instance);
    void instantiateClass(CompiledClassDef* classDef, const std::shared_ptr<Object>& classObject, uint8_t argCount);
    void opGetMember();
    void opSetMember();
    void opInvoke();
    void opPossess();
    void callMethod(const CompiledClassDef* classDef, const std::string& name, uint8_t argCount);
    void opInvokeParent();

    // 배열, 사전, 튜플 (vm_collections.cpp)
    void opBuildArray();
    void opBuildHashMap();
    void opBuildTuple();
    void opUnpack();
    void opIndexGet();
    void opIndexSet();
    void opSlice();
};

#endif // VM_H
