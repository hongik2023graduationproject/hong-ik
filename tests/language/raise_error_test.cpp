#include "run_source_helper.h"
#include <cstdio>
#include <fstream>

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

TEST(RaiseErrorTest, CaughtMessageIsExactlyWhatWasRaised) {
    expectSameOutputOnBoth(R"(정수 부족 = 300
시도:
    "잔액이 {부족}원 부족합니다"를 오류내기
실패 오류:
    출력(오류)
시도:
    오류내기("[줄 7] 그대로")
실패 오류:
    출력(오류)
시도:
    오류내기("")
실패 오류:
    출력(길이(오류))
)",
        "잔액이 300원 부족합니다\n[줄 7] 그대로\n0\n");
}

TEST(RaiseErrorTest, UncaughtErrorShowsTheLine) {
    expectSameOutputOnBoth("출력(1)\n오류내기(\"[줄 1] 안 됨\")\n출력(2)\n",
        "1\n[2행] 에러: [줄 1] 안 됨\n  오류내기(\"[줄 1] 안 됨\")\n");
}

TEST(RaiseErrorTest, OtherErrorsKeepTheirLine) {
    expectSameOutputOnBoth(R"(시도:
    출력(1 / 0)
실패 오류:
    출력(오류)
시도:
    오류내기(3)
실패 오류:
    출력(오류)
)",
        "[줄 2] 0으로 나눌 수 없습니다.\n[줄 6] 오류내기 함수의 인자는 문자열이어야 합니다.\n");
}

TEST(RaiseErrorTest, CrossesMethodsConstructorsAndCallbacks) {
    expectSameOutputOnBoth(R"(클래스 계좌:
    정수 잔액
    생성(정수 처음):
        만약 처음 < 0 라면:
            오류내기("처음 금액이 음수입니다")
        자기.잔액 = 처음
    함수 입금(정수 금액):
        만약 금액 <= 0 라면:
            오류내기("금액은 0보다 커야 합니다")
        자기.잔액 += 금액

함수 확인(정수 값) -> 정수:
    만약 값 > 1 라면:
        오류내기("{값}은 너무 큽니다")
    리턴 값

계좌 통장 = 계좌(10)
시도:
    통장.입금(-5)
실패 오류:
    출력(오류, 통장.잔액)
시도:
    계좌(-1)
실패 오류:
    출력(오류)
시도:
    매핑([1, 2, 3], 확인)
실패 오류:
    출력(오류)
시도:
    매핑(["바로"], 오류내기)
실패 오류:
    출력(오류)
)",
        "금액은 0보다 커야 합니다 10\n처음 금액이 음수입니다\n2은 너무 큽니다\n바로\n");
}

TEST(RaiseErrorTest, CaughtErrorCanBeRaisedAgain) {
    expectSameOutputOnBoth(R"(함수 읽기(문자 글) -> 정수:
    시도:
        리턴 정수변환(글)
    실패 오류:
        "읽지 못했습니다: {오류}"를 오류내기

시도:
    시도:
        오류내기("안쪽")
    실패 오류:
        오류를 오류내기
실패 오류:
    출력(오류)
읽기("가")
)",
        "안쪽\n[5행] 에러: 읽지 못했습니다: [줄 3] 문자열 '가'를 정수로 변환할 수 없습니다.\n"
        "          \"읽지 못했습니다: {오류}\"를 오류내기\n");
}

TEST(RaiseErrorTest, FunctionWithAReturnTypeMayEndByRaising) {
    expectSameOutputOnBoth(R"(함수 나누기(정수 a, 정수 b) -> 정수:
    만약 b != 0 라면:
        리턴 a / b
    오류내기("0으로 나눌 수 없습니다")

함수 미구현() -> 문자:
    리턴 오류내기("아직 만들지 않았습니다")

출력(나누기(6, 2))
시도:
    정수 몫 = 나누기(1, 0)
실패 오류:
    출력(오류)
시도:
    미구현()
실패 오류:
    출력(오류)
)",
        "3\n0으로 나눌 수 없습니다\n아직 만들지 않았습니다\n");
}

TEST(RaiseErrorTest, UserFunctionOfTheSameNameWins) {
    expectSameOutputOnBoth("함수 오류내기(문자 글):\n    출력(\"내 것: {글}\")\n\"가\"를 오류내기\n오류내기(\"나\")\n",
        "내 것: 가\n내 것: 나\n");
}

TEST(RaiseErrorTest, ImportedFileIsNamedOnlyWhenUncaught) {
    const std::string file = "raise_error_import.hik";
    std::ofstream(file) << "함수 거절():\n    오류내기(\"[줄 1] 안 됨\")\n";
    expectSameOutputOnBoth("가져오기 \"" + file + "\"\n시도:\n    거절()\n실패 오류:\n    출력(오류)\n거절()\n",
        "[줄 1] 안 됨\nError: [" + file + " 줄 2] [줄 1] 안 됨\n");
    std::remove(file.c_str());
}

TEST(RaiseErrorTest, ImportedFileIsNamedWhenItCannotBeCompiled) {
    const std::string file = "raise_error_redeclared.hik";
    std::ofstream(file) << "정수 가 = 1\n정수 가 = 2\n";
    expectSameOutputOnBoth(
        "가져오기 \"" + file + "\"\n출력(1)\n", "Error: [" + file + " 줄 2] 이미 선언된 변수명입니다: 가\n");
    std::remove(file.c_str());
}

TEST(RaiseErrorTest, LineInsideAMessageIsNotTakenForThisFile) {
    const std::string outer = "raise_error_outer.hik";
    const std::string inner = "raise_error_inner.hik";
    std::ofstream(outer) << "가져오기 \"" << inner << "\"\n";
    std::ofstream(inner) << "중단\n";
    expectSameOutputOnBoth("가져오기 \"" + outer + "\"\n",
        "Error: [" + outer + " 줄 1] 가져온 파일 " + inner
            + "에 문법 오류가 있습니다: [줄 1] '중단'은 반복문 안에서만 쓸 수 있습니다.\n");
    std::remove(outer.c_str());
    std::remove(inner.c_str());
}

TEST(RaiseErrorTest, OtherLanguagesWordsPointToIt) {
    for (const bool useVM : {true, false}) {
        for (const std::string word : {"throw", "raise"}) {
            const auto run = runSourceFile(word + " \"안 됨\"\n", useVM, TypeCheckMode::Off);
            EXPECT_NE(run.output.find("함수에 넘길 값은 괄호로 감쌉니다: 오류내기(…)"), std::string::npos)
                << run.output;
        }
    }
}
