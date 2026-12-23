// VM: 배열·사전·튜플 만들기와 인덱스, 슬라이스
#include "common/utf8.h"
#include "runtime/error_message.h"
#include "runtime/runtime_exception.h"
#include "runtime/slice_utils.h"
#include "vm/vm.h"
#include "vm/vm_internal.h"
#include <algorithm>

using namespace std;

void VM::opBuildArray() {
    uint16_t count = readUint16();
    auto array     = make_shared<Array>();
    array->elements.reserve(count);
    for (uint16_t i = 0; i < count; i++) {
        array->elements.push_back(pop().toObject());
    }
    std::reverse(array->elements.begin(), array->elements.end());
    push(VMValue::Obj(array));
}

void VM::opBuildHashMap() {
    uint16_t count = readUint16();
    auto hashmap   = make_shared<HashMap>();
    vector<pair<shared_ptr<Object>, shared_ptr<Object>>> pairs;
    for (uint16_t i = 0; i < count; i++) {
        auto value = pop().toObject();
        auto key   = pop().toObject();
        pairs.emplace_back(std::move(key), std::move(value));
    }
    for (auto it = pairs.rbegin(); it != pairs.rend(); ++it) {
        auto* strKey = dynamic_cast<String*>(it->first.get());
        if (!strKey) {
            throw RuntimeException("사전의 키는 문자열이어야 합니다.", currentLine());
        }
        hashmap->pairs[strKey->value] = it->second;
    }
    push(VMValue::Obj(hashmap));
}

void VM::opBuildTuple() {
    uint16_t count = readUint16();
    auto tuple     = make_shared<Tuple>();
    tuple->elements.reserve(count);
    // 스택은 LIFO이므로 pop 순서가 역순이다. insert(begin(),...)는 O(N²)이므로
    // push_back으로 채운 뒤 한 번에 reverse한다 (opBuildArray와 동일한 패턴).
    for (uint16_t i = 0; i < count; i++) {
        tuple->elements.push_back(pop().toObject());
    }
    std::reverse(tuple->elements.begin(), tuple->elements.end());
    push(VMValue::Obj(tuple));
}

void VM::opUnpack() {
    const uint16_t count = readUint16();
    const auto value     = pop().toObject();
    auto* tuple          = dynamic_cast<Tuple*>(value.get());
    auto* array          = dynamic_cast<Array*>(value.get());
    if (!tuple && !array) {
        throw RuntimeException(kNotUnpackableMessage, currentLine());
    }
    const auto& elements = tuple ? tuple->elements : array->elements;
    if (elements.size() != count) {
        throw RuntimeException(unpackCountMessage(elements.size(), count), currentLine());
    }
    if (tuple) {
        push(VMValue::Obj(value));
        return;
    }
    // 배열의 원소를 그 배열에 도로 담을 수 있으므로 먼저 옮겨 적는다.
    auto snapshot      = make_shared<Tuple>();
    snapshot->elements = elements;
    push(VMValue::Obj(snapshot));
}

namespace {
    // VMValue 인덱스에서 정수 추출 — INT 태그 직접, OBJECT 태그의 Integer도 수용(방어적; 정상 경로에선 안 나타남)
    bool vmIndexAsInt(const VMValue& v, long long& out) {
        if (v.isInt()) {
            out = v.asInt();
            return true;
        }
        if (v.isObject()) {
            if (auto* i = dynamic_cast<Integer*>(v.asObject().get())) {
                out = i->value;
                return true;
            }
        }
        return false;
    }
} // namespace

void VM::opIndexGet() {
    auto index      = pop();
    auto collection = pop();
    // 스칼라 인덱스의 toObject() 힙 할당 제거 (spec D4) — 태그 직접 검사, 시맨틱·메시지 불변
    Object* colObj = collection.isObject() ? collection.asObject().get() : nullptr;
    if (auto* arr = colObj ? dynamic_cast<Array*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("배열 인덱스는 정수여야 합니다.", currentLine());
        }
        long long actualIdx = idxVal;
        if (actualIdx < 0) {
            actualIdx = static_cast<long long>(arr->elements.size()) + actualIdx;
        }
        if (actualIdx < 0 || actualIdx >= static_cast<long long>(arr->elements.size())) {
            throw RuntimeException("배열의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 배열 크기 "
                                       + to_string(arr->elements.size()),
                currentLine());
        }
        push(VMValue::fromObject(arr->elements[actualIdx]));
    } else if (auto* str = colObj ? dynamic_cast<String*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("문자열 인덱스는 정수여야 합니다.", currentLine());
        }
        const auto& cps     = str->codePoints();
        long long len       = static_cast<long long>(cps.size());
        long long actualIdx = idxVal;
        if (actualIdx < 0) {
            actualIdx = len + actualIdx;
        }
        if (actualIdx < 0 || actualIdx >= len) {
            throw RuntimeException(
                "문자열의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 문자열 길이 " + to_string(len),
                currentLine());
        }
        push(VMValue::Obj(make_shared<String>(cps[actualIdx])));
    } else if (auto* hm = colObj ? dynamic_cast<HashMap*>(colObj) : nullptr) {
        String* key = index.isObject() ? dynamic_cast<String*>(index.asObject().get()) : nullptr;
        if (!key) {
            throw RuntimeException("사전 키는 문자열이어야 합니다.", currentLine());
        }
        auto it = hm->pairs.find(key->value);
        if (it == hm->pairs.end()) {
            throw RuntimeException(missingKeyMessage(key->value), currentLine());
        }
        push(VMValue::fromObject(it->second));
    } else if (auto* tup = colObj ? dynamic_cast<Tuple*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("튜플 인덱스는 정수여야 합니다.", currentLine());
        }
        const auto size           = static_cast<long long>(tup->elements.size());
        const long long actualIdx = idxVal < 0 ? idxVal + size : idxVal;
        if (actualIdx < 0 || actualIdx >= size) {
            throw RuntimeException(
                "튜플의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 튜플 크기 " + to_string(size),
                currentLine());
        }
        push(VMValue::fromObject(tup->elements[actualIdx]));
    } else {
        throw RuntimeException("인덱스 연산이 지원되지 않는 형식입니다.", currentLine());
    }
}

void VM::opIndexSet() {
    auto value      = pop();
    auto index      = pop();
    auto collection = pop();
    Object* colObj  = collection.isObject() ? collection.asObject().get() : nullptr;
    if (auto* arr = colObj ? dynamic_cast<Array*>(colObj) : nullptr) {
        long long idxVal;
        if (!vmIndexAsInt(index, idxVal)) {
            throw RuntimeException("배열 인덱스는 정수여야 합니다.", currentLine());
        }
        long long actualIdx = idxVal;
        if (actualIdx < 0) {
            actualIdx += static_cast<long long>(arr->elements.size());
        }
        if (actualIdx < 0 || actualIdx >= static_cast<long long>(arr->elements.size())) {
            throw RuntimeException("배열의 범위 밖 인덱스입니다: 인덱스 " + to_string(idxVal) + ", 배열 크기 "
                                       + to_string(arr->elements.size()),
                currentLine());
        }
        arr->elements[actualIdx] = value.toObject(); // 원소 저장은 Object — 후보 ③(별도 사이클) 전까지 유지
    } else if (auto* hm = colObj ? dynamic_cast<HashMap*>(colObj) : nullptr) {
        String* key = index.isObject() ? dynamic_cast<String*>(index.asObject().get()) : nullptr;
        if (!key) {
            throw RuntimeException("사전 키는 문자열이어야 합니다.", currentLine());
        }
        hm->pairs[key->value] = value.toObject();
    } else {
        throw RuntimeException("인덱스 대입이 지원되지 않는 형식입니다.", currentLine());
    }
    push(value);
}

void VM::opSlice() {
    uint8_t flags = readByte();
    bool hasStart = flags & 0x01;
    bool hasEnd   = flags & 0x02;

    shared_ptr<Object> endObj   = hasEnd ? pop().toObject() : nullptr;
    shared_ptr<Object> startObj = hasStart ? pop().toObject() : nullptr;
    auto collectionObj          = pop().toObject();

    long long s = 0, e = 0;
    if (auto* arr = dynamic_cast<Array*>(collectionObj.get())) {
        long long len = static_cast<long long>(arr->elements.size());
        if (const char* err = slice_utils::normalizeSliceBounds(startObj.get(), endObj.get(), len, s, e)) {
            throw RuntimeException(err, currentLine());
        }
        auto result = make_shared<Array>();
        for (long long i = s; i < e; i++) {
            result->elements.push_back(arr->elements[i]);
        }
        push(VMValue::Obj(result));
    } else if (auto* str = dynamic_cast<String*>(collectionObj.get())) {
        long long len = static_cast<long long>(utf8::codePointCount(str->value));
        if (const char* err = slice_utils::normalizeSliceBounds(startObj.get(), endObj.get(), len, s, e)) {
            throw RuntimeException(err, currentLine());
        }
        if (s >= e) {
            push(VMValue::Obj(make_shared<String>("")));
        } else {
            push(VMValue::Obj(make_shared<String>(
                utf8::substringCodePoints(str->value, static_cast<size_t>(s), static_cast<size_t>(e)))));
        }
    } else {
        throw RuntimeException("슬라이스 연산이 지원되지 않는 형식입니다.", currentLine());
    }
}
