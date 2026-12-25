#ifndef RUNTIME_EXCEPTION_H
#define RUNTIME_EXCEPTION_H

#include <exception>
#include <stdexcept>
#include <string>

// '오류내기'로 낸 오류. 두 백엔드가 부른 줄을 붙여 RuntimeException으로 바꾼다.
class RaisedError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

class RuntimeException : public std::exception {
private:
    std::string place; // 줄 2, 수학.hik 줄 2
    std::string body;
    std::string message;
    bool raised    = false; // '오류내기'로 낸 오류인지
    bool hasSource = false; // 어느 파일의 오류인지 정해졌는지

    void compose() {
        message = place.empty() ? body : "[" + place + "] " + body;
    }

public:
    RuntimeException(const std::string& msg, long long line)
        : place(line > 0 ? "줄 " + std::to_string(line) : ""), body(msg) {
        compose();
    }

    explicit RuntimeException(const std::string& msg) : RuntimeException(msg, 0) {}

    // 내장 함수의 오류에 부른 줄을 붙인다.
    RuntimeException(const std::exception& error, long long line) : RuntimeException(std::string(error.what()), line) {
        raised = dynamic_cast<const RaisedError*>(&error) != nullptr;
    }

    const char* what() const noexcept override {
        return message.c_str();
    }

    // '실패'가 받는 문장. '오류내기'로 낸 문장은 줄을 붙이지 않고 그대로 넘긴다.
    const std::string& caughtMessage() const {
        return raised ? body : message;
    }

    // 오류가 난 코드의 파일을 적는다: "[줄 2] …" → "[수학.hik 줄 2] …". 실행한 파일이면 source는 비어 있다.
    // 콜백처럼 여러 파일을 오가는 호출에서는 가장 안쪽, 즉 처음 부른 것만 남는다.
    void setSource(const std::string& source) {
        if (!hasSource && !source.empty() && !place.empty()) {
            place = source + " " + place;
            compose();
        }
        hasSource = true;
    }
};

#endif // RUNTIME_EXCEPTION_H
