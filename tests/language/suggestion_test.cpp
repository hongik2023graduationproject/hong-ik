#include "common/similar_name.h"
#include "run_source_helper.h"

using test_helper::runSourceFile;

namespace {
    void expectError(const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(run.output.substr(0, run.output.find('\n')), expected)
                << (useVM ? "VM\n" : "트리워킹\n") << source;
        }
    }
} // namespace

TEST(SuggestionTest, MistypedNamesPointToTheClosestOne) {
    expectError("출럭(1)\n", "[1행] 에러: '출럭'을 찾을 수 없습니다. '출력'을 쓰려던 건가요?");
    expectError("정수 나이 = 3\n출력(나아)\n", "[2행] 에러: '나아'를 찾을 수 없습니다. '나이'를 쓰려던 건가요?");
    expectError("함수 f(정수 점수):\n    정수 평균 = 점수\n    출력(평근)\nf(1)\n",
        "[3행] 에러: '평근'을 찾을 수 없습니다. '평균'을 쓰려던 건가요?");
}

TEST(SuggestionTest, UnrelatedOrShortNamesAreNotGuessed) {
    expectError(
        "출력(점수표)\n", "[1행] 에러: '점수표'를 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.");
    expectError(
        "정수 가 = 1\n출력(나)\n", "[2행] 에러: '나'를 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.");
    EXPECT_EQ(similar_name::closest("나이", {"나이"}), "");
}

TEST(SuggestionTest, WordsFromOtherLanguagesAreTranslated) {
    expectError("print(1)\n", "[1행] 에러: 'print'을(를) 찾을 수 없습니다. '출력'을 쓰려던 건가요?");
    expectError("출력(True)\n", "[1행] 에러: 'True'을(를) 찾을 수 없습니다. '참'을 쓰려던 건가요?");
    expectError(
        "if 참 라면:\n    출력(1)\n", "[1행] 에러: 줄 끝이 와야 할 자리에 '참'이 있습니다. '만약'을 쓰려던 건가요?");
    expectError("int x = 3\n", "[1행] 에러: 'int' 대신 '정수'를 쓰세요.");
}

TEST(SuggestionTest, AssignmentWithoutATypeShowsHowToDeclare) {
    expectError("나이 = 3\n",
        "[1행] 에러: '나이'는 선언한 적이 없는 변수입니다. 처음 쓸 때는 '정수 나이 = …'처럼 타입을 앞에 적습니다.");
    expectError("이름 = \"세종\"\n",
        "[1행] 에러: '이름'은 선언한 적이 없는 변수입니다. 처음 쓸 때는 '문자 이름 = …'처럼 타입을 앞에 적습니다.");
    expectError(
        "정수 점수 = 1\n전수 = 2\n", "[2행] 에러: '전수'는 선언한 적이 없는 변수입니다. '점수'를 쓰려던 건가요?");
}

TEST(SuggestionTest, CommonSyntaxSlipsAreExplained) {
    expectError("정수 a = 1\n만약 a = 1 라면:\n    출력(a)\n",
        "[2행] 에러: '라면'이 와야 할 자리에 등호(=)가 있습니다. 같은지 견줄 때는 '=='를 씁니다.");
    expectError(
        "출력 1\n", "[1행] 에러: 줄 끝이 와야 할 자리에 '1'이(가) 있습니다. 함수에 넘길 값은 괄호로 감쌉니다: 출력(…)");
    expectError(
        "출력(“안녕”)\n", "[1행] 에러: 알 수 없는 문자 '“'가 입력되었습니다. 문자열은 곧은 큰따옴표(\")로 감쌉니다.");
    expectError(
        "출력（1）\n", "[1행] 에러: 알 수 없는 문자 '（'가 입력되었습니다. 전각 문자입니다. '('로 바꿔 쓰세요.");
    expectError("출력(1)\n출력(\"안녕)\n출력(2)\n", "[2행] 에러: 여기서 연 문자열을 닫는 따옴표(\")가 없습니다.");
    expectError("출력(\"나이: \" + 3)\n", "[1행] 에러: 문자 + 정수: 좌항과 우항의 타입을 연산할 수 없습니다. 글자로 "
                                          "이으려면 문자변환(값)이나 \"{값}\"을 쓰세요.");
}

TEST(SuggestionTest, ArgumentCountSaysHowMany) {
    expectError("함수 더하기(정수 a, 정수 b = 1):\n    출력(a)\n더하기()\n",
        "[3행] 에러: 함수 '더하기'는 인자를 1~2개 받는데 0개를 넘겼습니다.");
    expectError("클래스 점:\n    정수 x\n    생성(정수 x):\n        자기.x = x\n점()\n",
        "[5행] 에러: '점' 생성자는 인자를 1개 받는데 0개를 넘겼습니다.");
}

TEST(SumTest, AddsNumbers) {
    test_helper::expectSameOutputOnBoth(
        "출력(합계([1, 2, 3]), 합계([1, 2.5]), 합계([]))\n정수 합계 = 5\n출력(합계)\n", "6 3.5 0\n5\n");
    expectError("합계([\"가\"])\n", "[1행] 에러: 합계 함수는 숫자로만 된 배열을 받습니다.");
    expectError("합계([9223372036854775807, 1])\n", "[1행] 에러: 정수 연산 결과가 범위를 넘었습니다.");
}
