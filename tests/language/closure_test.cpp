#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

TEST(ClosureTest, InnerFunctionChangesTheOuterVariable) {
    expectSameOutputOnBoth(R"(함수 합계내기(배열 목록) -> 정수:
    정수 합 = 0
    함수 더하기(정수 x):
        합 += x
    각각 정수 i 목록 에서:
        더하기(i)
    리턴 합
출력(합계내기([1, 2, 3]))
)",
        "6\n");
}

TEST(ClosureTest, ClosuresShareOneVariableAfterTheFunctionReturns) {
    expectSameOutputOnBoth(R"(함수 만들기() -> 배열:
    정수 n = 0
    함수 늘리기():
        n += 1
    함수 보기() -> 정수:
        리턴 n
    늘리기()
    n += 10
    리턴 [늘리기, 보기]
배열 첫쌍 = 만들기()
배열 둘째쌍 = 만들기()
함수 늘리기 = 첫쌍[0]
함수 첫보기 = 첫쌍[1]
함수 둘째보기 = 둘째쌍[1]
늘리기()
늘리기()
출력(첫보기())
출력(둘째보기())
)",
        "13\n11\n");
}

TEST(ClosureTest, EachLoopRoundHasItsOwnVariables) {
    expectSameOutputOnBoth(R"(배열 모음 = []
반복 정수 i = 0 부터 6 까지 2씩:
    정수 두배 = i * 2
    만약 i == 2 라면:
        추가(모음, 함수(정수 x) x)
        계속
    추가(모음, 함수(정수 x) x + i + 두배)
각각 정수 j [100, 200] 에서:
    추가(모음, 함수(정수 x) x + j)
각각 함수 f 모음 에서:
    출력(f(1))
)",
        "1\n1\n13\n101\n201\n");
}

TEST(ClosureTest, VariableSurvivesBreakReturnAndErrors) {
    expectSameOutputOnBoth(R"(배열 모음 = []
함수 담기(정수 끝낼방법):
    반복 true 동안:
        정수 값 = 끝낼방법 * 10
        추가(모음, 함수() 값)
        값 += 1
        만약 끝낼방법 == 1 라면:
            중단
        만약 끝낼방법 == 2 라면:
            리턴
        출력(1 / 0)
시도:
    담기(1)
    담기(2)
    담기(3)
실패 오류:
    정수 덮기 = 999
    출력(오류)
각각 함수 f 모음 에서:
    출력(f())
)",
        "[줄 11] 0으로 나눌 수 없습니다.\n11\n21\n31\n");
}

TEST(ClosureTest, NestedFunctionsStayInsideAndMayCallEachOther) {
    expectSameOutputOnBoth(R"(함수 짝수인가(정수 n) -> 논리:
    함수 짝(정수 k) -> 논리:
        만약 k == 0 라면:
            리턴 true
        리턴 홀(k - 1)
    함수 홀(정수 k) -> 논리:
        만약 k == 0 라면:
            리턴 false
        리턴 짝(k - 1)
    리턴 짝(n)
출력(짝수인가(10))
출력(짝수인가(7))
)",
        "true\nfalse\n");
    for (bool useVM : {true, false}) {
        auto run = runSourceFile(
            "함수 밖():\n    함수 안():\n        출력(1)\n    안()\n밖()\n안()\n", useVM, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("1\n[6행] 에러: '안'을 찾을 수 없습니다."), std::string::npos) << run.output;
    }
}

TEST(ClosureTest, SortKeyAndCallbacksSeeLiveVariables) {
    expectSameOutputOnBoth(R"(함수 세기(배열 목록) -> 정수:
    정수 횟수 = 0
    함수 확인(정수 x) -> 논리:
        횟수 += 1
        리턴 x > 1
    걸러내기(목록, 확인)
    리턴 횟수
출력(세기([1, 2, 3]))
)",
        "3\n");
}
