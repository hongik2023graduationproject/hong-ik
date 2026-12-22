#ifndef RUNTIME_EXCEPTION_H
#define RUNTIME_EXCEPTION_H

#include <exception>
#include <string>

class RuntimeException : public std::exception {
private:
    std::string message;
    bool hasSource = false; // 어느 파일의 오류인지 정해졌는지

public:
    RuntimeException(const std::string& msg, long long line)
        : message(line > 0 ? ("[줄 " + std::to_string(line) + "] " + msg) : msg) {}

    explicit RuntimeException(const std::string& msg) : message(msg) {}

    const char* what() const noexcept override {
        return message.c_str();
    }

    // 오류가 난 코드의 파일을 적는다: "[줄 2] …" → "[수학.hik 줄 2] …". 실행한 파일이면 source는 비어 있다.
    // 콜백처럼 여러 파일을 오가는 호출에서는 가장 안쪽, 즉 처음 부른 것만 남는다.
    void setSource(const std::string& source) {
        if (!hasSource && !source.empty() && message.starts_with("[줄 ")) {
            message.insert(1, source + " ");
        }
        hasSource = true;
    }
};

#endif // RUNTIME_EXCEPTION_H
