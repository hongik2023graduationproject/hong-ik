#include "common/josa.h"
#include <gtest/gtest.h>

TEST(JosaTest, FollowsTheFinalConsonant) {
    EXPECT_EQ(withJosa("이름", "이", "가"), "이름이");
    EXPECT_EQ(withJosa("'나이'", "을", "를"), "'나이'를");
    EXPECT_EQ(withJosa("닫는 괄호", "이", "가"), "닫는 괄호가");
    EXPECT_EQ(withJosa("콜론(:)", "이", "가"), "콜론(:)이");
}

TEST(JosaTest, WritesBothWhenTheWordDoesNotEndInHangul) {
    EXPECT_EQ(withJosa("'x'", "을", "를"), "'x'을(를)");
    EXPECT_EQ(withJosa("", "이", "가"), "이(가)");
}
