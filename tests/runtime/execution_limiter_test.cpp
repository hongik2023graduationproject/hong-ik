#include "runtime/execution_limiter.h"
#include <gtest/gtest.h>
#include <thread>

class ExecutionLimiterTest : public ::testing::Test {};

TEST_F(ExecutionLimiterTest, DefaultValues) {
    ExecutionLimiter limiter;
    EXPECT_EQ(limiter.getLoopIterationCount(), 0);
    EXPECT_FALSE(limiter.isTimeoutExceeded());
}

TEST_F(ExecutionLimiterTest, TimeoutNotExceededImmediately) {
    ExecutionLimiter limiter(1000); // 1초
    EXPECT_FALSE(limiter.isTimeoutExceeded());
    EXPECT_TRUE(limiter.getElapsedMs() < 100);
}

TEST_F(ExecutionLimiterTest, TimeoutExceeded) {
    ExecutionLimiter limiter(1); // 1ms 타임아웃
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(limiter.isTimeoutExceeded());
}

TEST_F(ExecutionLimiterTest, LoopCounter) {
    ExecutionLimiter limiter(5000, 10); // 10회 루프 제한
    for (int i = 0; i < 10; i++) {
        EXPECT_NO_THROW(limiter.incrementLoopCounter());
    }
    EXPECT_EQ(limiter.getLoopIterationCount(), 10);
    EXPECT_THROW(limiter.incrementLoopCounter(), std::runtime_error);
}

TEST_F(ExecutionLimiterTest, LoopLimitExplainsWhyItStopped) {
    ExecutionLimiter limiter(5000, 3);
    std::string message;
    try {
        for (int i = 0; i < 4; i++) {
            limiter.incrementLoopCounter();
        }
    } catch (const std::runtime_error& e) {
        message = e.what();
    }
    EXPECT_EQ(message, "반복이 3번을 넘어 멈췄습니다. 조건이 언젠가 거짓이 되는지 확인하세요.");
}

TEST_F(ExecutionLimiterTest, LoopCounterReset) {
    ExecutionLimiter limiter(5000, 5);
    for (int i = 0; i < 5; i++) {
        limiter.incrementLoopCounter();
    }
    limiter.resetLoopCounter();
    EXPECT_EQ(limiter.getLoopIterationCount(), 0);
    EXPECT_NO_THROW(limiter.incrementLoopCounter());
}


// 제한 확인은 CHECKS_PER_CLOCK_READ번에 한 번만 시계를 읽는다. 시간이 지났어도 그 사이 확인은 넘어간다.
// 깨지면: 함수 호출·반복마다 시계를 읽어 웹 플레이그라운드의 재귀가 다시 느려지거나(피보나치 27이 약 9% 느렸다),
// 반대로 표본 확인이 영영 참이 되지 않아 시간 제한이 걸리지 않는다.
TEST(ExecutionLimiterSampleTest, ReadsClockOncePerSample) {
    ExecutionLimiter limiter(0);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));

    for (int check = 1; check < ExecutionLimiter::CHECKS_PER_CLOCK_READ; ++check) {
        ASSERT_FALSE(limiter.isTimeoutExceededOnSample()) << check;
    }
    EXPECT_TRUE(limiter.isTimeoutExceededOnSample());
}
