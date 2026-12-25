#include "cli/command_line.h"
#include "run_source_helper.h"
#include <gtest/gtest.h>

using test_helper::runSourceFile;

namespace {

    struct CommandResult {
        int exitCode = 0;
        std::string output;
        std::string errors;
    };

    CommandResult run(const std::vector<std::string>& arguments) {
        CommandResult result;
        testing::internal::CaptureStdout();
        testing::internal::CaptureStderr();
        result.exitCode = runCommandLine(arguments);
        result.output   = testing::internal::GetCapturedStdout();
        result.errors   = testing::internal::GetCapturedStderr();
        return result;
    }

} // namespace

// 깨지면: 스크립트와 CI가 홍익 프로그램의 실패를 성공으로 안다.
TEST(ExitCodeTest, FailedProgramsReturnOneOnBothBackends) {
    const std::vector<std::string> failing = {
        "출력(\"앞\")\n정수 x = 1 / 0\n", // 실행 오류
        "정수 x = ;\n", // 문법 오류
        "정수 x = @\n", // 읽을 수 없는 글자
        "오류내기(\"그만\")\n", // 직접 낸 오류
        "가져오기 \"없는 파일.hik\"\n", // 가져오기 실패
        "함수 f() -> 정수:\n    리턴 f()\nf()\n", // 끝없는 재귀
    };
    for (const auto& source : failing) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(result.exitCode, 1) << (useVM ? "VM" : "트리워킹") << "\n" << source << result.output;
            EXPECT_NE(result.output, "") << source;
        }
    }
}

TEST(ExitCodeTest, FinishedProgramsReturnZeroOnBothBackends) {
    const std::vector<std::string> finishing = {
        "출력(1)\n",
        "",
        "// 주석만\n",
        "시도:\n    정수 x = 1 / 0\n실패 문제:\n    출력(문제)\n",
        "거짓\n",
    };
    for (const auto& source : finishing) {
        for (const bool useVM : {true, false}) {
            EXPECT_EQ(runSourceFile(source, useVM, TypeCheckMode::Off).exitCode, 0) << source;
        }
    }
}

TEST(ExitCodeTest, TypeWarningsDoNotFailButStrictErrorsDo) {
    const std::string source = "배열 점수 = [3, 1]\n점수를 정렬\n출력(점수)\n";
    const auto warned        = runSourceFile(source, /*useVM=*/true, TypeCheckMode::Warn);
    EXPECT_EQ(warned.exitCode, 0);
    EXPECT_NE(warned.typeDiagnostics.find("type-warning[TC701]"), std::string::npos) << warned.typeDiagnostics;

    const auto refused = runSourceFile(source, /*useVM=*/true, TypeCheckMode::Strict);
    EXPECT_EQ(refused.exitCode, 1);
    EXPECT_EQ(refused.output, "");
    EXPECT_NE(refused.typeDiagnostics.find("type-error[TC701]"), std::string::npos) << refused.typeDiagnostics;
}

TEST(CommandLineTest, MissingFileFails) {
    for (const auto& arguments : std::vector<std::vector<std::string>>{{"없는.hik"}, {"--eval", "없는.hik"}}) {
        const auto result = run(arguments);
        EXPECT_EQ(result.exitCode, 1);
        EXPECT_EQ(result.output, "Error: cannot open file: 없는.hik\n");
    }
}

TEST(CommandLineTest, FolderIsNotAProgram) {
    const std::string folder = std::filesystem::temp_directory_path().string();
    const auto result        = run({folder});
    EXPECT_EQ(result.exitCode, 1);
    EXPECT_EQ(result.output, "Error: cannot open file: " + folder + "\n");
}

// 깨지면: 폴더를 빈 파일로 읽어, 잘못 적은 경로가 성공으로 끝난다.
TEST(ExitCodeTest, FolderInsideProgramCannotBeOpened) {
    for (const std::string source : {"가져오기 \".\"\n", "출력(파일읽기(\".\"))\n"}) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(source, useVM);
            EXPECT_EQ(result.exitCode, 1) << source;
            EXPECT_NE(result.output.find("[1행] 에러: 파일을 열 수 없습니다: .\n"), std::string::npos) << result.output;
        }
    }
}

// 깨지면: 스크립트가 빈 변수를 넘겼을 때 REPL이 열리고 0으로 끝난다.
TEST(CommandLineTest, EmptyFileNameFails) {
    for (const auto& arguments : std::vector<std::vector<std::string>>{{""}, {"--eval", ""}}) {
        const auto result = run(arguments);
        EXPECT_EQ(result.exitCode, 1);
        EXPECT_EQ(result.output, "Error: cannot open file: \n");
    }
}

// 깨지면: 앞에 적은 파일이 실행되지 않았는데도 0으로 끝난다.
TEST(CommandLineTest, SecondFileIsRefusedBeforeRunning) {
    const std::string folder = HONGIK_GOLDEN_FIXTURES_DIR;
    const auto result        = run({folder + "/error_undefined.hik", folder + "/arith_basic.hik"});
    EXPECT_EQ(result.exitCode, 1);
    EXPECT_EQ(result.output, "");
    EXPECT_NE(result.errors.find("파일은 하나만 적습니다"), std::string::npos) << result.errors;
}

TEST(CommandLineTest, HelpListsEveryOption) {
    const auto result = run({"--help"});
    EXPECT_EQ(result.exitCode, 0);
    EXPECT_EQ(result.errors, "");
    for (const std::string option : {"--eval", "--vm", "--type-check=", "--help", "종료하기"}) {
        EXPECT_NE(result.output.find(option), std::string::npos) << option << "\n" << result.output;
    }
}

// 깨지면: --evl처럼 잘못 적은 옵션이 말없이 VM으로 돈다.
TEST(CommandLineTest, UnknownOptionIsRefusedBeforeRunning) {
    for (const std::string option : {"--evl", "--type-check", "--eval=1"}) {
        const auto result = run({option, std::string(HONGIK_GOLDEN_FIXTURES_DIR) + "/arith_basic.hik"});
        EXPECT_EQ(result.exitCode, 1) << option;
        EXPECT_EQ(result.output, "") << option;
        EXPECT_NE(result.errors.find("알 수 없는 옵션: " + option), std::string::npos) << result.errors;
        EXPECT_NE(result.errors.find("--help"), std::string::npos) << result.errors;
    }
}

TEST(CommandLineTest, UnknownTypeCheckModeIsRefused) {
    const auto result = run({"--type-check=loose", std::string(HONGIK_GOLDEN_FIXTURES_DIR) + "/arith_basic.hik"});
    EXPECT_EQ(result.exitCode, 1);
    EXPECT_EQ(result.output, "");
    EXPECT_NE(result.errors.find("알 수 없는 --type-check 값: loose"), std::string::npos) << result.errors;
}

TEST(CommandLineTest, KnownOptionsStillRunTheFile) {
    const std::string file = std::string(HONGIK_GOLDEN_FIXTURES_DIR) + "/arith_basic.hik";
    const auto expected    = run({file});
    EXPECT_EQ(expected.exitCode, 0);
    EXPECT_NE(expected.output, "");
    for (const std::string option : {"--vm", "--eval", "--type-check=off", "--type-check=warn"}) {
        const auto result = run({option, file});
        EXPECT_EQ(result.exitCode, 0) << option;
        EXPECT_EQ(result.output, expected.output) << option;
    }
}
