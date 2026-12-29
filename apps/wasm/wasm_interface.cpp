#include "wasm/wasm_interface.h"

#include "analysis/type_checker.h"
#include "common/json_util.h"
#include "runtime/import_reader.h"
#include "runtime/runtime_exception.h"
#include "syntax/source.h"
#include <sstream>

WasmInterface::WasmInterface() {
    setupIOContext();
    evaluator = std::make_unique<Evaluator>(&ioCtx, nullptr);
}

void WasmInterface::setupIOContext() {
    // 출력을 버퍼에 캡처
    ioCtx.print = [this](const std::string& text) {
        outputBuffer += text;
    };

    // 미리 받아 둔 글에서 한 줄을 꺼낸다. 터미널에서 친 것처럼 보이도록 안내 글과 입력한 줄을 출력에 남긴다.
    // 줄이 떨어지면 빈 문자열이다 (CLI에서 입력이 끝났을 때와 같다).
    ioCtx.input = [this](const std::string& prompt) -> std::string {
        std::string line;
        std::getline(inputLines, line);
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        outputBuffer += prompt + line + "\n";
        return line;
    };

    // 인메모리 파일시스템 연동
    ioCtx.fileExists = [this](const std::string& path) { return memFs.FileExists(path); };
    ioCtx.fileRead = [this](const std::string& path) -> std::string {
        return memFs.ReadFile(path);
    };

    ioCtx.fileWrite = [this](const std::string& path, const std::string& content) {
        memFs.WriteFile(path, content);
    };
}

std::shared_ptr<Object> WasmInterface::executeWithEvaluator(std::shared_ptr<Program> program,
                                                              ExecutionLimiter& limiter) {
    // 매 호출마다 리미터 결합 새 evaluator 생성 (Evaluator는 ctor 시점에만 limiter를 받음).
    evaluator = std::make_unique<Evaluator>(&ioCtx, &limiter);
    return evaluator->Evaluate(program);
}

std::shared_ptr<Object> WasmInterface::executeWithVM(std::shared_ptr<Program> program,
                                                      ExecutionLimiter& limiter) {
    // VM은 호출마다 새로 만든다 (호출 간 전역 상태 공유 없음, evaluator 경로와 동일).
    Compiler compiler;
    auto bytecode = compiler.Compile(program);
    VM vm(&ioCtx, &limiter);
    return vm.Execute(bytecode);
}

namespace {

    // 실행 전 타입 검사 결과. 경고가 없으면 빈 문자열이라 응답에 키가 생기지 않는다.
    std::string warningsJson(const std::shared_ptr<Program>& program) {
        const auto diagnostics = TypeChecker().check(program).diagnostics;
        if (diagnostics.empty()) {
            return "";
        }
        std::ostringstream json;
        json << ",\"warnings\":[";
        for (size_t i = 0; i < diagnostics.size(); i++) {
            json << (i > 0 ? "," : "") << "{\"line\":" << diagnostics[i].line << ",\"code\":\""
                 << json_util::escape(diagnostics[i].code) << "\",\"message\":\""
                 << json_util::escape(diagnostics[i].message) << "\"}";
        }
        json << "]";
        return json.str();
    }

} // namespace

std::string WasmInterface::Execute(const std::string& code, long long timeoutMs) {
    outputBuffer.clear();
    inputLines = std::istringstream(inputText);

    std::ostringstream json;
    std::string warnings;

    try {
        ExecutionLimiter limiter(timeoutMs);

        auto parsed = parseSource(code, importReader(&ioCtx));
        if (!parsed.errors.empty()) {
            throw RuntimeException(parsed.errors.front());
        }

        warnings    = warningsJson(parsed.program);
        auto result = useVM ? executeWithVM(parsed.program, limiter)
                            : executeWithEvaluator(parsed.program, limiter);

        json << "{\"success\":true";
        json << ",\"output\":\"" << json_util::escape(outputBuffer) << "\"";
        if (result != nullptr) {
            json << ",\"result\":\"" << json_util::escape(result->ToString()) << "\"";
        } else {
            json << ",\"result\":null";
        }
        json << warnings << "}";

    } catch (const std::exception& e) {
        json << "{\"success\":false";
        json << ",\"output\":\"" << json_util::escape(outputBuffer) << "\"";
        json << ",\"error\":{";
        json << "\"type\":\"RuntimeError\"";
        json << ",\"typeCode\":1";
        json << ",\"message\":\"" << json_util::escape(e.what()) << "\"";
        json << ",\"location\":{\"line\":0,\"column\":0,\"endLine\":0,\"endColumn\":0}}";
        json << warnings << "}";
    }

    // limiter는 스택 변수이므로, 실행 후 evaluator를 리미터 없이 재생성
    evaluator = std::make_unique<Evaluator>(&ioCtx, nullptr);

    return json.str();
}

void WasmInterface::SetBackend(const std::string& name) {
    if (name == "vm")        useVM = true;
    else if (name == "evaluator") useVM = false;
    // 그 외 값은 무시 (호출자 오타로 silent flip되는 것을 막는다).
}

std::string WasmInterface::GetBackend() const {
    return useVM ? "vm" : "evaluator";
}

std::string WasmInterface::GetTokens(const std::string& code) {
    auto result = Highlighter::GetTokens(code);

    if (result.success) {
        return Highlighter::TokensToJson(result.tokens);
    }

    // 에러 시 에러 정보 포함
    std::ostringstream os;
    os << "{\"success\":false";
    os << ",\"error\":\"" << json_util::escape(result.error) << "\"";
    if (result.errorLine > 0) {
        os << ",\"errorLine\":" << result.errorLine;
    }
    os << "}";
    return os.str();
}

void WasmInterface::SetInput(const std::string& text) {
    inputText = text;
}

void WasmInterface::Reset() {
    outputBuffer.clear();
    inputText.clear();
    setupIOContext();
    evaluator = std::make_unique<Evaluator>(&ioCtx, nullptr);
    memFs.Clear();
}

void WasmInterface::WriteFile(const std::string& path, const std::string& content) {
    memFs.WriteFile(path, content);
}

std::string WasmInterface::ReadFile(const std::string& path) {
    return memFs.ReadFile(path);
}

bool WasmInterface::FileExists(const std::string& path) {
    return memFs.FileExists(path);
}

void WasmInterface::DeleteFile(const std::string& path) {
    memFs.DeleteFile(path);
}
