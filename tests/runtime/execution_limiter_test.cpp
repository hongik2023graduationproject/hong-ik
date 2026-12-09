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

TEST_F(ExecutionLimiterTest, LoopCounterReset) {
    ExecutionLimiter limiter(5000, 5);
    for (int i = 0; i < 5; i++) {
        limiter.incrementLoopCounter();
    }
    limiter.resetLoopCounter();
    EXPECT_EQ(limiter.getLoopIterationCount(), 0);
    EXPECT_NO_THROW(limiter.incrementLoopCounter());
}

