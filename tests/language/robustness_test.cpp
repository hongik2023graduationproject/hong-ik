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

TEST(RobustnessTest, ValuesThatContainThemselvesCanBePrinted) {
    expectSameOutputOnBoth(R"(배열 a = [1]
추가(a, a)
출력(a)
사전 d = {}
d["나"] = d
출력(d)
출력([a[0], [2]])
시도:
    JSON_직렬화(a)
실패 오류:
    출력(오류)
삭제(a, 1)
삭제(d, "나")
)",
        "[1, [...]]\n{\"나\": {...}}\n[1, [2]]\n"
        "[줄 9] 너무 깊게 중첩되었거나 자기 자신을 담은 값은 JSON으로 바꿀 수 없습니다.\n");
}

TEST(RobustnessTest, ConversionRejectsTrailingText) {
    expectSameOutputOnBoth(
        "출력(정수변환(\" 7 \"))\n출력(정수변환(\"-3\"))\n출력(실수변환(\"1e3\"))\n", "7\n-3\n1000.0\n");
    expectErrorOnBoth("정수변환(\"12abc\")\n", "[1행] 에러: 문자열 '12abc'을(를) 정수로 변환할 수 없습니다.");
    expectErrorOnBoth("정수변환(\"3.5\")\n", "[1행] 에러: 문자열 '3.5'을(를) 정수로 변환할 수 없습니다.");
    expectErrorOnBoth("실수변환(\"1.5원\")\n", "[1행] 에러: 문자열 '1.5원'을 실수로 변환할 수 없습니다.");
}

TEST(RobustnessTest, ConditionsMustBeBoolean) {
    const std::string message = " 에러: 조건식의 결과는 논리(참/거짓) 값이어야 합니다.";
    expectErrorOnBoth("정수 x = 3\n만약 x 라면:\n    출력(1)\n", "[2행]" + message);
    expectErrorOnBoth("정수 x = 3\n반복 x 동안:\n    출력(1)\n", "[2행]" + message);
}

TEST(RobustnessTest, ArgumentsWithoutAConstructorAreAnError) {
    expectErrorOnBoth(
        "클래스 가:\n    정수 x\n가 a = 가(1)\n", "[3행] 에러: 생성자가 없는 클래스에는 인자를 넘길 수 없습니다.");
}

TEST(RobustnessTest, TypedFunctionMustReturnThroughReturn) {
    expectErrorOnBoth("함수 f() -> 정수:\n    정수 x = 1\nf()\n",
        "[2행] 에러: 함수 반환 타입과 실제 반환의 타입이 일치하지 않습니다. (정수 필요, 없음 반환)");
}

TEST(RobustnessTest, HugeIntegerLiteralNamesTheLine) {
    expectErrorOnBoth("출력(1)\n출력(9223372036854775808)\n",
        "[2행] 에러: 정수 9223372036854775808은(는) 너무 큽니다. 9223372036854775807까지 쓸 수 있습니다.");
}

TEST(RobustnessTest, RemainderOfFloats) {
    expectSameOutputOnBoth("출력(7.5 % 2.0)\n출력(7 % 2.5)\n실수 x = 5.5\nx %= 2.0\n출력(x)\n", "1.5\n2.0\n1.5\n");
    expectErrorOnBoth("출력(1.5 % 0.0)\n", "[1행] 에러: 0으로 나눌 수 없습니다.");
}

TEST(RobustnessTest, MaxAndMinTakeArraysAndManyValues) {
    expectSameOutputOnBoth(R"(출력(최대([3, 9, 2]))
출력(최소([3.5, 1, 2]))
출력(최대(1, 7, 3))
출력(최소("나", "가"))
출력(최대(2, 3.5))
)",
        "9\n1.0\n7\n가\n3.5\n");
    expectErrorOnBoth("최대([])\n", "[1행] 에러: 최대 함수에 빈 배열을 넘길 수 없습니다.");
}

TEST(RobustnessTest, LengthProperty) {
    expectSameOutputOnBoth(
        "출력(\"안녕\".길이)\n출력([1, 2].길이)\n출력({\"가\": 1}.길이)\n출력((1, 2, 3).길이)\n", "2\n2\n1\n3\n");
}
