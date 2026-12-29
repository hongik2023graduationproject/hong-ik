#ifndef BUILT_IN_H
#define BUILT_IN_H

#include "runtime/io_interface.h"
#include "runtime/object.h"

class Length : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Print : public Builtin {
    IOContext* ioCtx = nullptr;

public:
    Print(IOContext* ctx = nullptr) : ioCtx(ctx) {}
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Push : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class TypeOf : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class ToInteger : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class ToFloat : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class ToString_ : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class RaiseError : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Input : public Builtin {
    IOContext* ioCtx = nullptr;

public:
    Input(IOContext* ctx = nullptr) : ioCtx(ctx) {}
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Keys : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Contains : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class MapSet : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Remove : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
    std::string particleCallError(const Object& first) const override;
};

class FileExists : public Builtin {
    IOContext* ioCtx;

public:
    explicit FileExists(IOContext* ctx) : ioCtx(ctx) {}
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class FileRead : public Builtin {
    IOContext* ioCtx = nullptr;

public:
    FileRead(IOContext* ctx = nullptr) : ioCtx(ctx) {}
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class FileWrite : public Builtin {
    IOContext* ioCtx = nullptr;

public:
    FileWrite(IOContext* ctx = nullptr) : ioCtx(ctx) {}
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 수학 내장함수
class Abs : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Sqrt : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Max : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Min : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Sum : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Now : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Random : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 삼각함수
class Sin : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Cos : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Tan : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 로그/지수
class Log : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Ln : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Power : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 상수
class Pi : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class EulerE : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 반올림 계열
class Round : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Ceil : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Floor : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 문자열 내장함수
class Split : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class ToUpper : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class ToLower : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Replace : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Trim : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class StartsWith : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class EndsWith : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Repeat : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Pad : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class PadStart : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Substring : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 배열 내장함수
class Sort : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Reverse : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Find : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Join : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Range : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class Values : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// 정렬·최대·최소가 쓰는 순서. 숫자끼리는 크기로, 나머지는 글자로 비교한다.
bool comesBefore(const Object& a, const Object& b);

// 정렬(배열, 기준함수)의 뒷부분. keys[i]는 elements[i]에 기준함수를 적용한 값이고, 같은 값끼리는 순서를 지킨다.
std::shared_ptr<Object> sortedByKeys(
    const std::vector<std::shared_ptr<Object>>& elements, const std::vector<std::shared_ptr<Object>>& keys);

class Slice : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

// JSON 내장함수
class JsonParse : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

class JsonSerialize : public Builtin {
    std::shared_ptr<Object> function(const std::vector<std::shared_ptr<Object>>& parameters) override;
};

#endif // BUILT_IN_H
