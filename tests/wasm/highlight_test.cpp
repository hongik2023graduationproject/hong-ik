#include "wasm/highlight.h"
#include <gtest/gtest.h>

class HighlighterTest : public ::testing::Test {};

TEST_F(HighlighterTest, GetTokensSimpleExpression) {
    auto result = Highlighter::GetTokens("1 + 2\n");
    EXPECT_TRUE(result.success);
    EXPECT_GE(result.tokens.size(), 3u); // 1, +, 2
}

TEST_F(HighlighterTest, GetTokensKeyword) {
    auto result = Highlighter::GetTokens("만약 true 라면:\n");
    EXPECT_TRUE(result.success);

    bool foundKeyword = false;
    for (const auto& t : result.tokens) {
        if (t.value == "만약" && t.semanticType == "keyword") {
            foundKeyword = true;
            break;
        }
    }
    EXPECT_TRUE(foundKeyword);
}

TEST_F(HighlighterTest, SemanticTypeNumber) {
    auto result = Highlighter::GetTokens("42\n");
    EXPECT_TRUE(result.success);
    ASSERT_GE(result.tokens.size(), 1u);
    EXPECT_EQ(result.tokens[0].semanticType, "number");
    EXPECT_EQ(result.tokens[0].value, "42");
}

TEST_F(HighlighterTest, SemanticTypeFloat) {
    auto result = Highlighter::GetTokens("3.14\n");
    EXPECT_TRUE(result.success);
    ASSERT_GE(result.tokens.size(), 1u);
    EXPECT_EQ(result.tokens[0].semanticType, "number");
}

TEST_F(HighlighterTest, SemanticTypeString) {
    auto result = Highlighter::GetTokens("\"hello\"\n");
    EXPECT_TRUE(result.success);
    ASSERT_GE(result.tokens.size(), 1u);
    EXPECT_EQ(result.tokens[0].semanticType, "string");
}

TEST_F(HighlighterTest, SemanticTypeBoolean) {
    auto result = Highlighter::GetTokens("true\n");
    EXPECT_TRUE(result.success);
    ASSERT_GE(result.tokens.size(), 1u);
    EXPECT_EQ(result.tokens[0].semanticType, "boolean");
}

TEST_F(HighlighterTest, SemanticTypeBuiltin) {
    auto result = Highlighter::GetTokens("출력\n");
    EXPECT_TRUE(result.success);
    ASSERT_GE(result.tokens.size(), 1u);
    EXPECT_EQ(result.tokens[0].semanticType, "builtin");
}

TEST_F(HighlighterTest, SemanticTypeVariable) {
    auto result = Highlighter::GetTokens("변수명\n");
    EXPECT_TRUE(result.success);
    ASSERT_GE(result.tokens.size(), 1u);
    EXPECT_EQ(result.tokens[0].semanticType, "variable");
}

TEST_F(HighlighterTest, SemanticTypeOperator) {
    auto result = Highlighter::GetTokens("1 + 2\n");
    EXPECT_TRUE(result.success);

    bool foundOperator = false;
    for (const auto& t : result.tokens) {
        if (t.value == "+" && t.semanticType == "operator") {
            foundOperator = true;
            break;
        }
    }
    EXPECT_TRUE(foundOperator);
}

TEST_F(HighlighterTest, SemanticTypePunctuation) {
    auto result = Highlighter::GetTokens("()\n");
    EXPECT_TRUE(result.success);

    bool foundPunct = false;
    for (const auto& t : result.tokens) {
        if (t.value == "(" && t.semanticType == "punctuation") {
            foundPunct = true;
            break;
        }
    }
    EXPECT_TRUE(foundPunct);
}

TEST_F(HighlighterTest, FiltersOutNewlineAndBlockTokens) {
    auto result = Highlighter::GetTokens("1\n2\n");
    EXPECT_TRUE(result.success);

    for (const auto& t : result.tokens) {
        EXPECT_NE(t.type, "NEW_LINE");
        EXPECT_NE(t.type, "START_BLOCK");
        EXPECT_NE(t.type, "END_BLOCK");
    }
}

TEST_F(HighlighterTest, TokensToJson) {
    auto result = Highlighter::GetTokens("42\n");
    EXPECT_TRUE(result.success);

    std::string json = Highlighter::TokensToJson(result.tokens);
    EXPECT_NE(json.find("\"tokens\":["), std::string::npos);
    EXPECT_NE(json.find("\"value\":\"42\""), std::string::npos);
    EXPECT_NE(json.find("\"semanticType\":\"number\""), std::string::npos);
}

TEST_F(HighlighterTest, EmptyInput) {
    auto result = Highlighter::GetTokens("\n");
    EXPECT_TRUE(result.success);
    // 빈 입력 (개행만) 이면 유의미한 토큰 없음
}

TEST_F(HighlighterTest, MultipleTokenTypes) {
    auto result = Highlighter::GetTokens("정수 x = 10\n");
    EXPECT_TRUE(result.success);
    EXPECT_GE(result.tokens.size(), 4u); // 정수, x, =, 10

    // 각 타입 확인
    EXPECT_EQ(result.tokens[0].semanticType, "keyword");   // 정수
    EXPECT_EQ(result.tokens[1].semanticType, "variable");   // x
    EXPECT_EQ(result.tokens[2].semanticType, "operator");   // =
    EXPECT_EQ(result.tokens[3].semanticType, "number");     // 10
}

