#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    void expectErrorOnBoth(const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(run.output.substr(0, run.output.find('\n')), expected) << (useVM ? "VM" : "트리워킹");
        }
    }
} // namespace

TEST(LimitTest, BodyTooLongForAJumpIsReported) {
    std::string source = "정수 x = 0\n만약 false 라면:\n";
    for (int i = 0; i < 8000; i++) {
        source += "    x = x + 1\n";
    }
    auto run = runSourceFile(source + "출력(x)\n", /*useVM=*/true, TypeCheckMode::Off);
    EXPECT_NE(run.output.find("본문이 너무 깁니다"), std::string::npos) << run.output;
}

TEST(LimitTest, TooManyCapturedVariablesAreReported) {
    std::string source = "함수 밖() -> 정수:\n";
    std::string sum    = "0";
    for (int i = 0; i < 300; i++) {
        source += "    정수 v" + std::to_string(i) + " = 1\n";
        sum += " + v" + std::to_string(i);
    }
    source += "    함수 안() -> 정수:\n        리턴 " + sum + "\n    리턴 안()\n출력(밖())\n";
    auto run = runSourceFile(source, /*useVM=*/true, TypeCheckMode::Off);
    EXPECT_NE(run.output.find("바깥 변수는 255개까지"), std::string::npos) << run.output;
}

TEST(DeepValueTest, LongLinkedListIsReleased) {
    expectSameOutputOnBoth(R"(클래스 노드:
    노드? 다음
    생성(노드? 다음):
        자기.다음 = 다음
노드? 머리 = 없음
반복 정수 i = 0 부터 100000 까지:
    머리 = 노드(머리)
머리 = 없음
출력("끝")
)",
        "끝\n");
}

TEST(DeepValueTest, NestedArraysAreReleased) {
    expectSameOutputOnBoth(
        "배열 a = []\n반복 정수 i = 0 부터 200000 까지:\n    a = [a]\na = []\n출력(\"끝\")\n", "끝\n");
}

TEST(DeepValueTest, ChainedClosuresAreReleased) {
    expectSameOutputOnBoth(R"(함수 만들기(함수 f) -> 함수:
    함수 안() -> 함수:
        리턴 f
    리턴 안
함수 처음() -> 함수:
    리턴 처음
함수 g = 처음
반복 정수 i = 0 부터 200000 까지:
    g = 만들기(g)
g = 처음
출력("끝")
)",
        "끝\n");
}

TEST(InterpolationTest, ConcatenationAfterAnOpenBracketIsNotInterpolation) {
    expectSameOutputOnBoth(R"HIK(정수 x = 3
출력("{[" + 문자변환(x) + "]}")
출력("{f(" + "a" + ")}")
사전 d = {"가": 1}
출력("{d["가"]}")
함수 g(문자 s) -> 문자:
    리턴 "<" + s + ">"
출력("{g(" + ")}{g("+")}")
)HIK",
        "{[3]}\n{f(a)}\n1\n< + ><+>\n");
}

TEST(DefaultValueTest, SeesOuterVariablesAndEarlierParameters) {
    expectSameOutputOnBoth(R"(정수 값 = 1
함수 밖() -> 정수:
    정수 값 = 5
    함수 안(정수 x = 값 + 0) -> 정수:
        리턴 x
    리턴 안()
출력(밖())
함수 f(정수 a, 정수 b = a * 2, 배열 c = [b]):
    출력(a, b, c)
f(1)
f(1, 5)
f(1, 5, [])
)",
        "5\n1 2 [2]\n1 5 [5]\n1 5 []\n");
}

TEST(RangeLoopTest, EndCanUseAnOuterVariableWithTheSameName) {
    expectSameOutputOnBoth("정수 i = 3\n반복 정수 i = 0 부터 i 까지:\n    출력(i)\n", "0\n1\n2\n");
}

TEST(ReturnTypeTest, ClassReturnTypeIsChecked) {
    expectErrorOnBoth("클래스 점:\n    정수 x\n함수 f() -> 점:\n    리턴 1\nf()\n",
        "[4행] 에러: 함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다. (점 필요, 정수 반환)");
}

TEST(ReturnTypeTest, MismatchIsNotCaughtInsideTheFunction) {
    for (bool useVM : {true, false}) {
        auto run = runSourceFile(R"(함수 f() -> 정수:
    시도:
        리턴 "a"
    실패 e:
        출력("안")
    리턴 1
시도:
    출력(f())
실패 e:
    출력("밖")
)",
            useVM, TypeCheckMode::Off);
        EXPECT_EQ(run.output, "밖\n");
    }
}

TEST(BackendAgreementTest, InvalidProgramsFailTheSameWay) {
    expectErrorOnBoth("정수 a = 1\n비교 a:\n    경우 1 만약 3:\n        출력(1)\n",
        "[2행] 에러: 조건식의 결과는 논리(참/거짓) 값이어야 합니다.");
    expectErrorOnBoth("생산 1\n", "[1행] 에러: '생산'은 제너레이터 함수 내에서만 사용할 수 있습니다.");
    expectErrorOnBoth("클래스 나 < 없는것:\n    정수 x\n", "[1행] 에러: 부모 클래스 '없는것'을 찾을 수 없습니다.");
    expectErrorOnBoth("각각 정수 k [없음] 에서:\n    출력(k)\n",
        "[1행] 에러: 선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.");
}

TEST(BackendAgreementTest, OptionalLoopVariableAndFloatIncrement) {
    expectSameOutputOnBoth("각각 정수? k [1, 없음] 에서:\n    출력(k)\n실수 r = 1.5\nr++\n출력(r)\n", "1\n없음\n2.5\n");
}

TEST(ImportTest, MissingFileFailsEveryTime) {
    const std::string attempt =
        "시도:\n    가져오기 \"없는파일.hik\"\n    출력(\"성공\")\n실패 e:\n    출력(\"실패\")\n";
    for (bool useVM : {true, false}) {
        EXPECT_EQ(runSourceFile(attempt + attempt, useVM, TypeCheckMode::Off).output, "실패\n실패\n");
    }
}
