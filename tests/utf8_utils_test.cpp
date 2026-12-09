#include "util/utf8_utils.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>

using Strings = std::vector<std::string>;

// 렉서와 문자열 내장 함수가 쓰는 글자 단위. 한글·영문·기호·개행이 한 글자씩 나뉜다.
// 깨지면: 한글 식별자가 바이트 조각으로 갈려 렉서가 모르는 문자 오류를 내고, 길이·자르기 결과가 틀린다.
TEST(Utf8Test, ToCodePointsSplitsKoreanAsciiAndNewlines) {
    EXPECT_EQ(utf8::toCodePoints("가나 a+\nb"), (Strings{"가", "나", " ", "a", "+", "\n", "b"}));
    EXPECT_TRUE(utf8::toCodePoints("").empty());
}

// 끝이 잘린 UTF-8 바이트는 버리지 않고 마지막 글자로 남긴다.
// 깨지면: 잘린 파일을 읽은 문자열의 끝 바이트가 조용히 사라지고, 렉서는 잘못된 입력을 알리지 못한다.
TEST(Utf8Test, KeepsTruncatedTailAsLastCharacter) {
    const std::string truncated = std::string("가") + "\xEB\x82";

    EXPECT_EQ(utf8::toCodePoints(truncated), (Strings{"가", "\xEB\x82"}));
    EXPECT_EQ(utf8::codePointCount(truncated), 2u);
    EXPECT_EQ(utf8::nthCodePoint(truncated, 1), "\xEB\x82");
}

// 세기·n번째·뒤집기·자르기가 같은 글자 단위를 쓴다.
// 깨지면: 길이(…)와 인덱스·자르기 결과가 서로 어긋나 범위 오류가 난다.
TEST(Utf8Test, CountIndexReverseAndSubstringAgree) {
    const std::string text = "홍익a대";

    EXPECT_EQ(utf8::codePointCount(text), 4u);
    EXPECT_EQ(utf8::nthCodePoint(text, 2), "a");
    EXPECT_THROW(utf8::nthCodePoint(text, 4), std::out_of_range);
    EXPECT_EQ(utf8::reverseCodePoints(text), "대a익홍");
    EXPECT_EQ(utf8::substringCodePoints(text, 1, 3), "익a");
    EXPECT_EQ(utf8::substringCodePoints(text, 3, 10), "대");
    EXPECT_EQ(utf8::substringCodePoints(text, 4, 10), "");
}
