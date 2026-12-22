#include "common/josa.h"
#include "runtime/built_in.h"
#include "runtime/checked_int.h"
#include <stdexcept>
#include <string>

using namespace std;

// ===== 타입 변환 내장함수 =====

namespace {
    // 앞뒤 공백 말고 다른 글자가 남으면 변환하지 않는다 ("12abc"가 12가 되지 않게).
    template <typename Parse>
    auto parseWhole(const string& text, Parse parse) {
        size_t end        = 0;
        const auto number = parse(text, end);
        if (text.find_first_not_of(" \t\r\n", end) != string::npos) {
            throw invalid_argument("숫자 뒤에 다른 글자가 있습니다.");
        }
        return number;
    }
} // namespace

std::shared_ptr<Object> TypeOf::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("타입 함수는 인자를 1개만 받습니다.");
    }

    switch (parameters[0]->type) {
    case ObjectType::INTEGER: return make_shared<String>("정수");
    case ObjectType::FLOAT: return make_shared<String>("실수");
    case ObjectType::BOOLEAN: return make_shared<String>("논리");
    case ObjectType::STRING: return make_shared<String>("문자");
    case ObjectType::ARRAY: return make_shared<String>("배열");
    case ObjectType::HASH_MAP: return make_shared<String>("사전");
    case ObjectType::FUNCTION: return make_shared<String>("함수");
    case ObjectType::BUILTIN_FUNCTION: return make_shared<String>("내장함수");
    case ObjectType::NULL_OBJ: return make_shared<String>("없음");
    case ObjectType::TUPLE: return make_shared<String>("튜플");
    case ObjectType::CLASS_DEF: return make_shared<String>("클래스");
    case ObjectType::INSTANCE: return make_shared<String>("인스턴스");
    case ObjectType::GENERATOR:
        return make_shared<String>("제너레이터");
    default: return make_shared<String>("알수없음");
    }
}

std::shared_ptr<Object> ToInteger::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("정수변환 함수는 인자를 1개만 받습니다.");
    }

    if (auto integer = dynamic_cast<Integer*>(parameters[0].get())) {
        return parameters[0];
    }
    if (auto float_obj = dynamic_cast<Float*>(parameters[0].get())) {
        if (auto converted = checked_int::fromDouble(float_obj->value)) {
            return make_shared<Integer>(*converted);
        }
        throw runtime_error(checked_int::kFloatToIntegerMessage);
    }
    if (auto str = dynamic_cast<String*>(parameters[0].get())) {
        try {
            return make_shared<Integer>(
                parseWhole(str->value, [](const string& text, size_t& end) { return stoll(text, &end); }));
        } catch (...) {
            throw runtime_error(
                "문자열 " + withJosa("'" + str->value + "'", "을", "를") + " 정수로 변환할 수 없습니다.");
        }
    }
    if (auto boolean = dynamic_cast<Boolean*>(parameters[0].get())) {
        return make_shared<Integer>(boolean->value ? 1 : 0);
    }

    throw runtime_error("정수변환이 지원되지 않는 타입입니다.");
}

std::shared_ptr<Object> ToFloat::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("실수변환 함수는 인자를 1개만 받습니다.");
    }

    if (auto float_obj = dynamic_cast<Float*>(parameters[0].get())) {
        return parameters[0];
    }
    if (auto integer = dynamic_cast<Integer*>(parameters[0].get())) {
        return make_shared<Float>(static_cast<double>(integer->value));
    }
    if (auto str = dynamic_cast<String*>(parameters[0].get())) {
        try {
            return make_shared<Float>(
                parseWhole(str->value, [](const string& text, size_t& end) { return stod(text, &end); }));
        } catch (...) {
            throw runtime_error(
                "문자열 " + withJosa("'" + str->value + "'", "을", "를") + " 실수로 변환할 수 없습니다.");
        }
    }

    throw runtime_error("실수변환이 지원되지 않는 타입입니다.");
}

std::shared_ptr<Object> ToString_::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("문자변환 함수는 인자를 1개만 받습니다.");
    }

    return make_shared<String>(parameters[0]->ToString());
}
