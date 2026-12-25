#ifndef OBJECT_H
#define OBJECT_H

#include "common/utf8.h"
#include "runtime/object_type.h"
#include "runtime/ordered_map.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/statements.h"
#include <algorithm>
#include <charconv>
#include <map>
#include <memory>
#include <string>
#include <vector>

// 전방 선언, 순환 참조가 발생해 전방 선언 사용
class Environment;


class Object {
public:
    virtual ~Object() = default;

    ObjectType type;

    virtual std::string ToString() = 0;
};

class Integer final : public Object {
public:
    Integer(long long value) : value(value) {
        type = ObjectType::INTEGER;
    }

    long long value;

    std::string ToString() override {
        return std::to_string(value);
    }
};

class Float final : public Object {
public:
    Float(double value) : value(value) {
        type = ObjectType::FLOAT;
    }

    double value;

    std::string ToString() override {
        // 다시 읽으면 같은 값이 되는 가장 짧은 표기. 정수와 구분되도록 소수점이 없으면 ".0"을 붙인다.
        char buffer[32];
        const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value).ptr;
        std::string s(buffer, end);
        if (s.find_first_not_of("-0123456789") == std::string::npos) {
            s += ".0";
        }
        return s;
    }
};

class Boolean final : public Object {
public:
    Boolean(bool value) : value(value) {
        type = ObjectType::BOOLEAN;
    }

    bool value;

    std::string ToString() override {
        return value ? "참" : "거짓";
    }
};

class String final : public Object {
public:
    String(std::string value) : value(std::move(value)) {
        type = ObjectType::STRING;
    }

    std::string value;

    const std::vector<std::string>& codePoints() const {
        if (!codePointCacheValid_) {
            codePointCache_      = utf8::toCodePoints(value);
            codePointCacheValid_ = true;
        }
        return codePointCache_;
    }

    std::string ToString() override {
        return value;
    }

private:
    mutable std::vector<std::string> codePointCache_;
    mutable bool codePointCacheValid_ = false;
};

class ReturnValue final : public Object {
public:
    std::shared_ptr<Object> value = nullptr;
    long long line                = 0; // '리턴'을 적은 줄

    ReturnValue() {
        type = ObjectType::RETURN_VALUE;
    }

    std::string ToString() override {
        return value ? value->ToString() : "";
    }
};

class Function final : public Object {
public:
    std::string name; // 람다면 빈 문자열
    std::string source; // 가져온 파일의 이름. 실행한 파일이면 빈 문자열
    std::vector<std::shared_ptr<Token>> parameterTypes;
    std::vector<std::shared_ptr<IdentifierExpression>> parameters;
    std::vector<std::shared_ptr<Expression>> defaultValues;
    std::vector<bool> parameterOptionals;
    std::shared_ptr<BlockStatement> body;
    std::shared_ptr<Environment> env;
    std::shared_ptr<Token> returnType;
    bool returnTypeOptional = false;

    Function() {
        type = ObjectType::FUNCTION;
    }

    std::string ToString() override {
        return name.empty() ? "<함수>" : "<함수 " + name + ">";
    }
};

// 긴 연결 리스트처럼 깊게 이어진 값이 사라질 때 소멸자가 서로를 부르며 스택을 다 쓰지 않도록, 안쪽 값을 줄 세워
// 하나씩 놓는다. 컬렉션과 환경의 소멸자가 자기 안의 값을 넘긴다.
class ReleaseQueue {
public:
    static void add(std::shared_ptr<Object>& value) {
        if (value && value.use_count() == 1 && mayNest(value->type)) {
            pending().push_back(std::move(value));
        }
    }
    static void drain() {
        thread_local bool draining = false;
        if (draining) {
            return; // 바깥에서 비우는 중이다. 거기서 이어서 놓는다
        }
        draining = true;
        while (!pending().empty()) {
            const auto value = std::move(pending().back());
            pending().pop_back();
        }
        draining = false;
    }

private:
    static bool mayNest(ObjectType type) {
        return type == ObjectType::ARRAY || type == ObjectType::TUPLE || type == ObjectType::HASH_MAP
            || type == ObjectType::INSTANCE || type == ObjectType::FUNCTION;
    }
    static std::vector<std::shared_ptr<Object>>& pending() {
        thread_local std::vector<std::shared_ptr<Object>> values;
        return values;
    }
};

// 값을 글자로 바꾸는 동안 지금 바꾸고 있는 컬렉션들을 기억한다. 자기 자신을 담은 배열도 끝없이 파고들지 않는다.
class PrintScope {
public:
    explicit PrintScope(const Object* object) : object_(object) {
        auto& active = activeObjects();
        isRepeated_  = std::find(active.begin(), active.end(), object) != active.end();
        active.push_back(object_);
    }
    ~PrintScope() {
        activeObjects().pop_back();
    }
    PrintScope(const PrintScope&)            = delete;
    PrintScope& operator=(const PrintScope&) = delete;

    bool isRepeated() const {
        return isRepeated_;
    }

private:
    static std::vector<const Object*>& activeObjects() {
        thread_local std::vector<const Object*> objects;
        return objects;
    }
    const Object* object_;
    bool isRepeated_;
};

class Array final : public Object {
public:
    std::vector<std::shared_ptr<Object>> elements;

    Array() {
        type = ObjectType::ARRAY;
    }
    ~Array() override {
        for (auto& element : elements) {
            ReleaseQueue::add(element);
        }
        ReleaseQueue::drain();
    }

    static std::shared_ptr<Array> joined(const Array& left, const Array& right) {
        auto array      = std::make_shared<Array>();
        array->elements = left.elements;
        array->elements.insert(array->elements.end(), right.elements.begin(), right.elements.end());
        return array;
    }

    std::string ToString() override {
        const PrintScope scope(this);
        if (scope.isRepeated()) {
            return "[...]";
        }
        std::string s = "[";
        for (size_t i = 0; i < elements.size(); i++) {
            if (i > 0) {
                s += ", ";
            }
            s += elements[i]->ToString();
        }
        s += "]";
        return s;
    }
};

class HashMap final : public Object {
public:
    OrderedMap<std::shared_ptr<Object>> pairs;

    HashMap() {
        type = ObjectType::HASH_MAP;
    }
    ~HashMap() override {
        pairs.forEachValue([](auto& value) { ReleaseQueue::add(value); });
        ReleaseQueue::drain();
    }

    std::string ToString() override {
        const PrintScope scope(this);
        if (scope.isRepeated()) {
            return "{...}";
        }
        std::string s = "{";
        size_t i      = 0;
        for (auto& [key, value] : pairs) {
            if (i > 0) {
                s += ", ";
            }
            s += "\"" + key + "\": " + value->ToString();
            i++;
        }
        s += "}";
        return s;
    }
};

class Builtin : public Object {
public:
    virtual std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& args) = 0;
    // 조사로 부르면 다른 뜻으로 읽히는 첫 인자일 때의 오류 문장(배열에서 1을 삭제). 불러도 되면 빈 문자열
    virtual std::string particleCallError(const Object& /*first*/) const {
        return "";
    }
    std::vector<std::shared_ptr<Token>> parameterTypes;
    std::shared_ptr<Token> returnType;

    Builtin() {
        type = ObjectType::BUILTIN_FUNCTION;
    }

    std::string ToString() override {
        return "<내장함수>";
    }
};

class BreakSignal final : public Object {
public:
    BreakSignal() {
        type = ObjectType::BREAK_SIGNAL;
    }

    std::string ToString() override {
        return "";
    }
};

class ContinueSignal final : public Object {
public:
    ContinueSignal() {
        type = ObjectType::CONTINUE_SIGNAL;
    }

    std::string ToString() override {
        return "";
    }
};

class Null final : public Object {
public:
    Null() {
        type = ObjectType::NULL_OBJ;
    }

    std::string ToString() override {
        return "없음";
    }
};

class Tuple final : public Object {
public:
    std::vector<std::shared_ptr<Object>> elements;

    Tuple() {
        type = ObjectType::TUPLE;
    }
    ~Tuple() override {
        for (auto& element : elements) {
            ReleaseQueue::add(element);
        }
        ReleaseQueue::drain();
    }

    std::string ToString() override {
        const PrintScope scope(this);
        if (scope.isRepeated()) {
            return "(...)";
        }
        std::string s = "(";
        for (size_t i = 0; i < elements.size(); i++) {
            if (i > 0) {
                s += ", ";
            }
            s += elements[i]->ToString();
        }
        s += ")";
        return s;
    }
};

class ClassDef : public Object {
public:
    std::string name;
    std::string source; // 생성자를 적은 파일 (Function::source와 같다)
    std::vector<std::shared_ptr<Token>> fieldTypes;
    std::vector<std::string> fieldNames;
    std::vector<std::shared_ptr<Token>> constructorParamTypes;
    std::vector<std::shared_ptr<IdentifierExpression>> constructorParams;
    std::vector<bool> constructorParamOptionals;
    std::vector<std::shared_ptr<Expression>> constructorDefaults;
    std::shared_ptr<BlockStatement> constructorBody;
    struct FieldType {
        std::string typeName;
        bool optional = false;
    };
    std::map<std::string, FieldType> declaredFields; // 물려받은 필드 포함
    struct FieldDefault {
        std::string field;
        std::shared_ptr<Expression> value; // 기본값이 없으면 nullptr
        long long line;
        std::string source; // 필드를 적은 파일
        const ClassDef* owner; // 필드를 적은 클래스
    };
    std::vector<FieldDefault> fieldDefaults; // 평가기가 계산할 순서. 물려받은 필드가 앞에 온다
    std::vector<std::shared_ptr<Function>> methods;
    std::vector<std::string> methodNames;
    std::shared_ptr<Environment> env;
    std::shared_ptr<ClassDef> parent;

    ClassDef() {
        type = ObjectType::CLASS_DEF;
    }

    void declareFields(const ClassStatement& statement) {
        for (size_t i = 0; i < statement.fieldNames.size(); i++) {
            declaredFields[statement.fieldNames[i]] = {statement.fieldTypes[i]->text, statement.fieldOptionals[i]};
        }
    }

    std::string ToString() override {
        return "클래스 " + name;
    }
};

class Instance final : public Object {
public:
    std::shared_ptr<ClassDef> classDef;
    std::shared_ptr<Environment> fields;
    std::shared_ptr<Instance> self; // 평가기의 '부모': 클래스만 한 단계 위로 보는 인스턴스일 때 원래 객체

    Instance() {
        type = ObjectType::INSTANCE;
    }

    // 자기 클래스이거나 조상 클래스의 이름인지
    bool isA(const std::string& className) const {
        for (const ClassDef* def = classDef.get(); def; def = def->parent.get()) {
            if (def->name == className) {
                return true;
            }
        }
        return false;
    }

    std::string ToString() override {
        return classDef->name + " 인스턴스";
    }
};

#endif // OBJECT_H
