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
