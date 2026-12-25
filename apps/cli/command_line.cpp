#include "cli/command_line.h"

#include "cli/repl.h"
#include <iostream>
#include <optional>

namespace {

    constexpr const char* kHelp = R"(사용법: HongIk [옵션] [파일.hik]

파일을 적으면 그 파일을 실행합니다.
파일을 적지 않으면 입력한 문장을 바로 실행합니다. '종료하기'를 입력하면 끝납니다.

옵션:
  --eval               바이트코드 VM 대신 트리워킹 인터프리터로 실행합니다.
  --type-check=off     타입을 검사하지 않고 실행합니다.
  --type-check=warn    타입 오류를 알리고 실행합니다. (기본)
  --type-check=strict  타입 오류가 있으면 실행하지 않습니다.
  --vm                 바이트코드 VM으로 실행합니다. (기본)
  --help               이 도움말을 보여 줍니다.

파일을 끝까지 실행하면 종료 코드가 0, 오류로 멈추면 1입니다.
)";

} // namespace

int runCommandLine(const std::vector<std::string>& arguments) {
    const std::string typeCheckOption = "--type-check=";
    bool useVM                        = true;
    TypeCheckMode typeCheckMode       = TypeCheckMode::Warn;
    std::optional<std::string> filename;

    for (const auto& argument : arguments) {
        if (argument == "--help") {
            std::cout << kHelp;
            return 0;
        }
        if (argument == "--vm") {
            useVM = true;
        } else if (argument == "--eval") {
            useVM = false;
        } else if (argument.starts_with(typeCheckOption)) {
            const std::string mode = argument.substr(typeCheckOption.size());
            if (mode == "off") {
                typeCheckMode = TypeCheckMode::Off;
            } else if (mode == "warn") {
                typeCheckMode = TypeCheckMode::Warn;
            } else if (mode == "strict") {
                typeCheckMode = TypeCheckMode::Strict;
            } else {
                std::cerr << "알 수 없는 --type-check 값: " << mode << " (off|warn|strict)" << std::endl;
                return 1;
            }
        } else if (argument.starts_with("--")) {
            std::cerr << "알 수 없는 옵션: " << argument << " (쓸 수 있는 옵션은 --help로 봅니다)" << std::endl;
            return 1;
        } else if (filename) {
            std::cerr << "파일은 하나만 적습니다: " << *filename << ", " << argument << std::endl;
            return 1;
        } else {
            filename = argument;
        }
    }

    Repl repl(useVM, typeCheckMode);
    if (!filename) {
        repl.Run();
        return 0;
    }
    return repl.FileMode(*filename);
}
