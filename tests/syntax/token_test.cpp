#include "syntax/keywords.h"
#include "syntax/token.h"
#include <gtest/gtest.h>

// 키워드 토큰은 이름이 있다. 파스 오류 문구와 웹 하이라이트 토큰의 type 칸이 이 이름을 쓴다.
// 깨지면: 오류 문구나 하이라이트에 키워드 대신 UNKNOWN이 나온다(생산이 그랬다).
TEST(TokenTest, EveryKeywordHasName) {
    for (const auto& [text, type] : keywords()) {
        EXPECT_NE(TokenTypeToString(type), "UNKNOWN") << text;
    }
}
