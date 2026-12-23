#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    void expectErrorOnBoth(const std::string& source, const std::string& message) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_NE(run.output.find(message), std::string::npos)
                << (useVM ? "VM" : "트리워킹") << ": " << run.output << "\n"
                << source;
        }
    }
    const std::string kTypeMismatch = "값의 형식이 변수의 형식과 일치하지 않습니다.";
} // namespace

TEST(AssignmentTest, ReassignmentKeepsTheDeclaredType) {
    expectErrorOnBoth("정수 x = 1\nx = \"a\"\n", kTypeMismatch);
    expectErrorOnBoth("정수? x = 없음\nx = \"a\"\n", kTypeMismatch);
    expectErrorOnBoth("정수 x = 1\nx += 0.5\n", kTypeMismatch);
    expectErrorOnBoth("정수 x = 1\n함수 바꾸기():\n    x = \"a\"\n바꾸기()\n", kTypeMismatch);
    expectErrorOnBoth("함수 f(정수 n):\n    n = \"a\"\nf(1)\n", kTypeMismatch);
    expectErrorOnBoth("함수 f():\n    문자 s = \"a\"\n    s = 1\nf()\n", kTypeMismatch);
    expectErrorOnBoth("각각 정수 i [1] 에서:\n    i = \"a\"\n", kTypeMismatch);
}

TEST(AssignmentTest, NullNeedsAnOptionalVariable) {
    const std::string message = "선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.";
    expectErrorOnBoth("정수 x = 1\nx = 없음\n", message);
    expectErrorOnBoth("정수 x = 없음\n", message);
    expectSameOutputOnBoth("정수? x = 1\nx = 없음\nx = 3\n출력(x)\n", "3\n");
}

TEST(AssignmentTest, ClassVariableAcceptsOnlyThatClassAndItsChildren) {
    const std::string classes = "클래스 가:\n    정수 x\n클래스 나 < 가:\n    정수 y\n클래스 다:\n    정수 z\n";
    expectErrorOnBoth(classes + "가 v = 가()\nv = 다()\n", kTypeMismatch);
    expectSameOutputOnBoth(classes + "가 v = 가()\nv = 나()\n출력(타입(v))\n", "인스턴스\n");
}

TEST(AssignmentTest, AssigningToAnUndeclaredNameIsAnError) {
    expectErrorOnBoth("y = 5\n출력(y)\n",
        "'y'은(는) 선언한 적이 없는 변수입니다. 처음 쓸 때는 '정수 y = …'처럼 타입을 앞에 적습니다.");
}

TEST(AssignmentTest, RedeclaringInTheSameScopeIsAnErrorButShadowingIsNot) {
    expectErrorOnBoth("정수 x = 1\n정수 x = 2\n", "이미 선언된 변수명입니다: x");
    expectErrorOnBoth("함수 f(정수 n):\n    정수 n = 2\nf(1)\n", "이미 선언된 변수명입니다: n");
    expectSameOutputOnBoth(R"(정수 x = 1
함수 f() -> 문자:
    문자 x = "안"
    x = "안쪽"
    리턴 x
출력(f())
x = 2
출력(x)
)",
        "안쪽\n2\n");
}
