#include "common/utf8.h"
#include "runtime/built_in.h"
#include "runtime/equality.h"
#include "runtime/error_message.h"
#include <stdexcept>

using namespace std;

// ===== 컬렉션 내장함수 (문자열/배열/사전 공통) =====

std::shared_ptr<Object> Length::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("길이 함수는 인자를 1개만 받습니다.");
    }

    if (auto str = dynamic_cast<String*>(parameters[0].get())) {
        return make_shared<Integer>(utf8::codePointCount(str->value));
    }
    if (auto array = dynamic_cast<Array*>(parameters[0].get())) {
        return make_shared<Integer>(array->elements.size());
    }
    if (auto hashmap = dynamic_cast<HashMap*>(parameters[0].get())) {
        return make_shared<Integer>(hashmap->pairs.size());
    }
    if (auto tuple = dynamic_cast<Tuple*>(parameters[0].get())) {
        return make_shared<Integer>(tuple->elements.size());
    }

    throw runtime_error("길이 함수는 문자열, 배열, 튜플 또는 사전만 지원합니다.");
}

std::shared_ptr<Object> Keys::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("키목록 함수는 인자를 1개만 받습니다.");
    }

    auto* hashmap = dynamic_cast<HashMap*>(parameters[0].get());
    if (!hashmap) {
        throw runtime_error("키목록 함수의 인자는 사전이어야 합니다.");
    }

    auto array = make_shared<Array>();
    for (auto& [key, _] : hashmap->pairs) {
        array->elements.push_back(make_shared<String>(key));
    }
    return array;
}

std::shared_ptr<Object> Values::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("값목록 함수는 인자를 1개만 받습니다.");
    }
    auto* hashmap = dynamic_cast<HashMap*>(parameters[0].get());
    if (!hashmap) {
        throw runtime_error("값목록 함수의 인자는 사전이어야 합니다.");
    }
    auto array = make_shared<Array>();
    for (auto& [_, value] : hashmap->pairs) {
        array->elements.push_back(value);
    }
    return array;
}

std::shared_ptr<Object> Contains::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("포함 함수는 인자를 2개 받습니다.");
    }

    if (auto* hashmap = dynamic_cast<HashMap*>(parameters[0].get())) {
        auto* key = dynamic_cast<String*>(parameters[1].get());
        if (!key) {
            throw runtime_error(kDictionaryKeyMessage);
        }
        return make_shared<Boolean>(hashmap->pairs.contains(key->value));
    }
    auto* array = dynamic_cast<Array*>(parameters[0].get());
    auto* tuple = dynamic_cast<Tuple*>(parameters[0].get());
    if (array || tuple) {
        for (auto& elem : array ? array->elements : tuple->elements) {
            if (valuesEqual(*elem, *parameters[1])) {
                return make_shared<Boolean>(true);
            }
        }
        return make_shared<Boolean>(false);
    }
    if (auto* str = dynamic_cast<String*>(parameters[0].get())) {
        auto* substr = dynamic_cast<String*>(parameters[1].get());
        if (!substr) {
            throw runtime_error("문자열 포함 검사는 문자열 인자가 필요합니다.");
        }
        return make_shared<Boolean>(str->value.find(substr->value) != string::npos);
    }

    throw runtime_error("포함 함수는 사전, 배열, 튜플 또는 문자열만 지원합니다.");
}

std::shared_ptr<Object> MapSet::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 3) {
        throw runtime_error("설정 함수는 인자를 3개 받습니다 (사전, 키, 값).");
    }

    auto* hashmap = dynamic_cast<HashMap*>(parameters[0].get());
    if (!hashmap) {
        throw runtime_error("설정 함수의 첫 번째 인자는 사전이어야 합니다.");
    }
    auto* key = dynamic_cast<String*>(parameters[1].get());
    if (!key) {
        throw runtime_error(kDictionaryKeyMessage);
    }
    hashmap->pairs[key->value] = parameters[2];
    return make_shared<Null>();
}

std::shared_ptr<Object> Remove::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("삭제 함수는 인자를 2개 받습니다.");
    }

    if (auto* hashmap = dynamic_cast<HashMap*>(parameters[0].get())) {
        auto* key = dynamic_cast<String*>(parameters[1].get());
        if (!key) {
            throw runtime_error(kDictionaryKeyMessage);
        }
        hashmap->pairs.erase(key->value);
        return make_shared<Null>();
    }
    if (auto* array = dynamic_cast<Array*>(parameters[0].get())) {
        auto* index = dynamic_cast<Integer*>(parameters[1].get());
        if (!index) {
            throw runtime_error("배열 삭제의 두 번째 인자는 정수(인덱스)이어야 합니다.");
        }
        if (index->value < 0 || index->value >= static_cast<long long>(array->elements.size())) {
            throw runtime_error(indexRangeMessage("배열", index->value, array->elements.size())
                                + (index->value < 0 ? ". 삭제는 음수 인덱스를 받지 않습니다." : ""));
        }
        array->elements.erase(array->elements.begin() + index->value);
        return make_shared<Null>();
    }

    throw runtime_error("삭제 함수는 사전 또는 배열만 지원합니다.");
}

std::string Remove::particleCallError(const Object& first) const {
    return first.type == ObjectType::ARRAY
             ? "배열에는 '삭제'를 조사로 부를 수 없습니다. 자리로 지우려면 삭제(배열, 인덱스), "
               "값으로 지우려면 삭제(배열, 찾기(배열, 값))으로 씁니다."
             : "";
}
