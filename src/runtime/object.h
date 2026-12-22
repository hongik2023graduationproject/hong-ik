#ifndef OBJECT_H
#define OBJECT_H

#include "common/utf8.h"
#include "runtime/object_type.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/statements.h"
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
        return value ? "true" : "false";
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
            codePointCache_ = utf8::toCodePoints(value);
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

    ReturnValue() {
        type = ObjectType::RETURN_VALUE;
    }

    std::string ToString() override {
        return value ? value->ToString() : "";
    }
};

class Function final : public Object {
public:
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
        std::string s = "함수: ";
        return s;
    }
};

class Array final : public Object {
public:
    std::vector<std::shared_ptr<Object>> elements;

    Array() {
        type = ObjectType::ARRAY;
    }

    std::string ToString() override {
        std::string s = "[";
        for (size_t i = 0; i < elements.size(); i++) {
            if (i > 0) s += ", ";
            s += elements[i]->ToString();
        }
        s += "]";
        return s;
    }
};

class HashMap final : public Object {
public:
    std::map<std::string, std::shared_ptr<Object>> pairs;

    HashMap() {
        type = ObjectType::HASH_MAP;
    }

    std::string ToString() override {
        std::string s = "{";
        size_t i = 0;
        for (auto& [key, value] : pairs) {
            if (i > 0) s += ", ";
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
    std::vector<std::shared_ptr<Token>> parameterTypes;
    std::shared_ptr<Token> returnType;

    Builtin() {
        type = ObjectType::BUILTIN_FUNCTION;
    }

    std::string ToString() override {
        return "";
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

    std::string ToString() override {
        std::string s = "(";
        for (size_t i = 0; i < elements.size(); i++) {
            if (i > 0) s += ", ";
            s += elements[i]->ToString();
        }
        s += ")";
        return s;
    }
};

class ClassDef : public Object {
public:
    std::string name;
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

class YieldSignal final : public Object {
public:
    std::shared_ptr<Object> value;

    YieldSignal(std::shared_ptr<Object> value) : value(std::move(value)) {
        type = ObjectType::GENERATOR;
    }

    std::string ToString() override {
        return value ? value->ToString() : "";
    }
};

class GeneratorObject final : public Object {
public:
    std::vector<std::shared_ptr<Object>> values;
    size_t index = 0;

    GeneratorObject() {
        type = ObjectType::GENERATOR;
    }

    bool hasNext() const {
        return index < values.size();
    }

    std::shared_ptr<Object> next() {
        if (index < values.size()) {
            return values[index++];
        }
        return nullptr;
    }

    std::string ToString() override {
        return "제너레이터";
    }
};

#endif // OBJECT_H
