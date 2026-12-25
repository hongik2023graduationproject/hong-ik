#include "syntax/source.h"
#include <gtest/gtest.h>

// 파일 끝이 블록 안에서 개행 없이 끝나도 블록의 문장이 프로그램에 들어간다.
// 깨지면: 마지막 줄에 개행이 없는 파일이나 웹 입력에서 함수·반복문 본문이 조용히 사라진다.
TEST(ParseSourceTest, ClosesBlockLeftOpenAtEndOfSource) {
    auto parsed = parseSource("함수 더하기(정수 a, 정수 b) -> 정수:\n    리턴 a + b");

    ASSERT_NE(parsed.program, nullptr);
    EXPECT_TRUE(parsed.errors.empty());
    EXPECT_EQ(parsed.program->statements.size(), 1u);
}

// 파서 오류는 던지지 않고 결과에 담는다. 오류를 어떻게 알릴지는 부르는 쪽(cli·wasm·lsp)이 정한다.
// 깨지면: LSP가 첫 오류에서 멈춰 진단을 하나도 못 내거나, wasm이 오류 JSON 대신 예외로 죽는다.
TEST(ParseSourceTest, KeepsParserErrorsInResult) {
    auto parsed = parseSource("정수 = 3\n");

    EXPECT_FALSE(parsed.errors.empty());
    EXPECT_FALSE(parsed.diagnostics.empty());
}

// 깨지면: 'UTF-8(BOM)'으로 저장한 파일이 보이지 않는 글자 때문에 첫 줄에서 멈춘다.
TEST(ParseSourceTest, IgnoresOneByteOrderMarkAtTheStart) {
    const std::string mark = "\xEF\xBB\xBF";
    auto parsed            = parseSource(mark + "정수 a = 1\r\n출력(a)\r\n");
    ASSERT_TRUE(parsed.errors.empty()) << parsed.errors.front();
    EXPECT_EQ(parsed.tokens.front()->column, 0);
    EXPECT_EQ(parsed.tokens[1]->column, 3);

    EXPECT_FALSE(parseSource(mark + mark + "출력(1)\n").errors.empty());
    EXPECT_FALSE(parseSource("출력(1)\n" + mark + "출력(1)\n").errors.empty());
}
