#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    void expectSameErrorOnBoth(const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(run.output, expected) << (useVM ? "VM" : "트리워킹");
        }
    }
} // namespace

TEST(ErrorMessageTest, RuntimeErrorsShowTheLineAndSource) {
    expectSameErrorOnBoth("배열 a = [1]\n\n정수 b = a[5]\n",
        "[3행] 에러: 배열의 범위 밖 인덱스입니다: 인덱스 5, 배열 크기 1\n  정수 b = a[5]\n");
    expectSameErrorOnBoth("출력(1)\n출력(없는이름)\n",
        "1\n[2행] 에러: '없는이름'을 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.\n  출력(없는이름)\n");
    expectSameErrorOnBoth(
        "사전 s = {\"가\": 1}\n출력(s[\"나\"])\n", "[2행] 에러: 사전에 키 '나'가 없습니다.\n  출력(s[\"나\"])\n");
    expectSameErrorOnBoth("문자 s = \"가나\"\n출력(s[9])\n",
        "[2행] 에러: 문자열의 범위 밖 인덱스입니다: 인덱스 9, 문자열 길이 2\n  출력(s[9])\n");
}

TEST(ErrorMessageTest, ErrorInsideFunctionPointsAtTheFailingStatement) {
    expectSameErrorOnBoth(R"(함수 첫째(배열 a) -> 정수:
    정수 x = 1
    리턴 a[0]
출력(첫째([]))
)",
        "[3행] 에러: 배열의 범위 밖 인덱스입니다: 인덱스 0, 배열 크기 0\n      리턴 a[0]\n");
}

TEST(ErrorMessageTest, BuiltinErrorsShowTheLine) {
    expectSameErrorOnBoth("출력(1)\n정수 n = 정수변환(\"가\")\n",
        "1\n[2행] 에러: 문자열 '가'를 정수로 변환할 수 없습니다.\n  정수 n = 정수변환(\"가\")\n");
}

TEST(ErrorMessageTest, CaughtErrorTextIsTheSame) {
    expectSameOutputOnBoth(R"(시도:
    정수 n = 정수변환("가")
실패 오류:
    출력(오류)
시도:
    배열 a = []
    출력(a[1])
실패 오류:
    출력(오류)
)",
        "[줄 2] 문자열 '가'를 정수로 변환할 수 없습니다.\n[줄 7] 배열의 범위 밖 인덱스입니다: 인덱스 1, 배열 크기 "
        "0\n");
}

TEST(ErrorMessageTest, ErrorAfterACallPointsAtTheCaller) {
    expectSameErrorOnBoth(R"(함수 다섯() -> 정수:
    정수 x = 5
    리턴 x
출력([1][다섯()])
)",
        "[4행] 에러: 배열의 범위 밖 인덱스입니다: 인덱스 5, 배열 크기 1\n  출력([1][다섯()])\n");
}
