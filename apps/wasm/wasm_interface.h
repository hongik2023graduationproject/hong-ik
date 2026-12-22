#ifndef WASM_INTERFACE_H
#define WASM_INTERFACE_H

#include "evaluator/evaluator.h"
#include "runtime/execution_limiter.h"
#include "runtime/io_interface.h"
#include "syntax/ast/program.h"
#include "vm/compiler.h"
#include "vm/vm.h"
#include "wasm/highlight.h"
#include "wasm/memory_filesystem.h"
#include <memory>
#include <sstream>
#include <string>

// 웹 환경용 WASM 인터페이스
class WasmInterface {
public:
    WasmInterface();

    // 코드 실행 → JSON 결과 반환
    // { "success": true, "output": "...", "result": "..." }
    // 또는 에러 시:
    // { "success": false, "error": { ... } }
    std::string Execute(
        const std::string& code,
        long long timeoutMs = ExecutionLimiter::DEFAULT_TIMEOUT_MS
    );

    // 신택스 하이라이팅용 토큰 정보 반환 (JSON)
    std::string GetTokens(const std::string& code);

    // '입력'이 한 줄씩 읽을 글. 다음 SetInput이나 Reset까지, 실행할 때마다 처음부터 읽는다.
    void SetInput(const std::string& text);

    // 인터프리터 상태 초기화
    void Reset();

    // 백엔드 선택: "vm" 또는 "evaluator". 알 수 없는 값은 무시.
    // VM은 5–10x 빠르지만, evaluator 경로가 fallback으로 남아 있다.
    void SetBackend(const std::string& name);

    // 현재 백엔드 이름 ("vm" 또는 "evaluator"). 디버깅/JS 측 확인용.
    std::string GetBackend() const;

    // 인메모리 파일시스템 접근
    MemoryFileSystem& GetFileSystem() { return memFs; }

    // 파일시스템 조작 (embind용 래퍼)
    void WriteFile(const std::string& path, const std::string& content);
    std::string ReadFile(const std::string& path);
    bool FileExists(const std::string& path);
    void DeleteFile(const std::string& path);

private:
    std::unique_ptr<Evaluator> evaluator;

    IOContext ioCtx;
    MemoryFileSystem memFs;

    // 출력 캡처 버퍼
    std::string outputBuffer;

    std::string inputText;
    std::istringstream inputLines;

    // 백엔드 선택. VM은 5–10x 빠르고 S1/S4를 거치며 IOContext와 ExecutionLimiter가
    // 완전히 와이어업됐다. evaluator 경로는 SetBackend("evaluator")로 명시할 때만 사용.
    bool useVM = true;

    // I/O 컨텍스트 초기화 (MemoryFileSystem 연동)
    void setupIOContext();

    // 백엔드별 실행 helper. 각각 outputBuffer를 채우고 result를 반환한다.
    std::shared_ptr<Object> executeWithEvaluator(std::shared_ptr<Program> program,
                                                  ExecutionLimiter& limiter);
    std::shared_ptr<Object> executeWithVM(std::shared_ptr<Program> program,
                                           ExecutionLimiter& limiter);
};

#endif // WASM_INTERFACE_H
