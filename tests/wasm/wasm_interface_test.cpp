#include "wasm/wasm_interface.h"
#include <gtest/gtest.h>
#include <string>

// ===== WasmInterface backend parity (S3 of VM unification) =====
// WasmInterface가 evaluator/VM 양쪽 백엔드를 지원하는지, 둘이 동일 JSON을 내는지 검증한다.
// S3.3에서 기본 백엔드가 VM으로 flip될 때 회귀를 막는 가드 역할.

class WasmInterfaceBackendTest : public ::testing::Test {};

namespace {
// "result"와 "output" 부분을 단순 비교 가능한 형태로 추출. 두 모드가 동일 출력을
// 내는지 검증할 때 JSON 전체 구조까지 비교할 필요는 없다.
std::string extractField(const std::string& json, const std::string& field) {
    std::string key = "\"" + field + "\":";
    auto pos = json.find(key);
    if (pos == std::string::npos) return "<missing:" + field + ">";
    pos += key.size();
    // 값이 "..."로 시작하면 quoted, 아니면 다음 콤마/}까지.
    if (pos < json.size() && json[pos] == '"') {
        auto end = json.find('"', pos + 1);
        while (end != std::string::npos && json[end - 1] == '\\') {
            end = json.find('"', end + 1);
        }
        return json.substr(pos, end - pos + 1);
    }
    auto end = json.find_first_of(",}", pos);
    return json.substr(pos, end - pos);
}
} // namespace

TEST_F(WasmInterfaceBackendTest, DefaultBackendIsVM) {
    // S3.3에서 default를 vm으로 flip했다. 명시적으로 SetBackend("evaluator")할 때만
    // 트리워킹 경로 사용.
    WasmInterface w;
    EXPECT_EQ(w.GetBackend(), "vm");
}

TEST_F(WasmInterfaceBackendTest, SetBackendToVMAndBack) {
    WasmInterface w;
    w.SetBackend("vm");
    EXPECT_EQ(w.GetBackend(), "vm");
    w.SetBackend("evaluator");
    EXPECT_EQ(w.GetBackend(), "evaluator");
    // 알 수 없는 이름은 무시 (silent flip 방지)
    w.SetBackend("?");
    EXPECT_EQ(w.GetBackend(), "evaluator");
}

TEST_F(WasmInterfaceBackendTest, ArithProducesSameOutputAcrossBackends) {
    const std::string code = "출력(1 + 2)\n출력(10 * 3)\n";
    WasmInterface evalW;
    evalW.SetBackend("evaluator");
    auto evalJson = evalW.Execute(code);
    WasmInterface vmW;
    vmW.SetBackend("vm");
    auto vmJson = vmW.Execute(code);
    EXPECT_EQ(extractField(evalJson, "output"), extractField(vmJson, "output"));
    EXPECT_EQ(extractField(evalJson, "success"), extractField(vmJson, "success"));
}

TEST_F(WasmInterfaceBackendTest, ClassesProduceSameOutputAcrossBackends) {
    const std::string code =
        "클래스 점:\n"
        "    정수 x\n"
        "    생성(정수 a):\n"
        "        자기.x = a\n"
        "    함수 두배() -> 정수:\n"
        "        리턴 자기.x * 2\n"
        "점 p = 점(7)\n"
        "출력(p.x)\n"
        "출력(p.두배())\n";
    WasmInterface evalW;
    evalW.SetBackend("evaluator");
    auto evalJson = evalW.Execute(code);
    WasmInterface vmW;
    vmW.SetBackend("vm");
    auto vmJson = vmW.Execute(code);
    EXPECT_EQ(extractField(evalJson, "output"), extractField(vmJson, "output"));
}

TEST_F(WasmInterfaceBackendTest, VMBackendCapturesOutputViaIOContext) {
    // S4의 IOContext 와이어업이 WasmInterface 표면에서도 작동하는지 확인.
    // 이전(S4 이전)에는 VM이 ioCtx를 안 받아 출력이 stdout 직행하고 outputBuffer가 비어 있었다.
    WasmInterface w;
    w.SetBackend("vm");
    auto json = w.Execute("출력(\"hello\")\n");
    auto output = extractField(json, "output");
    EXPECT_NE(output.find("hello"), std::string::npos)
        << "VM mode should capture output via IOContext, got: " << output;
}

TEST_F(WasmInterfaceBackendTest, VMBackendRespectsExecutionLimiter) {
    // S1의 limiter wiring이 WasmInterface 경로에서도 작동.
    WasmInterface w;
    w.SetBackend("vm");
    // 1ms 타임아웃 + 무한 루프 → success:false 반환되어야 한다.
    auto json = w.Execute("정수 i = 0\n반복 true 동안:\n    i = i + 1\n", /*timeoutMs=*/1);
    EXPECT_EQ(extractField(json, "success"), "false")
        << "VM timeout should bubble up to JSON; got: " << json.substr(0, 200);
}

TEST_F(WasmInterfaceBackendTest, ParseErrorSurfacesInBothBackends) {
    const std::string code = "정수 = 5\n";  // 변수 이름 누락
    WasmInterface evalW;
    evalW.SetBackend("evaluator");
    auto evalJson = evalW.Execute(code);
    WasmInterface vmW;
    vmW.SetBackend("vm");
    auto vmJson = vmW.Execute(code);
    EXPECT_EQ(extractField(evalJson, "success"), "false");
    EXPECT_EQ(extractField(vmJson, "success"), "false");
}

// 오류 JSON의 글자를 고정한다. hongik-new-web이 type·typeCode·message·location을 읽는다.
// 깨지면: 웹 플레이그라운드가 오류 응답을 못 읽어 오류 위치와 문구를 보여 주지 못한다.
TEST_F(WasmInterfaceBackendTest, ErrorJsonKeepsShapeReadByWeb) {
    WasmInterface w;
    EXPECT_EQ(w.Execute("출력(\"앞\")\n정수 x = 1 / 0\n"), R"({"success":false,"output":"앞\n","error":{"type":"RuntimeError","typeCode":1,"message":"[줄 2] 0으로 나눌 수 없습니다.","location":{"line":0,"column":0,"endLine":0,"endColumn":0}}})");
    EXPECT_EQ(w.Execute("정수 = 5\n"),
        R"({"success":false,"output":"","error":{"type":"RuntimeError","typeCode":1,"message":"[줄 1] 이름이 와야 할 자리에 등호(=)가 있습니다.","location":{"line":0,"column":0,"endLine":0,"endColumn":0}}})");
}

TEST(WasmInterfaceTest, ReportsTypeWarningsWithTheResult) {
    WasmInterface w;
    EXPECT_EQ(w.Execute("출력(1)\n정수 x = \"가\"\n"),
        R"({"success":false,"output":"1\n","error":{"type":"RuntimeError","typeCode":1,"message":"[줄 2] 'x'은(는) 정수인데 문자 값을 넣었습니다. 정수변환(값)으로 바꾸세요.","location":{"line":0,"column":0,"endLine":0,"endColumn":0}},"warnings":[{"line":2,"code":"TC001","message":"'정수' 타입 변수 'x'에 '문자' 값을 대입할 수 없습니다."}]})");
    EXPECT_EQ(w.Execute("출력(1)\n").find("warnings"), std::string::npos);
}

TEST(WasmInterfaceTest, ImportsFromTheMemoryFileSystemOnBothBackends) {
    for (const char* backend : {"vm", "evaluator"}) {
        WasmInterface w;
        w.SetBackend(backend);
        w.WriteFile("수학.hik", "함수 제곱(정수 x) -> 정수:\n    리턴 x * x\n");
        EXPECT_NE(w.Execute("가져오기 \"수학.hik\"\n출력(제곱(5))\n").find(R"("success":true,"output":"25\n")"),
            std::string::npos)
            << backend;
        EXPECT_NE(w.Execute("가져오기 \"없음.hik\"\n").find("파일을 열 수 없습니다: 없음.hik"), std::string::npos)
            << backend;
    }
}

// 깨지면: 함수를 다른 파일로 옮기는 순간 조사로 부르던 코드가 모두 오류가 난다.
TEST(WasmInterfaceTest, ImportedFunctionsTakeParticles) {
    for (const char* backend : {"vm", "evaluator"}) {
        WasmInterface w;
        w.SetBackend(backend);
        w.WriteFile("편지.hik", "가져오기 \"봉투.hik\"\n가져오기 \"편지.hik\"\n"
                                "함수 보내기(문자 내용 을, 문자 사람 에게):\n    (내용을 사람에게 담기)를 출력\n");
        w.WriteFile("봉투.hik", "함수 담기(문자 내용 을, 문자 사람 에게) -> 문자:\n    리턴 \"{사람}: {내용}\"\n");
        const auto result = w.Execute(
            "가져오기 \"편지.hik\"\n\"철수\"에게 \"안녕\"을 보내기\n(\"책\"을 \"영희\"에게 담기)를 출력\n");
        EXPECT_NE(result.find(R"("output":"철수: 안녕\n영희: 책\n")"), std::string::npos) << backend << result;

        const auto missing = w.Execute("가져오기 \"없음.hik\"\n\"철수\"에게 \"안녕\"을 전하기\n");
        EXPECT_NE(missing.find("파일을 열 수 없습니다: 없음.hik"), std::string::npos) << missing;
    }
}

TEST(WasmInterfaceTest, LoopsAfterAnImportSeeTheirOwnVariables) {
    for (const char* backend : {"vm", "evaluator"}) {
        WasmInterface w;
        w.SetBackend(backend);
        w.WriteFile("수.hik", "정수 하나 = 1\n");
        const auto result = w.Execute("가져오기 \"수.hik\"\n가져오기 \"수.hik\"\n각각 정수 d [7] 에서:\n    출력(d + "
                                      "하나)\n반복 정수 i = 5 부터 7 전까지:\n    정수 k = i\n    출력(k)\n");
        EXPECT_NE(result.find(R"("output":"8\n5\n6\n")"), std::string::npos) << backend << result;
    }
}

TEST(WasmInterfaceTest, ErrorsInImportedCodeNameTheFile) {
    for (const char* backend : {"vm", "evaluator"}) {
        WasmInterface w;
        w.SetBackend(backend);
        w.WriteFile(
            "수.hik", "함수 역수(정수 x) -> 정수:\n    리턴 10 / x\n함수 적용(함수 f) -> 정수:\n    리턴 f(0)\n");
        const std::string import = "가져오기 \"수.hik\"\n";
        EXPECT_NE(w.Execute(import + "출력(역수(0))\n").find("[수.hik 줄 2] 0으로"), std::string::npos) << backend;
        EXPECT_NE(w.Execute(import + "출력(적용(함수(정수 x) 1 / x))\n").find("\"[줄 2] 0으로"), std::string::npos)
            << backend;
        EXPECT_NE(w.Execute(import + "출력(1 / 0)\n").find("\"[줄 2] 0으로"), std::string::npos) << backend;
    }
}

TEST(WasmInterfaceTest, InputReadsThePreparedLines) {
    const std::string code = "문자 이름 = 입력(\"이름: \")\n출력(이름 + \"님\")\n출력(입력() == \"\")\n";
    for (const char* backend : {"vm", "evaluator"}) {
        WasmInterface w;
        w.SetBackend(backend);
        w.SetInput("세종\r\n");
        const std::string expected = R"("output":"이름: 세종\n세종님\n\n참\n")";
        EXPECT_NE(w.Execute(code).find(expected), std::string::npos) << backend;
        EXPECT_NE(w.Execute(code).find(expected), std::string::npos)
            << "다시 실행하면 처음부터 읽어야 한다: " << backend;
        w.Reset();
        EXPECT_NE(w.Execute("출력(입력())\n").find(R"("output":"\n\n")"), std::string::npos) << backend;
    }
}

TEST_F(WasmInterfaceBackendTest, PredicateUsesMemoryFilesOnly) {
    for (const auto* backend : {"vm", "evaluator"}) {
        WasmInterface w;
        w.SetBackend(backend);
        w.WriteFile("empty.txt", "");
        const std::string code = "파일은 \"empty.txt\"이다\n파일이 존재한다면:\n    출력(1)\n아니면:\n    출력(0)\n";
        EXPECT_EQ(extractField(w.Execute(code), "output"), "\"1\\n\"");
        w.DeleteFile("empty.txt");
        EXPECT_EQ(extractField(w.Execute(code), "output"), "\"0\\n\"");
    }
}

TEST_F(WasmInterfaceBackendTest, V2SyntaxOnBothBackends) {
    for (const auto* backend : {"evaluator", "vm"}) {
        WasmInterface w;
        w.SetBackend(backend);
        ASSERT_EQ(w.GetBackend(), backend);
        const auto result = w.Execute("정수 간격 = 2\n정수 i를 1부터 5 전까지 간격씩 반복:\n    i를 출력한다\n");
        EXPECT_EQ(extractField(result, "success"), "true") << result;
        EXPECT_EQ(extractField(result, "output"), R"("1\n3\n")");
        for (const auto* code : {"출력(1 < 2 < 3)\n", "함수 f(\"정수\" x):\n    출력(x)\n",
                                 "비교 1:\n    경우 1:\n        출력(1)\n    기본:\n        출력(2)\n    기본:\n        출력(3)\n"}) {
            EXPECT_EQ(extractField(w.Execute(code), "success"), "false") << backend << code;
        }
    }
}
