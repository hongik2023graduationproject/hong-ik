#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

TEST(ControlFlowTest, ForEachContinueSkipsOneElement) {
    expectSameOutputOnBoth(R"(각각 정수 i [1, 2, 3] 에서:
    만약 i == 2 라면:
        계속
    출력(i)
출력("끝")
)",
        "1\n3\n끝\n");
}

TEST(ControlFlowTest, ForEachBodyCanDeclareLocals) {
    expectSameOutputOnBoth(R"(함수 합(배열 목록) -> 정수:
    정수 누적 = 0
    각각 정수 i 목록 에서:
        정수 두배 = i * 2
        정수 세배 = i * 3
        누적 += 두배 + 세배
    리턴 누적
출력(합([1, 2, 3]))
)",
        "30\n");
}

TEST(ControlFlowTest, BreakDiscardsLocalsOfEveryBlockItLeaves) {
    expectSameOutputOnBoth(R"(함수 계산() -> 정수:
    정수 n = 0
    반복 n < 5 동안:
        정수 t = n * 10
        만약 t == 20 라면:
            정수 u = 7
            중단
        n += 1
    정수 r = 100
    리턴 r + n
출력(계산())
)",
        "102\n");
}

TEST(ControlFlowTest, ForEachBreakKeepsLaterLocalsIntact) {
    expectSameOutputOnBoth(R"(함수 계산() -> 정수:
    각각 정수 i [1, 2, 3] 에서:
        정수 t = i
        만약 t == 2 라면:
            중단
    정수 r = 100
    리턴 r
출력(계산())
)",
        "100\n");
}

TEST(ControlFlowTest, NestedRangeLoopsWithBreakAndContinue) {
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 3 까지:
    반복 정수 j = 0 부터 3 까지:
        정수 k = i * j
        만약 j == 1 라면:
            계속
        만약 i == 2 라면:
            중단
        출력("{i},{j},{k}")
출력("끝")
)",
        "0,0,0\n0,2,0\n1,0,0\n1,2,2\n끝\n");
}

TEST(ControlFlowTest, ContinueInsideTryInsideLoop) {
    expectSameOutputOnBoth(R"(각각 정수 i [0, 1, 2] 에서:
    시도:
        정수 a = i
        만약 a == 1 라면:
            계속
        출력(10 / a)
    실패 오류:
        출력("실패")
)",
        "실패\n5\n");
}

TEST(ControlFlowTest, EveryMatchCaseRunsAfterAnEarlierCaseReturns) {
    expectSameOutputOnBoth(R"(함수 이름(정수 n) -> 문자:
    비교 n:
        경우 1:
            리턴 "하나"
        경우 2:
            리턴 "둘"
        기본:
            리턴 "많음"
출력(이름(1))
출력(이름(2))
출력(이름(3))
)",
        "하나\n둘\n많음\n");
}

TEST(ControlFlowTest, StatementsAfterMatchRunWhenACaseReturns) {
    expectSameOutputOnBoth(R"(함수 이름(정수 n) -> 문자:
    비교 n:
        경우 1:
            리턴 "하나"
        기본:
            출력("기본")
    리턴 "뒤"
출력(이름(1))
출력(이름(2))
)",
        "하나\n기본\n뒤\n");
}

TEST(ControlFlowTest, StatementsRunAfterALoopWhoseLastRoundContinues) {
    expectSameOutputOnBoth(R"(함수 계산() -> 정수:
    반복 정수 i = 0 부터 2 까지:
        계속
    각각 정수 j [1, 2] 에서:
        계속
    정수 n = 0
    반복 n < 2 동안:
        n += 1
        계속
    출력("뒤")
    리턴 n
출력(계산())
)",
        "뒤\n2\n");
}

TEST(ControlFlowTest, ChangingTheRangeVariableMovesTheLoop) {
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 6 까지:
    출력(i)
    i += 1
)",
        "0\n2\n4\n");
}

TEST(ControlFlowTest, FunctionInsideALoopHasItsOwnLoops) {
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 5 까지:
    함수 첫짝수(배열 목록) -> 정수:
        각각 정수 값 목록 에서:
            만약 값 % 2 == 1 라면:
                계속
            리턴 값
        리턴 -1
    만약 i == 1 라면:
        계속
    출력(첫짝수([1, i, 8]))
    비교 i:
        경우 2:
            중단
)",
        "0\n2\n");
}

// 없음을 먼저 걸러 내는 프로그램은 strict 타입 검사를 통과하고 두 엔진에서 똑같이 돈다.
TEST(ControlFlowTest, LeavingEarlyOnNothing) {
    test_helper::expectSameOutputOnBoth(R"(함수 다음수(정수? n) -> 정수:
    만약 n == 없음 || n < 0 라면:
        리턴 0
    리턴 n + 1
출력(다음수(3), 다음수(없음), 다음수(-1))
각각 정수? 점수 [90, 없음, 70] 에서:
    만약 점수 == 없음 라면:
        계속
    만약 점수 != 없음 && 점수 > 80 라면:
        출력(점수 + 1)
)",
        "4 0 0\n91\n");
}
