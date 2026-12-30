#include "run_source_helper.h"
#include <cstdio>
#include <fstream>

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
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 3 전까지:
    반복 정수 j = 0 부터 3 전까지:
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
    반복 정수 i = 0 부터 2 전까지:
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
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 6 전까지:
    출력(i)
    i += 1
)",
        "0\n2\n4\n");
}

TEST(ControlFlowTest, FunctionInsideALoopHasItsOwnLoops) {
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 5 전까지:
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

TEST(ControlFlowTest, MatchCaseTakesObjectsOfAClass) {
    expectSameOutputOnBoth(R"(클래스 동물:
    정수 다리 = 4
클래스 고양이 < 동물:
    문자 털 = "검정"
클래스 돌:
    정수 무게 = 1
함수 종류(고양이? 대상, 튜플 밖) -> 문자:
    비교 대상:
        경우 돌:
            리턴 "돌"
        경우 고양이 만약 밖[0]:
            리턴 "밖에 있는 고양이"
        경우 동물:
            리턴 "동물"
        기본:
            리턴 "모름"
출력(종류(고양이(), (참, 1)))
출력(종류(고양이(), (거짓, 1)))
출력(종류(없음, (참, 1)))
비교 동물():
    경우 고양이:
        출력("고양이")
    경우 3:
        출력(3)
    기본:
        출력("다른 동물")
비교 고양이:
    경우 동물:
        출력("동물")
    경우 고양이:
        출력("고양이 클래스")
고양이 나비 = 고양이()
비교 나비:
    경우 고양이():
        출력("다른 객체")
    경우 나비:
        출력("같은 객체")
)",
        "밖에 있는 고양이\n동물\n모름\n다른 동물\n고양이 클래스\n같은 객체\n");
}

TEST(ControlFlowTest, ImportedClassWorksAsAMatchCase) {
    const std::string file = "match_class.hik";
    std::ofstream(file) << "클래스 점:\n    정수 x = 1\n";
    expectSameOutputOnBoth("가져오기 \"" + file + "\"\n비교 점():\n    경우 점:\n        출력(\"점\")\n", "점\n");
    std::remove(file.c_str());
}

TEST(ControlFlowTest, MatchRangeTakesOnlyNumbers) {
    const std::string message = "'경우'의 범위에는 숫자만 쓸 수 있는데 ";
    const std::string hint    = " 값이 있습니다. 다른 값은 하나씩 적습니다. (예: 경우 \"a\":)";
    for (bool useVM : {true, false}) {
        EXPECT_EQ(
            runSourceFile("비교 \"b\":\n    경우 \"b2\":\n        출력(1)\n    경우 \"a\"~\"c\":\n        출력(2)\n",
                useVM, TypeCheckMode::Off)
                .output,
            "[4행] 에러: " + message + "문자" + hint + "\n      경우 \"a\"~\"c\":\n");
        EXPECT_EQ(runSourceFile("비교 1:\n    경우 1~없음:\n        출력(1)\n", useVM, TypeCheckMode::Off).output,
            "[2행] 에러: " + message + "없음" + hint + "\n      경우 1~없음:\n");
    }
    expectSameOutputOnBoth("비교 \"b\":\n    경우 1~3:\n        출력(1)\n    기본:\n        출력(2)\n"
                           "비교 2:\n    경우 1.5~3:\n        출력(3)\n",
        "2\n3\n");
}

TEST(RangeEndTest, UntilIncludesTheEnd) {
    const std::vector<std::pair<std::string, std::string>> cases = {{"1부터 3까지", "1\n2\n3\n"},
        {"1부터 3까지 포함", "1\n2\n3\n"}, {"0부터 3 전까지", "0\n1\n2\n"}, {"0 부터 3 전 까지", "0\n1\n2\n"},
        {"3부터 1까지 -1씩", "3\n2\n1\n"}, {"3부터 1 전까지 -1씩", "3\n2\n"}, {"0부터 5까지 2씩", "0\n2\n4\n"},
        {"0부터 4 전까지 2씩", "0\n2\n"}, {"2부터 1까지", ""}, {"0부터 명단의 길이 전까지", "0\n1\n"},
        {"0부터 (1 + 1) 전까지", "0\n1\n"}, {"0부터 전까지", "0\n1\n"}, {"0부터 전 전까지", "0\n"},
        {"0부터 끝까지 전까지", "0\n1\n"}};
    for (const auto& [range, output] : cases) {
        expectSameOutputOnBoth("배열 명단 = [1, 2]\n정수 전 = 1\n정수 끝까지 = 2\n반복 정수 i = " + range
                                   + ":\n    출력(i)\n", output);
    }
}

TEST(ControlFlowTest, RangeStepCanUseNameIncludingMarker) {
    expectSameOutputOnBoth(R"(정수 포함 = 2
반복 정수 i = 1부터 5까지 (포함)씩:
    출력(i)
정수 j를 1부터 5 전까지 (포함 + 1)씩 반복:
    출력(j)
반복 정수 k = 3부터 1까지 포함 -1씩:
    출력(k)
)", "1\n3\n5\n1\n4\n3\n2\n1\n");
}
