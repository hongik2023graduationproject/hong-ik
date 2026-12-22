#include "runtime/built_in.h"
#include "runtime/checked_int.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

using namespace std;

// ===== 수학 내장함수 =====

std::shared_ptr<Object> Abs::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("절대값 함수는 인자를 1개만 받습니다.");
    }
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        // |LLONG_MIN|은 정수 범위를 넘는다 (std::abs에 넘기면 UB).
        if (i->value == std::numeric_limits<long long>::min()) {
            throw runtime_error(checked_int::kOverflowMessage);
        }
        return make_shared<Integer>(std::abs(i->value));
    }
    if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        return make_shared<Float>(std::abs(f->value));
    }
    throw runtime_error("절대값 함수는 정수 또는 실수만 지원합니다.");
}

std::shared_ptr<Object> Sqrt::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("제곱근 함수는 인자를 1개만 받습니다.");
    }
    double val;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        val = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        val = f->value;
    } else {
        throw runtime_error("제곱근 함수는 정수 또는 실수만 지원합니다.");
    }
    if (val < 0) {
        throw runtime_error("음수의 제곱근은 구할 수 없습니다.");
    }
    return make_shared<Float>(std::sqrt(val));
}

std::shared_ptr<Object> Max::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("최대 함수는 인자를 2개 받습니다.");
    }
    if (auto* a = dynamic_cast<Integer*>(parameters[0].get())) {
        if (auto* b = dynamic_cast<Integer*>(parameters[1].get())) {
            return make_shared<Integer>(std::max(a->value, b->value));
        }
    }
    // 실수로 변환하여 비교
    double va, vb;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) va = static_cast<double>(i->value);
    else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) va = f->value;
    else throw runtime_error("최대 함수는 숫자만 지원합니다.");
    if (auto* i = dynamic_cast<Integer*>(parameters[1].get())) vb = static_cast<double>(i->value);
    else if (auto* f = dynamic_cast<Float*>(parameters[1].get())) vb = f->value;
    else throw runtime_error("최대 함수는 숫자만 지원합니다.");
    return make_shared<Float>(std::max(va, vb));
}

std::shared_ptr<Object> Min::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("최소 함수는 인자를 2개 받습니다.");
    }
    if (auto* a = dynamic_cast<Integer*>(parameters[0].get())) {
        if (auto* b = dynamic_cast<Integer*>(parameters[1].get())) {
            return make_shared<Integer>(std::min(a->value, b->value));
        }
    }
    double va, vb;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) va = static_cast<double>(i->value);
    else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) va = f->value;
    else throw runtime_error("최소 함수는 숫자만 지원합니다.");
    if (auto* i = dynamic_cast<Integer*>(parameters[1].get())) vb = static_cast<double>(i->value);
    else if (auto* f = dynamic_cast<Float*>(parameters[1].get())) vb = f->value;
    else throw runtime_error("최소 함수는 숫자만 지원합니다.");
    return make_shared<Float>(std::min(va, vb));
}

std::shared_ptr<Object> Random::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("난수 함수는 인자를 2개 받습니다 (최소, 최대).");
    }
    auto* minVal = dynamic_cast<Integer*>(parameters[0].get());
    auto* maxVal = dynamic_cast<Integer*>(parameters[1].get());
    if (!minVal || !maxVal) {
        throw runtime_error("난수 함수의 인자는 정수이어야 합니다.");
    }
    if (minVal->value > maxVal->value) {
        throw runtime_error("난수: 최소값이 최대값보다 클 수 없습니다.");
    }
    static std::mt19937 gen(std::random_device{}());
    std::uniform_int_distribution<long long> dist(minVal->value, maxVal->value);
    return make_shared<Integer>(dist(gen));
}

// ===== 삼각함수 =====

std::shared_ptr<Object> Sin::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("사인 함수는 인자를 1개만 받습니다.");
    }
    double val;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        val = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        val = f->value;
    } else {
        throw runtime_error("사인 함수는 정수 또는 실수만 지원합니다.");
    }
    return make_shared<Float>(std::sin(val));
}

std::shared_ptr<Object> Cos::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("코사인 함수는 인자를 1개만 받습니다.");
    }
    double val;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        val = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        val = f->value;
    } else {
        throw runtime_error("코사인 함수는 정수 또는 실수만 지원합니다.");
    }
    return make_shared<Float>(std::cos(val));
}

std::shared_ptr<Object> Tan::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("탄젠트 함수는 인자를 1개만 받습니다.");
    }
    double val;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        val = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        val = f->value;
    } else {
        throw runtime_error("탄젠트 함수는 정수 또는 실수만 지원합니다.");
    }
    return make_shared<Float>(std::tan(val));
}

// ===== 로그/지수 =====

std::shared_ptr<Object> Log::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("로그 함수는 인자를 1개만 받습니다.");
    }
    double val;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        val = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        val = f->value;
    } else {
        throw runtime_error("로그 함수는 정수 또는 실수만 지원합니다.");
    }
    if (val <= 0) {
        throw runtime_error("로그 함수의 인자는 양수여야 합니다.");
    }
    return make_shared<Float>(std::log10(val));
}

std::shared_ptr<Object> Ln::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("자연로그 함수는 인자를 1개만 받습니다.");
    }
    double val;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        val = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        val = f->value;
    } else {
        throw runtime_error("자연로그 함수는 정수 또는 실수만 지원합니다.");
    }
    if (val <= 0) {
        throw runtime_error("자연로그 함수의 인자는 양수여야 합니다.");
    }
    return make_shared<Float>(std::log(val));
}

std::shared_ptr<Object> Power::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("거듭제곱 함수는 인자를 2개 받습니다 (밑, 지수).");
    }
    double base, exp;
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        base = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        base = f->value;
    } else {
        throw runtime_error("거듭제곱 함수는 숫자만 지원합니다.");
    }
    if (auto* i = dynamic_cast<Integer*>(parameters[1].get())) {
        exp = static_cast<double>(i->value);
    } else if (auto* f = dynamic_cast<Float*>(parameters[1].get())) {
        exp = f->value;
    } else {
        throw runtime_error("거듭제곱 함수는 숫자만 지원합니다.");
    }
    return make_shared<Float>(std::pow(base, exp));
}

// ===== 상수 =====

std::shared_ptr<Object> Pi::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (!parameters.empty()) {
        throw runtime_error("파이 함수는 인자를 받지 않습니다.");
    }
    return make_shared<Float>(3.14159265358979323846);
}

std::shared_ptr<Object> EulerE::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (!parameters.empty()) {
        throw runtime_error("자연수e 함수는 인자를 받지 않습니다.");
    }
    return make_shared<Float>(2.71828182845904523536);
}

// ===== 반올림 계열 =====

namespace {
    // 반올림·올림·내림 결과를 정수로 바꾼다. 범위 밖·무한대·NaN이면 정수변환과 같은 오류.
    long long toIntegerOrThrow(double value) {
        if (auto converted = checked_int::fromDouble(value)) {
            return *converted;
        }
        throw runtime_error(checked_int::kFloatToIntegerMessage);
    }
} // namespace

std::shared_ptr<Object> Round::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1 && parameters.size() != 2) {
        throw runtime_error("반올림 함수는 인자를 1개나 2개 받습니다 (숫자, 소수점 아래 자릿수).");
    }
    if (parameters.size() == 2) {
        auto* digits = dynamic_cast<Integer*>(parameters[1].get());
        if (!digits || digits->value < -15 || digits->value > 15) {
            throw runtime_error("반올림 함수의 자릿수는 -15부터 15까지의 정수여야 합니다.");
        }
        double number = 0;
        if (auto* integer = dynamic_cast<Integer*>(parameters[0].get())) {
            number = static_cast<double>(integer->value);
        } else if (auto* real = dynamic_cast<Float*>(parameters[0].get())) {
            number = real->value;
        } else {
            throw runtime_error("반올림 함수는 정수 또는 실수만 지원합니다.");
        }
        // 음수 자릿수는 나눗셈으로 계산한다. 0.01 같은 배율을 곱하면 오차가 결과에 남는다.
        const double scale = std::pow(10.0, static_cast<double>(std::llabs(digits->value)));
        return make_shared<Float>(
            digits->value >= 0 ? std::round(number * scale) / scale : std::round(number / scale) * scale);
    }
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        return parameters[0];
    }
    if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        return make_shared<Integer>(toIntegerOrThrow(std::round(f->value)));
    }
    throw runtime_error("반올림 함수는 정수 또는 실수만 지원합니다.");
}

std::shared_ptr<Object> Ceil::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("올림 함수는 인자를 1개만 받습니다.");
    }
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        return parameters[0];
    }
    if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        return make_shared<Integer>(toIntegerOrThrow(std::ceil(f->value)));
    }
    throw runtime_error("올림 함수는 정수 또는 실수만 지원합니다.");
}

std::shared_ptr<Object> Floor::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("내림 함수는 인자를 1개만 받습니다.");
    }
    if (auto* i = dynamic_cast<Integer*>(parameters[0].get())) {
        return parameters[0];
    }
    if (auto* f = dynamic_cast<Float*>(parameters[0].get())) {
        return make_shared<Integer>(toIntegerOrThrow(std::floor(f->value)));
    }
    throw runtime_error("내림 함수는 정수 또는 실수만 지원합니다.");
}
