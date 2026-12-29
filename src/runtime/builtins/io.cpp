#include "runtime/path_utils.h"
#include "runtime/built_in.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace std;

// ===== I/O 내장함수 =====

std::shared_ptr<Object> Print::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    string output;
    for (size_t i = 0; i < parameters.size(); i++) {
        output += parameters[i]->ToString();

        if (i < parameters.size() - 1) {
            output += " ";
        }
    }
    output += "\n";

    // IOContext가 있으면 사용, 없으면 기본 cout 사용
    if (ioCtx && ioCtx->print) {
        ioCtx->print(output);
    } else {
        cout << output;
    }

    return make_shared<Null>();
}

std::shared_ptr<Object> Input::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() > 1) {
        throw runtime_error("입력 함수는 인자를 0개 또는 1개 받습니다.");
    }

    string prompt;
    if (parameters.size() == 1) {
        if (auto str = dynamic_cast<String*>(parameters[0].get())) {
            prompt = str->value;
        }
    }

    // IOContext가 있으면 사용, 없으면 기본 getline 사용
    string input;
    if (ioCtx && ioCtx->input) {
        input = ioCtx->input(prompt);
    } else {
        if (!prompt.empty()) {
            cout << prompt;
        }
        getline(cin, input);
    }
    return make_shared<String>(input);
}

std::shared_ptr<Object> FileExists::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("파일존재 함수는 경로 하나를 받습니다.");
    }
    const auto* path = dynamic_cast<String*>(parameters[0].get());
    if (!path) {
        throw runtime_error("파일존재 함수의 경로는 문자열이어야 합니다.");
    }
    if (const char* message = path_utils::userPathError(path->value)) {
        throw runtime_error(message);
    }
    if (ioCtx) {
        if (!ioCtx->fileExists) {
            throw runtime_error("현재 실행 환경은 파일 존재 확인을 지원하지 않습니다.");
        }
        return make_shared<Boolean>(ioCtx->fileExists(path->value));
    }
    return make_shared<Boolean>(filesystem::is_regular_file(path->value));
}

std::shared_ptr<Object> FileRead::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("파일읽기 함수는 인자를 1개 받습니다.");
    }

    auto* filename = dynamic_cast<String*>(parameters[0].get());
    if (!filename) {
        throw runtime_error("파일읽기 함수의 인자는 문자열(파일 경로)이어야 합니다.");
    }

    // IOContext가 있으면 사용, 없으면 기본 파일 I/O 사용
    if (ioCtx && ioCtx->fileRead) {
        string content = ioCtx->fileRead(filename->value);
        return make_shared<String>(content);
    }

    // 기본 파일 I/O
    // 경로 탐색 방지 (완전한 샌드박스는 아님)
    if (const char* pathError = path_utils::userPathError(filename->value)) {
        throw runtime_error(pathError);
    }

    ifstream file(filename->value);
    if (!file.is_open() || std::filesystem::is_directory(filename->value)) {
        throw runtime_error("파일을 열 수 없습니다: " + filename->value);
    }

    stringstream buffer;
    buffer << file.rdbuf();
    return make_shared<String>(buffer.str());
}

std::shared_ptr<Object> FileWrite::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (parameters.size() != 2) {
        throw runtime_error("파일쓰기 함수는 인자를 2개 받습니다 (파일 경로, 내용).");
    }

    auto* filename = dynamic_cast<String*>(parameters[0].get());
    if (!filename) {
        throw runtime_error("파일쓰기 함수의 첫 번째 인자는 문자열(파일 경로)이어야 합니다.");
    }
    auto* content = dynamic_cast<String*>(parameters[1].get());
    if (!content) {
        throw runtime_error("파일쓰기 함수의 두 번째 인자는 문자열(내용)이어야 합니다.");
    }

    // IOContext가 있으면 사용, 없으면 기본 파일 I/O 사용
    if (ioCtx && ioCtx->fileWrite) {
        ioCtx->fileWrite(filename->value, content->value);
        return make_shared<Null>();
    }

    // 기본 파일 I/O
    // 경로 탐색 방지 (완전한 샌드박스는 아님)
    if (const char* pathError = path_utils::userPathError(filename->value)) {
        throw runtime_error(pathError);
    }

    ofstream file(filename->value);
    if (!file.is_open()) {
        throw runtime_error("파일을 열 수 없습니다: " + filename->value);
    }

    file << content->value;
    return make_shared<Null>();
}
