#ifndef RUNTIME_EXCEPTION_H
#define RUNTIME_EXCEPTION_H

#include <exception>
#include <string>

class RuntimeException : public std::exception {
private:
    std::string message;

public:
    RuntimeException(const std::string& msg, long long line)
        : message(line > 0 ? ("[줄 " + std::to_string(line) + "] " + msg) : msg) {}

    explicit RuntimeException(const std::string& msg) : message(msg) {}

    const char* what() const noexcept override {
        return message.c_str();
    }
};

#endif // RUNTIME_EXCEPTION_H
