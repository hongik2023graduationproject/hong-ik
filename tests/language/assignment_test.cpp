#include "run_source_helper.h"
#include <cstdio>
#include <fstream>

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

    void expectSameErrorOnBoth(const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(run.output, expected) << (useVM ? "VM" : "트리워킹") << "\n" << source;
        }
    }
} // namespace

TEST(AssignmentTest, ReassignmentKeepsTheDeclaredType) {
    const std::string text = "정수인데 문자 값을 넣었습니다. 정수변환(값)으로 바꾸세요.";
    expectErrorOnBoth("정수 x = 1\nx = \"a\"\n", text);
    expectErrorOnBoth("정수? x = 없음\nx = \"a\"\n", text);
    expectErrorOnBoth("정수 x = 1\nx += 0.5\n", "정수인데 실수 값을 넣었습니다. 정수변환(값)으로 바꾸세요.");
    expectErrorOnBoth("정수 x = 1\n함수 바꾸기():\n    x = \"a\"\n바꾸기()\n", text);
    expectErrorOnBoth("함수 f(정수 n):\n    n = \"a\"\nf(1)\n", text);
    expectErrorOnBoth(
        "함수 f():\n    문자 s = \"a\"\n    s = 1\nf()\n", "문자인데 정수 값을 넣었습니다. 문자변환(값)으로 바꾸세요.");
    expectErrorOnBoth("각각 정수 i [1] 에서:\n    i = \"a\"\n", text);
}

TEST(AssignmentTest, NullNeedsAnOptionalVariable) {
    const std::string message = "선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.";
    expectErrorOnBoth("정수 x = 1\nx = 없음\n", message);
    expectErrorOnBoth("정수 x = 없음\n", message);
    expectSameOutputOnBoth("정수? x = 1\nx = 없음\nx = 3\n출력(x)\n", "3\n");
}

TEST(AssignmentTest, ClassVariableAcceptsOnlyThatClassAndItsChildren) {
    const std::string classes = "클래스 가:\n    정수 x\n클래스 나 < 가:\n    정수 y\n클래스 다:\n    정수 z\n";
    expectErrorOnBoth(classes + "가 v = 가()\nv = 다()\n", "'v'은(는) '가' 타입인데 인스턴스 값을 넣었습니다.");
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

TEST(AssignmentTest, NamesFromAnImportedFileCannotBeDeclaredAgain) {
    const std::string file = "imported_names.hik";
    std::ofstream(file) << "정수 셈 = 1\n함수 더(정수 a) -> 정수:\n    리턴 a + 셈\n";
    const std::string import   = "가져오기 \"" + file + "\"\n";
    const std::string declared = "이미 선언된 변수명입니다: 셈";
    expectSameErrorOnBoth(import + "출력(1)\n정수 셈 = 3\n", "1\n[3행] 에러: " + declared + "\n  정수 셈 = 3\n");
    expectSameErrorOnBoth(import + "문자 셈 = 없는함수()\n", "[2행] 에러: " + declared + "\n  문자 셈 = 없는함수()\n");
    expectSameErrorOnBoth("정수 셈 = 3\n" + import, "Error: [" + file + " 줄 1] " + declared + "\n");
    expectSameErrorOnBoth(import + "정수 더 = 3\n", "[2행] 에러: 이미 선언된 변수명입니다: 더\n  정수 더 = 3\n");
    expectSameOutputOnBoth(import + "셈 = 5\n함수 더(정수 a) -> 정수:\n    리턴 a - 셈\n출력(더(1))\n", "-4\n");
    std::remove(file.c_str());
}

TEST(AssignmentTest, RedeclaringAGlobalStopsAtThatLine) {
    expectSameErrorOnBoth(
        "정수 x = 1\n출력(x)\n정수 x = 2\n", "1\n[3행] 에러: 이미 선언된 변수명입니다: x\n  정수 x = 2\n");
    expectSameErrorOnBoth(
        "함수 x():\n    출력(1)\n정수 x = 2\n", "[3행] 에러: 이미 선언된 변수명입니다: x\n  정수 x = 2\n");
}

TEST(TopicAssignmentTest, InferredTypesAndChanges) {
    expectSameOutputOnBoth(R"(이름은 "세종"이다
나이는 28이다
회원은 거짓이다
온도는 -1.5이다
나이를 29로 바꾼다
이름을 "성민"으로 바꾼다
회원을 참으로 바꾼다
나이가 19 이상이고 회원이라면:
    출력(이름)
    출력(나이)
    출력(온도)
)", "성민\n29\n-1.5\n");
}

TEST(TopicAssignmentTest, PropertyAndNamedValue) {
    expectSameOutputOnBoth(R"(클래스 캐릭터:
    정수 체력 = 0
캐릭터 플레이어 = 캐릭터()
플레이어의 체력은 100이다
출력(플레이어.체력)
목표는 50이다
플레이어의 체력을 목표로 바꾼다
출력(플레이어.체력)
)", "100\n50\n");
}

TEST(TopicAssignmentTest, SameRulesAsTypedVariables) {
    expectErrorOnBoth("나이는 1이다\n나이는 2이다\n", "이미 선언된 변수명입니다");
    expectErrorOnBoth("값을 1로 바꾼다\n", "선언한 적이 없는 변수");
    expectErrorOnBoth("나이는 1이다\n나이를 \"가\"로 바꾼다\n", "정수인데 문자 값을 넣었습니다");
}

TEST(TopicAssignmentTest, CompleteAssignmentWinsAndExplicitCallRemainsAvailable) {
    expectSameOutputOnBoth("함수 바꾼다(정수 값 을, 정수 새값 로):\n    출력(값 + 새값)\n"
                           "정수 값 = 2\n값을 3으로 바꾼다\n출력(값)\n바꾼다(2, 3)\n"
                           "문장은 \"나이는 28이다\"이다\n출력(문장)\n", "3\n5\n나이는 28이다\n");
}

TEST(TopicAssignmentTest, TopicAndNameMustBeDistinguishable) {
    expectErrorOnBoth("정수 나이는 = 9\n나이는 2이다\n", "전체가 선언된 이름");
    expectErrorOnBoth("나이는 2이다\n정수 나이는 = 9\n", "전체가 선언된 이름");
    expectSameOutputOnBoth("정수 나이는 = 9\n정수 나이 = 2\n나이는 = 8\n출력(나이는, 나이)\n", "8 2\n");
}

TEST(TopicAssignmentTest, FinalConsonantAndNonKoreanNames) {
    for (const auto& source : {"나이은 28이다\n", "값는 2이다\n", "나이는 2이다\n나이을 3으로 바꾼다\n",
                               "값은 1이다\n길은 2이다\n값을 길으로 바꾼다\n"}) {
        expectErrorOnBoth(source, "받침에 맞지 않습니다");
    }
    expectSameOutputOnBoth("x는 1이다\n길은 2이다\nx를 길로 바꾼다\n출력(x)\n", "2\n");
}

TEST(TopicAssignmentTest, LaterFunctionCannotChangeEarlierAssignment) {
    expectSameOutputOnBoth("값은 2이다\n값을 3으로 바꾼다\n"
                           "함수 바꾼다(정수 a 을, 정수 b 로):\n    출력(a+b)\n출력(값)\n", "3\n");
}

TEST(TopicAssignmentTest, ParenthesesMakeCompositionExplicit) {
    expectSameOutputOnBoth("함수 더하다(정수 x 와, 정수 y 를) -> 정수:\n    리턴 x + y\n"
                           "함수 곱하다(정수 x 에, 정수 y 를) -> 정수:\n    리턴 x * y\n"
                           "출력((3과 (5에 2를 곱하다)를 더하다))\n"
                           "출력(((3과 5를 더하다)에 2를 곱하다))\n", "13\n16\n");
}

TEST(TopicAssignmentTest, ResultAndParenthesesAreEquivalent) {
    expectSameOutputOnBoth("배열 명단 = [2, 1]\n명단을 정렬한 결과를 출력한다\n", "[1, 2]\n");
    expectSameOutputOnBoth("배열 명단 = [2, 1]\n(명단을 정렬)을 출력한다\n", "[1, 2]\n");
}

TEST(TopicAssignmentTest, GeneratedParticlePairs) {
    for (const std::string name : {"값", "길", "이름", "명단", "사과", "높이", "경로", "회의"}) {
        const bool final = name == "값" || name == "길" || name == "이름" || name == "명단";
        const std::string valid = name + (final ? "은" : "는") + " 1이다\n";
        expectSameOutputOnBoth(valid + name + (final ? "을" : "를") + " 3으로 바꾼다\n출력(" + name + ")\n", "3\n");
        expectErrorOnBoth(name + (final ? "는" : "은") + " 1이다\n", "받침에 맞지 않습니다");
        expectErrorOnBoth(valid + name + (final ? "를" : "을") + " 3으로 바꾼다\n", "받침에 맞지 않습니다");
    }
}
