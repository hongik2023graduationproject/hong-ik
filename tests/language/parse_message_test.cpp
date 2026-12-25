#include "run_source_helper.h"

using test_helper::runSourceFile;

namespace {
    std::string firstLine(const std::string& source) {
        auto run = runSourceFile(source, /*useVM=*/true, TypeCheckMode::Off);
        return run.output.substr(0, run.output.find('\n'));
    }
} // namespace

TEST(ParseMessageTest, SaysWhatIsMissingInPlainKorean) {
    EXPECT_EQ(firstLine("만약 true 라면\n    출력(1)\n"), "[1행] 에러: 콜론(:)이 와야 할 자리에서 줄이 끝났습니다.");
    EXPECT_EQ(firstLine("만약 true:\n    출력(1)\n"), "[1행] 에러: '라면'이 와야 할 자리에 콜론(:)이 있습니다.");
    EXPECT_EQ(firstLine("만약 true 라면:\n출력(1)\n"), "[2행] 에러: 들여 쓴 블록이 와야 할 자리에 '출력'이 있습니다.");
    EXPECT_EQ(firstLine("정수 x = \n"), "[1행] 에러: 값이나 식이 와야 할 자리에서 줄이 끝났습니다.");
    EXPECT_EQ(firstLine("출력(1 2)\n"), "[1행] 에러: 닫는 괄호 ')'가 와야 할 자리에 '2'이(가) 있습니다.");
    EXPECT_EQ(firstLine("    출력(1)\n"), "[1행] 에러: 값이나 식이 와야 할 자리에 들여쓰기가 있습니다.");
}

TEST(ParseMessageTest, ExplainsThatAKeywordCannotBeAName) {
    EXPECT_EQ(firstLine("정수 계속 = 1\n"),
        "[1행] 에러: '계속'은 문법에 쓰는 낱말이라 이름으로 쓸 수 없습니다. 다른 이름을 쓰세요.");
}

TEST(ParseMessageTest, UnknownNamesAreExplained) {
    EXPECT_EQ(firstLine("출력(점수표)\n"),
        "[1행] 에러: '점수표'를 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.");
}

TEST(ParseMessageTest, LeavingALoopIsRejectedOutsideALoop) {
    const std::string leaving = "에러: '중단'은 반복문 안에서만 쓸 수 있습니다.";
    EXPECT_EQ(firstLine("출력(1)\n중단\n"), "[2행] " + leaving);
    EXPECT_EQ(firstLine("만약 참 라면:\n    계속\n"), "[2행] 에러: '계속'은 반복문 안에서만 쓸 수 있습니다.");
    EXPECT_EQ(firstLine("반복 정수 i = 0 부터 2 까지:\n    중단\n중단\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("반복 정수 i = 0 부터 2 까지:\n    함수 f():\n        중단\n    f()\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("클래스 점:\n    함수 f():\n        중단\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("클래스 점:\n    생성():\n        중단\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("반복 정수 i = 0 부터 2 까지:\n    함수 f = 함수() 중단\n"),
        "[2행] 에러: 값이나 식이 와야 할 자리에 '중단'이 있습니다.");
}

TEST(ParseMessageTest, ClassIsDeclaredOnlyAtTheTop) {
    const std::string onlyAtTheTop = "[2행] 에러: 클래스는 맨 바깥에서만 선언할 수 있습니다.";
    EXPECT_EQ(firstLine("함수 f():\n    클래스 B:\n        정수 x\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("만약 참 라면:\n    클래스 B:\n        정수 x\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("클래스 A:\n    클래스 B:\n        정수 x\n"), onlyAtTheTop);
}

TEST(ParseMessageTest, ImportIsAllowedOnlyAtTheTop) {
    const std::string onlyAtTheTop = "[2행] 에러: 가져오기는 맨 바깥에서만 쓸 수 있습니다.";
    EXPECT_EQ(firstLine("함수 f():\n    가져오기 \"수.hik\"\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("만약 참 라면:\n    가져오기 \"수.hik\"\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("시도:\n    가져오기 \"수.hik\"\n실패 오류:\n    출력(오류)\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("클래스 A:\n    가져오기 \"수.hik\"\n    정수 x\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("함수 f():\n    가져오기 3\n"), "[2행] 에러: 문자열이 와야 할 자리에 '3'이(가) 있습니다.");
}

TEST(ParseMessageTest, ConstructorDoesNotReturnAValue) {
    const std::string noValue = "에러: 생성자는 값을 돌려줄 수 없습니다. '리턴'만 씁니다.";
    EXPECT_EQ(firstLine("클래스 A:\n    생성():\n        리턴 1\n"), "[3행] " + noValue);
    EXPECT_EQ(firstLine("클래스 A:\n    생성():\n        반복 정수 i = 0 부터 2 까지:\n            리턴 없음\n"),
        "[4행] " + noValue);
}

TEST(ParseMessageTest, BrokenStatementIsNotBlamedOnItsPlace) {
    EXPECT_EQ(firstLine("중단 = 3\n"), "[1행] 에러: 줄 끝이 와야 할 자리에 등호(=)가 있습니다.");
    EXPECT_EQ(firstLine("계속 출력(1)\n"), "[1행] 에러: 줄 끝이 와야 할 자리에 '출력'이 있습니다.");
    EXPECT_EQ(firstLine("함수 f():\n    클래스 = 3\n"), "[2행] 에러: 이름이 와야 할 자리에 등호(=)가 있습니다.");
    EXPECT_EQ(firstLine("클래스 A:\n    생성():\n        리턴 = 3\n"),
        "[3행] 에러: 값이나 식이 와야 할 자리에 등호(=)가 있습니다.");
}

TEST(ParseMessageTest, CarelessSourceStopsBeforeRunningOnBothBackends) {
    for (const bool useVM : {true, false}) {
        EXPECT_EQ(runSourceFile("만약 거짓 라면:\n    출력(1)\n   출력(2)\n", useVM, TypeCheckMode::Off).output,
            "[3행] 에러: 들여쓰기는 공백 4칸 단위입니다. 이 줄은 3칸입니다.\n     출력(2)\n");
        EXPECT_EQ(runSourceFile("출력(1)\n/* 설명\n출력(2)\n", useVM, TypeCheckMode::Off).output,
            "[2행] 에러: 여기서 연 주석을 닫는 */가 없습니다.\n  /* 설명\n");
    }
}
