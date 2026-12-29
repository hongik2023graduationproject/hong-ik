#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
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

TEST(UnpackTest, SwapsVariables) {
    expectSameOutputOnBoth("정수 a = 1\n정수 b = 2\na, b = b, a\n출력(a, b)\n", "2 1\n");
    expectSameOutputOnBoth("함수 f():\n    정수 a = 1\n    정수 b = 2\n    정수 c = 3\n    a, b, c = c, a, b\n"
                           "    출력(a, b, c)\nf()\n",
        "3 1 2\n");
}

TEST(UnpackTest, SwapsElementsAndFields) {
    expectSameOutputOnBoth("배열 수 = [1, 2, 3]\n수[0], 수[-1] = 수[-1], 수[0]\n출력(수)\n", "[3, 2, 1]\n");
    expectSameOutputOnBoth("배열 수 = [1, 2]\n수[1], 수[0] = 수\n출력(수)\n", "[2, 1]\n");
    expectSameOutputOnBoth(
        "클래스 점:\n    정수 x\n    정수 y\n    생성(정수 x, 정수 y):\n"
        "        자기.x, 자기.y = x, y\n    함수 뒤집기():\n        자기.x, 자기.y = 자기.y, 자기.x\n"
        "점 p = 점(1, 2)\np.뒤집기()\n출력(p.x, p.y)\np.x, p.y = 7, 8\n출력(p.x, p.y)\n",
        "2 1\n7 8\n");
}

TEST(UnpackTest, DeclaresFromAReturnedTuple) {
    const std::string divide = "함수 나누기(정수 a, 정수 b) -> 튜플:\n    리턴 (a / b, a % b)\n";
    expectSameOutputOnBoth(divide + "정수 몫, 정수 나머지 = 나누기(17, 5)\n출력(몫, 나머지)\n", "3 2\n");
    expectSameOutputOnBoth(
        divide
            + "함수 f():\n    정수 앞 = 1\n    정수 몫, 정수 나머지 = 나누기(17, 5)\n    정수 뒤 = 9\n"
              "    함수 안() -> 정수:\n        리턴 몫 * 10 + 나머지\n    출력(앞, 안(), 뒤)\nf()\n",
        "1 32 9\n");
    expectSameOutputOnBoth(
        "문자 이름, 정수? 나이 = \"세종\", 없음\n이름, 나이 = [\"이순신\", 54]\n출력(이름, 나이)\n", "이순신 54\n");
}

TEST(UnpackTest, WorksInsideLoopsAndGlobalFunctions) {
    expectSameOutputOnBoth(
        "정수 a = 0\n정수 b = 1\n반복 정수 i = 0 부터 5 전까지:\n    a, b = b, a + b\n"
        "    정수 둘, 문자 말 = a * 2, \"!\"\n    만약 i == 3 라면:\n        계속\n    출력(둘, 말)\n",
        "2 !\n2 !\n4 !\n10 !\n");
    expectSameOutputOnBoth("정수 횟수 = 0\n정수 합 = 0\n함수 더하기(정수 n):\n    횟수, 합 = 횟수 + 1, 합 + n\n"
                           "더하기(3)\n더하기(4)\n출력(횟수, 합)\n",
        "2 7\n");
}

TEST(UnpackTest, EvaluatesValuesBeforeAssigningAndTargetsLeftToRight) {
    expectSameOutputOnBoth("정수 i = 0\n배열 수 = [0, 0]\ni, 수[i] = 1, 5\n출력(i, 수)\n", "1 [0, 5]\n");
    expectSameOutputOnBoth(
        "정수 a = 0\n정수 b = 0\n배열 수 = [0, 0]\n함수 자리() -> 정수:\n    a, b = 1, 1\n    리턴 a\n"
        "수[자리()], 수[0] = 8, 9\n출력(수)\n",
        "[9, 8]\n");
}

TEST(UnpackTest, MismatchesAreExplained) {
    expectError("정수 a, 정수 b = 1, 2, 3\n", "[1행] 에러: 값은 3개인데 받을 자리는 2개입니다.");
    expectError("정수 a, 정수 b = [1]\n", "[1행] 에러: 값은 1개인데 받을 자리는 2개입니다.");
    expectError("정수 a, 정수 b = 3\n", "[1행] 에러: 여러 자리에 나눠 담을 수 있는 값은 튜플과 배열입니다.");
    expectError(
        "정수 a, 문자 b = 1, 2\n", "[1행] 에러: 'b'은(는) 문자인데 정수 값을 넣었습니다. 문자변환(값)으로 바꾸세요.");
}

TEST(UnpackTest, MalformedListsAreExplained) {
    expectError("정수 a, b = 1, 2\n",
        "[1행] 에러: 여러 변수를 한 번에 선언할 때는 이름마다 타입을 적습니다. (예: 정수 가, 정수 나 = 1, 2)");
    expectError("출력(1), 출력(2)\n", "[1행] 에러: ','의 왼쪽에는 변수, 인덱스, 필드만 올 수 있습니다.");
    expectError("정수 a = 1\na, 3 = 1, 2\n", "[2행] 에러: '='의 왼쪽에는 변수, 인덱스, 필드만 올 수 있습니다.");
}

TEST(UnpackTest, FailedAssignmentInsideTryLeavesTheRestWorking) {
    expectSameOutputOnBoth("함수 f():\n    정수 a = 1\n    시도:\n        배열 수 = [1]\n        수[0], 수[9] = 3, 4\n"
                           "    실패 오류:\n        출력(\"실패\")\n    정수 b = 2\n    출력(a, b)\nf()\n",
        "실패\n1 2\n");
}
