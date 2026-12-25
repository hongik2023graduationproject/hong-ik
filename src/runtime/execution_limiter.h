#ifndef EXECUTION_LIMITER_H
#define EXECUTION_LIMITER_H

#include <chrono>
#include <stdexcept>

// 실행 시간, 루프 반복 제한 관리
class ExecutionLimiter {
public:
    // 기본값
    static constexpr long long DEFAULT_TIMEOUT_MS = 5000;      // 5초
    static constexpr long long DEFAULT_MAX_LOOP_ITERATIONS = 1000000;
    static constexpr int CHECKS_PER_CLOCK_READ = 1024;

    explicit ExecutionLimiter(
        long long timeoutMs = DEFAULT_TIMEOUT_MS,
        long long maxLoopIterations = DEFAULT_MAX_LOOP_ITERATIONS
    )
        : maxTimeoutMs(timeoutMs)
        , maxLoopIterations(maxLoopIterations)
        , loopIterationCount(0)
    {
        startTime = std::chrono::steady_clock::now();
    }

    // 실행 시간 체크
    bool isTimeoutExceeded() const {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
        return elapsed > maxTimeoutMs;
    }

    bool isTimeoutExceededOnSample() {
        if (++checksSinceClockRead < CHECKS_PER_CLOCK_READ) {
            return false;
        }
        checksSinceClockRead = 0;
        return isTimeoutExceeded();
    }

    long long getElapsedMs() const {
        auto now = std::chrono::steady_clock::now();
        return std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
    }

    // 루프 반복 추적
    void incrementLoopCounter() {
        if (++loopIterationCount > maxLoopIterations) {
            throw std::runtime_error("반복이 " + std::to_string(maxLoopIterations)
                                     + "번을 넘어 멈췄습니다. 조건이 언젠가 거짓이 되는지 확인하세요.");
        }
    }

    void resetLoopCounter() {
        loopIterationCount = 0;
    }

    long long getLoopIterationCount() const {
        return loopIterationCount;
    }

private:
    std::chrono::steady_clock::time_point startTime;
    long long maxTimeoutMs;
    long long maxLoopIterations;
    long long loopIterationCount;
    int checksSinceClockRead = 0;
};

#endif // EXECUTION_LIMITER_H
