#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

TEST(FunctionTest, HigherOrderFunctionsWithNamedFunctions) {
    expectSameOutputOnBoth(R"(함수 두배(정수 x) -> 정수:
    리턴 x * 2
함수 양수(정수 x) -> 논리:
    리턴 x > 0
함수 합(정수 누적, 정수 x) -> 정수:
    리턴 누적 + x
출력(매핑([1, 2, 3], 두배))
출력(걸러내기([1, -2, 3], 양수))
출력(줄이기([1, 2, 3], 합, 0))
)",
        "[2, 4, 6]\n[1, 3]\n6\n");
}

TEST(FunctionTest, HigherOrderFunctionsWithLambdaCapturingLocal) {
    expectSameOutputOnBoth(R"(함수 곱하기(배열 목록, 정수 배수) -> 배열:
    리턴 매핑(목록, 함수(정수 x) x * 배수)
출력(곱하기([1, 2, 3], 10))
)",
        "[10, 20, 30]\n");
}

TEST(FunctionTest, HigherOrderFunctionsAcceptBuiltinsAndNest) {
    expectSameOutputOnBoth(R"(출력(매핑(["a", "bcd"], 길이))
출력(매핑([[1, 2], [3]], 함수(배열 줄) 매핑(줄, 함수(정수 x) x + 1)))
)",
        "[1, 3]\n[[2, 3], [4]]\n");
}

TEST(FunctionTest, HigherOrderFunctionsAsMethods) {
    expectSameOutputOnBoth(
        "출력([1, 2, 3, 4].걸러내기(함수(정수 x) x % 2 == 0).매핑(함수(정수 x) x * x))\n", "[4, 16]\n");
}

TEST(FunctionTest, ErrorInsideCallbackIsCaughtOutside) {
    expectSameOutputOnBoth(R"(함수 역수(정수 x) -> 정수:
    리턴 10 / x
함수 시험() -> 문자:
    시도:
        매핑([1, 0], 역수)
    실패 오류:
        리턴 "잡음"
    리턴 "놓침"
출력(시험())
출력(매핑([1, 2], 역수))
)",
        "잡음\n[10, 5]\n");
}

TEST(FunctionTest, FilterRejectsNonBooleanResult) {
    for (bool useVM : {true, false}) {
        auto run = runSourceFile("출력(걸러내기([1, 2], 함수(정수 x) x))\n", useVM);
        EXPECT_NE(run.output.find("걸러내기 함수의 조건은 논리 값을 돌려줘야 합니다."), std::string::npos)
            << run.output;
    }
}

TEST(FunctionTest, DefaultValueCanBeAnyExpression) {
    expectSameOutputOnBoth(R"(정수 기준 = 5
함수 음수(정수 x = -1) -> 정수:
    리턴 x
함수 식(정수 x = 기준 * 2) -> 정수:
    리턴 x
함수 모으기(정수 x, 배열 목록 = []) -> 배열:
    추가(목록, x)
    리턴 목록
출력(음수())
출력(식())
출력(모으기(1))
출력(모으기(2))
)",
        "-1\n10\n[1]\n[2]\n");
}

TEST(FunctionTest, FunctionWithoutReturnTypeMayReturnAnything) {
    expectSameOutputOnBoth(R"(함수 인사(문자 n):
    출력("안녕 " + n)
함수 만들기(정수 n):
    함수 안(정수 x) -> 정수:
        리턴 x + n
    리턴 안
인사("철수")
함수 더하기 = 만들기(10)
출력(더하기(5))
)",
        "안녕 철수\n15\n");
}

TEST(FunctionTest, MethodWithoutReturnTypeMayEndWithAnyStatement) {
    expectSameOutputOnBoth(R"(클래스 새:
    문자 이름
    생성(문자 n):
        자기.이름 = n
    함수 소개():
        출력(자기.이름)
새("참새").소개()
)",
        "참새\n");
}

TEST(FunctionTest, EndlessRecursionThroughCallbackStopsWithAnError) {
    const std::string source = R"(함수 무한(정수 x) -> 정수:
    리턴 매핑([x], 무한)[0]
출력(무한(1))
)";
    for (bool useVM : {true, false}) {
        auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("함수 호출이 너무 많이 겹쳤습니다"), std::string::npos) << run.output;
    }
}

TEST(FunctionTest, FunctionStoredInAFieldCanBeCalled) {
    expectSameOutputOnBoth(R"(클래스 단추:
    함수 할일
    생성(함수 할일):
        자기.할일 = 할일
단추 b = 단추(함수(정수 x) x * 2)
출력(b.할일(4))
)",
        "8\n");
}

TEST(FunctionTest, FunctionsCanBePrinted) {
    expectSameOutputOnBoth(R"(함수 두배(정수 x) -> 정수:
    리턴 x * 2
출력(두배)
출력([두배, 함수(정수 x) x])
출력(길이)
)",
        "<함수 두배>\n[<함수 두배>, <함수>]\n<내장함수>\n");
}

TEST(FunctionTest, GeneratorMethodResultWorksLikeAnArray) {
    expectSameOutputOnBoth(R"(클래스 상자:
    함수 훑기() -> 정수:
        생산 1
        생산 2
각각 정수 x 상자().훑기() 에서:
    출력(x)
출력(매핑(상자().훑기(), 함수(정수 q) q + 1))
)",
        "1\n2\n[2, 3]\n");
}

TEST(FunctionTest, CallbackMayChangeTheArrayBeingWalked) {
    expectSameOutputOnBoth(R"(배열 목록 = [1, 2, 3]
함수 바꾸기(정수 x) -> 정수:
    추가(목록, x)
    목록[0] = 100
    리턴 x
출력(매핑(목록, 바꾸기))
출력(줄이기(목록, 함수(정수 a, 정수 b) a + 바꾸기(b), 0))
출력(길이(목록))
)",
        "[1, 2, 3]\n111\n12\n");
}
