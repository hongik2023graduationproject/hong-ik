#include "common/utf8.h"
#include "runtime/built_in.h"
#include "runtime/checked_int.h"
#include <algorithm>
#include <numeric>
#include <optional>
#include <stdexcept>

using namespace std;

// ===== 배열 내장함수 =====

std::shared_ptr<Object> Push::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("추가 함수는 인자를 2개 받습니다.");
    }
    if (auto array = dynamic_cast<Array*>(parameters[0].get())) {
        array->elements.push_back(parameters[1]);
        return make_shared<Null>();
    }

    throw runtime_error("추가 함수의 첫 번째 인자는 배열이어야 합니다.");
}

namespace {
    // 숫자끼리는 정수·실수를 섞어 크기로, 나머지는 글자로 비교한다.
    bool comesBefore(const Object& a, const Object& b) {
        if (a.type == ObjectType::INTEGER && b.type == ObjectType::INTEGER) {
            return static_cast<const Integer&>(a).value < static_cast<const Integer&>(b).value;
        }
        const auto isNumber = [](const Object& o) {
            return o.type == ObjectType::INTEGER || o.type == ObjectType::FLOAT;
        };
        const auto number = [](const Object& o) {
            return o.type == ObjectType::INTEGER ? static_cast<double>(static_cast<const Integer&>(o).value)
                                                 : static_cast<const Float&>(o).value;
        };
        if (isNumber(a) && isNumber(b)) {
            return number(a) < number(b);
        }
        if (isNumber(a) != isNumber(b)) {
            return isNumber(a); // 숫자를 앞에 모은다. 섞어 비교하면 순서가 앞뒤로 맞지 않을 수 있다
        }
        return const_cast<Object&>(a).ToString() < const_cast<Object&>(b).ToString();
    }
} // namespace

std::shared_ptr<Object> sortedByKeys(
    const std::vector<std::shared_ptr<Object>>& elements, const std::vector<std::shared_ptr<Object>>& keys) {
    std::vector<size_t> order(elements.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return comesBefore(*keys[a], *keys[b]); });
    auto result = make_shared<Array>();
    for (const size_t index : order) {
        result->elements.push_back(elements[index]);
    }
    return result;
}

std::shared_ptr<Object> Sort::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("정렬 함수는 인자를 1개나 2개 받습니다 (배열, 기준 함수).");
    }
    auto* arr = dynamic_cast<Array*>(parameters[0].get());
    if (!arr) {
        throw runtime_error("정렬 함수의 첫 번째 인자는 배열이어야 합니다.");
    }
    return sortedByKeys(arr->elements, arr->elements);
}

std::shared_ptr<Object> Join::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("합치기 함수는 인자를 2개 받습니다 (배열, 구분자).");
    }
    auto* array     = dynamic_cast<Array*>(parameters[0].get());
    auto* separator = dynamic_cast<String*>(parameters[1].get());
    if (!array) {
        throw runtime_error("합치기 함수의 첫 번째 인자는 배열이어야 합니다.");
    }
    if (!separator) {
        throw runtime_error("합치기 함수의 두 번째 인자는 문자열이어야 합니다.");
    }
    string joined;
    for (size_t i = 0; i < array->elements.size(); i++) {
        joined += (i > 0 ? separator->value : "") + array->elements[i]->ToString();
    }
    return make_shared<String>(joined);
}

std::shared_ptr<Object> Range::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    constexpr long long kMaxLength = 1'000'000;
    if (parameters.size() != 2 && parameters.size() != 3) {
        throw runtime_error("범위 함수는 인자를 2개나 3개 받습니다 (시작, 끝, 간격).");
    }
    long long bounds[3] = {0, 0, 1};
    for (size_t i = 0; i < parameters.size(); i++) {
        auto* integer = dynamic_cast<Integer*>(parameters[i].get());
        if (!integer) {
            throw runtime_error("범위 함수의 인자는 정수여야 합니다.");
        }
        bounds[i] = integer->value;
    }
    const auto [start, end, step] = bounds;
    if (step == 0) {
        throw runtime_error("범위 함수의 간격은 0일 수 없습니다.");
    }
    auto result = make_shared<Array>();
    for (auto value = optional<long long>(start); value && (step > 0 ? *value < end : *value > end);
        value       = checked_int::add(*value, step)) {
        if (static_cast<long long>(result->elements.size()) >= kMaxLength) {
            throw runtime_error("범위 함수는 원소를 1000000개까지 만들 수 있습니다.");
        }
        result->elements.push_back(make_shared<Integer>(*value));
    }
    return result;
}

std::shared_ptr<Object> Reverse::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("뒤집기 함수는 인자를 1개만 받습니다.");
    }
    if (auto* arr = dynamic_cast<Array*>(parameters[0].get())) {
        auto result = make_shared<Array>();
        result->elements = arr->elements;
        std::reverse(result->elements.begin(), result->elements.end());
        return result;
    }
    if (auto* str = dynamic_cast<String*>(parameters[0].get())) {
        // UTF-8 코드포인트 단위로 뒤집기
        return make_shared<String>(utf8::reverseCodePoints(str->value));
    }
    throw runtime_error("뒤집기 함수는 배열 또는 문자열만 지원합니다.");
}

std::shared_ptr<Object> Find::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("찾기 함수는 인자를 2개 받습니다 (배열, 값).");
    }
    if (auto* text = dynamic_cast<String*>(parameters[0].get())) {
        auto* part = dynamic_cast<String*>(parameters[1].get());
        if (!part) {
            throw runtime_error("문자열에서 찾을 값은 문자열이어야 합니다.");
        }
        const size_t position = text->value.find(part->value);
        return make_shared<Integer>(
            position == string::npos ? -1
                                     : static_cast<long long>(utf8::codePointCount(text->value.substr(0, position))));
    }
    auto* arr = dynamic_cast<Array*>(parameters[0].get());
    if (!arr) {
        throw runtime_error("찾기 함수의 첫 번째 인자는 배열이나 문자열이어야 합니다.");
    }

    for (size_t i = 0; i < arr->elements.size(); i++) {
        if (arr->elements[i]->ToString() == parameters[1]->ToString()
            && arr->elements[i]->type == parameters[1]->type) {
            return make_shared<Integer>(static_cast<long long>(i));
        }
    }
    return make_shared<Integer>(-1);
}

std::shared_ptr<Object> Slice::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 3) {
        throw runtime_error("조각 함수는 인자를 3개 받습니다 (배열, 시작, 끝).");
    }
    auto* arr = dynamic_cast<Array*>(parameters[0].get());
    auto* start = dynamic_cast<Integer*>(parameters[1].get());
    auto* end = dynamic_cast<Integer*>(parameters[2].get());
    if (!arr || !start || !end) {
        throw runtime_error("조각 함수의 인자 형식이 잘못되었습니다 (배열, 정수, 정수).");
    }

    long long s = start->value;
    long long e = end->value;
    long long len = static_cast<long long>(arr->elements.size());
    if (s < 0) s = 0;
    if (e > len) e = len;
    if (s >= e) return make_shared<Array>();

    auto result = make_shared<Array>();
    for (long long i = s; i < e; i++) {
        result->elements.push_back(arr->elements[i]);
    }
    return result;
}
