#include "run_source_helper.h"
#include <algorithm>
#include <cstdio>
#include <fstream>

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    void expectSameErrorOnBoth(const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(run.output, expected) << (useVM ? "VM" : "트리워킹");
        }
    }

    // 마지막 줄에서 오류가 나는 소스의 오류 문장만 견준다.
    void expectLastLineError(const std::string& source, const std::string& message) {
        const auto lines = std::count(source.begin(), source.end(), '\n') + 1;
        const auto start = source.rfind('\n') + 1;
        expectSameErrorOnBoth(
            source, "[" + std::to_string(lines) + "행] 에러: " + message + "\n  " + source.substr(start) + "\n");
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

TEST(ErrorMessageTest, WrongTypeInADeclarationNamesTheVariableAndTheFix) {
    expectLastLineError("정수 나이 = \"12\"", "'나이'는 정수인데 문자 값을 넣었습니다. 정수변환(값)으로 바꾸세요.");
    expectLastLineError("정수 수 = 3.5", "'수'는 정수인데 실수 값을 넣었습니다. 정수변환(값)으로 바꾸세요.");
    expectLastLineError("정수 수 = 참", "'수'는 정수인데 논리 값을 넣었습니다. 정수변환(값)으로 바꾸세요.");
    expectLastLineError(
        "실수 값 = 3", "'값'은 실수인데 정수 값을 넣었습니다. 3.0처럼 적거나 실수변환(값)으로 바꾸세요.");
    expectLastLineError("실수 값 = \"3.5\"", "'값'은 실수인데 문자 값을 넣었습니다. 실수변환(값)으로 바꾸세요.");
    expectLastLineError("문자 글 = 3", "'글'은 문자인데 정수 값을 넣었습니다. 문자변환(값)으로 바꾸세요.");
    expectLastLineError("배열 명단 = 3", "'명단'은 배열인데 정수 값을 넣었습니다.");
    expectLastLineError("실수 둘레 = 파이",
        "'둘레'는 실수인데 내장함수 값을 넣었습니다. 함수는 이름 뒤에 괄호를 붙여 부릅니다. (예: 파이())");
}

TEST(ErrorMessageTest, IntegerDivisionIntoAFloatSuggestsDividingByAFloat) {
    const std::string fix = " 실수인데 정수 값을 넣었습니다. 정수끼리 나누면 소수점 아래를 버립니다. "
                            "/ 2.0이나 / 실수변환(값)처럼 실수로 나누세요.";
    expectLastLineError("실수 평균 = (90 + 80) / 2", "'평균'은" + fix);
    expectLastLineError("배열 점수 = [90, 80]\n실수 평균 = 합계(점수) / 길이(점수)", "'평균'은" + fix);
    expectLastLineError("정수 합 = 5\n실수 평균 = -(합 / 2) + 1", "'평균'은" + fix);
    expectLastLineError("실수 평균 = 0.0\n평균 = 5 / 2", "'평균'은" + fix);
    expectSameErrorOnBoth(R"(클래스 반:
    실수 평균
    생성(정수 합):
        자기.평균 = 합 / 2
반 우리 = 반(5)
)",
        "[4행] 에러: '평균'은" + fix + "\n          자기.평균 = 합 / 2\n");
}

TEST(ErrorMessageTest, DividedValueInAListSuggestsDividingByAFloat) {
    expectLastLineError("정수 몫, 실수 평균 = 5 / 2, 5 / 2",
        "'평균'은 실수인데 정수 값을 넣었습니다. 정수끼리 나누면 소수점 아래를 버립니다. "
        "/ 2.0이나 / 실수변환(값)처럼 실수로 나누세요.");
}

TEST(ErrorMessageTest, WrongArgumentTypeNamesWhatWasCalled) {
    const std::string point =
        "클래스 점:\n    생성(정수 x):\n        출력(x)\n    함수 옮기기(정수 x):\n        출력(x)\n";
    expectLastLineError(point + "점(\"a\")", "생성자 인자 타입 오류: 1번째 인자 (정수 필요, 문자 전달)");
    expectLastLineError(
        point + "점(없음)", "생성자 인자 타입 오류: 1번째 인자 (선택적 타입이 아닌 매개변수에 '없음' 전달)");
    expectSameErrorOnBoth(point + "점(1).옮기기(\"a\")\n",
        "1\n[6행] 에러: 메서드 '옮기기' 인자 타입 오류: 1번째 인자 (정수 필요, 문자 전달)\n  점(1).옮기기(\"a\")\n");
    expectLastLineError(
        "함수 f(정수 x):\n    출력(x)\nf(\"a\")", "함수 인자 타입 오류: 1번째 인자 (정수 필요, 문자 전달)");
    expectLastLineError(
        "함수 f(정수 x, 정수 y = x):\n    출력(y)\nf(\"a\")", "함수 인자 타입 오류: 1번째 인자 (정수 필요, 문자 전달)");
}

TEST(ErrorMessageTest, ParametersBeforeOneWithoutADefaultAreRequired) {
    const std::string source = "함수 f(정수 x = 1, 정수 y):\n    출력(x + y)\n";
    expectLastLineError(source + "f(1)", "함수 'f'은(는) 인자를 2개 받는데 1개를 넘겼습니다.");
    expectSameErrorOnBoth(source + "f(1, 2)\n", "3\n");
}

TEST(ErrorMessageTest, WrongTypeInAnAssignmentUsesTheSameSentence) {
    const std::string wrong = "'나이'는 정수인데 문자 값을 넣었습니다. 정수변환(값)으로 바꾸세요.";
    expectLastLineError("정수 나이 = 1\n나이 = \"12\"", wrong);
    expectLastLineError("정수? 나이 = 없음\n나이 = \"12\"", wrong);
    expectLastLineError("클래스 사람:\n    정수 나이\n사람 철수 = 사람()\n철수.나이 = \"12\"", wrong);
    expectLastLineError("정수 번호, 정수 나이 = 1, \"12\"", wrong);
    expectLastLineError("정수 나이 = 1\n나이 = 없음", "선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.");
    expectSameErrorOnBoth("함수 f():\n    정수 나이 = 1\n    함수 g():\n        나이 = \"12\"\n    g()\nf()\n",
        "[4행] 에러: " + wrong + "\n          나이 = \"12\"\n");
    expectSameErrorOnBoth("문자 글 = \"12\"\n함수 f(정수 나이 = 글):\n    출력(나이)\nf()\n",
        "[2행] 에러: " + wrong + "\n  함수 f(정수 나이 = 글):\n");
}

TEST(ErrorMessageTest, WrongElementTypeShowsTheTypeToWrite) {
    expectSameErrorOnBoth("각각 정수 이름 [\"철수\"] 에서:\n    출력(이름)\n",
        "[1행] 에러: '이름'은 정수인데 꺼낸 값은 문자입니다. 꺼낼 값의 타입을 적습니다. (예: 각각 문자 이름 …)\n"
        "  각각 정수 이름 [\"철수\"] 에서:\n");
    expectSameErrorOnBoth("각각 정수 글자 \"가\" 에서:\n    출력(글자)\n",
        "[1행] 에러: '글자'는 정수인데 꺼낸 값은 문자입니다. 꺼낼 값의 타입을 적습니다. (예: 각각 문자 글자 …)\n"
        "  각각 정수 글자 \"가\" 에서:\n");
}

TEST(ErrorMessageTest, RangeLimitsAndStepMustBeIntegers) {
    const auto expectRangeError = [](const std::string& range, const std::string& message) {
        const std::string head = "반복 정수 i = " + range + ":";
        expectSameErrorOnBoth(head + "\n    출력(i)\n", "[1행] 에러: " + message + "\n  " + head + "\n");
    };
    expectRangeError("\"0\" 부터 3 까지", "반복의 시작은 정수여야 하는데 문자입니다. 정수변환(값)으로 바꾸세요.");
    expectRangeError("0 부터 \"3\" 까지", "반복의 끝은 정수여야 하는데 문자입니다. 정수변환(값)으로 바꾸세요.");
    expectRangeError("0 부터 없음 까지", "반복의 끝은 정수여야 하는데 없음입니다.");
    expectRangeError("0 부터 3 까지 1.5씩", "반복 간격은 정수여야 하는데 실수입니다. 정수변환(값)으로 바꾸세요.");
    expectRangeError("0 부터 3 까지 없음씩", "반복 간격은 정수여야 하는데 없음입니다.");
    expectRangeError("\"0\" 부터 1 / 0 까지", "반복의 시작은 정수여야 하는데 문자입니다. 정수변환(값)으로 바꾸세요.");
}

TEST(ErrorMessageTest, UnknownMethodNamesTheTypeAndASimilarFunction) {
    expectLastLineError("[1].append(5)", "배열에는 'append'이(가) 없습니다. '추가'를 쓰려던 건가요?");
    expectLastLineError("\"a\".upper()", "문자에는 'upper'이(가) 없습니다. '대문자'를 쓰려던 건가요?");
    expectLastLineError("\"a,b\".split(\",\")", "문자에는 'split'이(가) 없습니다. '분리'를 쓰려던 건가요?");
    expectLastLineError("{\"가\": 1}.keys()", "사전에는 'keys'이(가) 없습니다. '키목록'을 쓰려던 건가요?");
    expectLastLineError("[1].키목럭()", "배열에는 '키목럭'이 없습니다. '키목록'을 쓰려던 건가요?");
    expectLastLineError("[1].length", "배열에는 'length'이(가) 없습니다. '길이'를 쓰려던 건가요?");
    expectLastLineError("[1].pop()", "배열에는 'pop'이(가) 없습니다.");
    expectLastLineError("[1].sort", "배열에는 'sort'이(가) 없습니다. '정렬'을 쓰려던 건가요?");
    expectLastLineError("정수? x = 없음\nx.append(1)", "없음에는 'append'이(가) 없습니다.");
}

TEST(ErrorMessageTest, FunctionsThatCannotFollowADotShowTheParentheses) {
    expectLastLineError("(3).절대값()", "정수에는 '절대값'이 없습니다. 함수는 절대값(값)처럼 부릅니다.");
    expectLastLineError("(3).절대값", "정수에는 '절대값'이 없습니다. 함수는 절대값(값)처럼 부릅니다.");
    expectLastLineError("(3).길이", "정수에는 '길이'가 없습니다. 함수는 길이(값)처럼 부릅니다.");
    expectLastLineError("(3.5).round()", "실수에는 'round'이(가) 없습니다. 함수는 반올림(값)처럼 부릅니다.");
    expectLastLineError(
        "함수 첫째(배열 a):\n    리턴 a[0]\n[1].첫째()", "배열에는 '첫째'가 없습니다. 함수는 첫째(값)처럼 부릅니다.");
    expectLastLineError("[1].정렬", "'정렬'은 함수라서 정렬()처럼 괄호를 붙여 부릅니다.");
    expectLastLineError("[1].매핑", "'매핑'은 함수라서 매핑()처럼 괄호를 붙여 부릅니다.");
}

TEST(ErrorMessageTest, DictionaryValuesAreReadWithBrackets) {
    const std::string brackets = "'년'을 찾을 수 없습니다. 사전의 값은 대괄호로 적습니다. (예: 표[\"년\"])";
    expectLastLineError("출력(현재시각()의 년)", brackets);
    expectLastLineError("출력(현재시각().년)", brackets);
    expectLastLineError("사전 표 = {}\n표.년 = 1", brackets);
    expectLastLineError("사전 표 = {}\n출력(표의 키목럭)", "'키목럭'을 찾을 수 없습니다. '키목록'을 쓰려던 건가요?");
}

TEST(ErrorMessageTest, DictionaryKeysMustBeText) {
    const std::string wrong = "사전의 키는 문자열이어야 합니다. 숫자는 문자변환(값)으로 바꿔 쓰세요.";
    expectLastLineError("사전 표 = {}\n표[3] = 1", wrong);
    expectLastLineError("사전 표 = {}\n표[3]", wrong);
    expectLastLineError("사전 표 = {3: 1}", wrong);
    expectLastLineError("포함({\"3\": 1}, 3)", wrong);
    expectLastLineError("설정({\"3\": 1}, 3, 1)", wrong);
    expectLastLineError("삭제({\"3\": 1}, 3)", wrong);
}

TEST(ErrorMessageTest, CallingAValueNamesItsType) {
    expectLastLineError("정수 길이 = 길이([1, 2])\n출력(길이([1]))",
        "'길이'는 정수 값이라서 함수로 부를 수 없습니다. 내장 함수 '길이'를 쓰려면 변수 이름을 바꾸세요.");
    expectLastLineError("정수 길이 = 2\n출력([1]의 길이)",
        "'길이'는 정수 값이라서 함수로 부를 수 없습니다. 내장 함수 '길이'를 쓰려면 변수 이름을 바꾸세요.");
    expectLastLineError("정수 매핑 = 2\n매핑([1], 3)",
        "'매핑'은 정수 값이라서 함수로 부를 수 없습니다. 내장 함수 '매핑'을 쓰려면 변수 이름을 바꾸세요.");
    expectLastLineError("정수 점수 = 2\n점수(1)", "'점수'는 정수 값이라서 함수로 부를 수 없습니다.");
    expectLastLineError("정수 점수 = 2\n1을 점수", "'점수'는 정수 값이라서 함수로 부를 수 없습니다.");
    expectLastLineError("함수? 할일 = 없음\n할일()", "'할일'은 없음이라서 함수로 부를 수 없습니다.");
    expectLastLineError("[3][0](1)", "정수 값은 함수로 부를 수 없습니다.");
    expectLastLineError("매핑([1], 3)", "정수 값은 함수로 부를 수 없습니다.");
    expectSameErrorOnBoth("함수 f():\n    정수 길이 = 2\n    출력(길이([1]))\nf()\n",
        "[3행] 에러: '길이'는 정수 값이라서 함수로 부를 수 없습니다. 내장 함수 '길이'를 쓰려면 변수 이름을 "
        "바꾸세요.\n      출력(길이([1]))\n");
}

TEST(ErrorMessageTest, TrimmingWithPositionsPointsAtSlices) {
    const std::string slice = "자르기 함수는 인자를 1개만 받고 양쪽 공백을 지웁니다. 글의 일부는 글[0:2]처럼 꺼냅니다.";
    expectLastLineError("자르기(\"안녕하세요\", 0, 2)", slice);
    expectLastLineError("\"안녕하세요\".자르기(0, 2)", slice);
}

TEST(ErrorMessageTest, CalculatingWithAFunctionShowsHowToCallIt) {
    const std::string call =
        ": 좌항과 우항의 타입을 연산할 수 없습니다. 함수는 이름 뒤에 괄호를 붙여 부릅니다. (예: 파이())";
    expectLastLineError("출력(파이 * 2.0)", "내장함수 * 실수" + call);
    expectLastLineError("함수 셋():\n    리턴 3\n출력(1 + 셋)", "정수 + 함수" + call);
}

TEST(ErrorMessageTest, RemovingOutsideAnArrayShowsTheIndexAndTheSize) {
    expectLastLineError("삭제([1, 2, 3], 9)", "배열의 범위 밖 인덱스입니다: 인덱스 9, 배열 크기 3");
    expectLastLineError("삭제([1, 2, 3], -1)",
        "배열의 범위 밖 인덱스입니다: 인덱스 -1, 배열 크기 3. 삭제는 음수 인덱스를 받지 않습니다.");
}

TEST(ErrorMessageTest, IndexesMustBeIntegers) {
    expectLastLineError("[1, 2][\"1\"]", "배열 인덱스는 정수여야 합니다.");
    expectLastLineError("\"가나\"[\"1\"]", "문자열 인덱스는 정수여야 합니다.");
    expectLastLineError("(1, 2)[\"1\"]", "튜플 인덱스는 정수여야 합니다.");
    expectLastLineError("배열 a = [1]\na[\"0\"] = 1", "배열 인덱스는 정수여야 합니다.");
}

TEST(ErrorMessageTest, LogicalWordsAcceptOnlyBooleans) {
    const std::string wrong = "'그리고'와 '또는'은 논리 값 사이에만 씁니다. 견줄 값이 여럿이면 하나씩 견줍니다. "
                              "(예: 답 == \"가\" 또는 답 == \"나\")";
    expectLastLineError("출력(1 또는 참)", wrong);
    expectLastLineError("출력(거짓 || 1)", wrong);
    expectLastLineError("출력(1 그리고 참)", wrong);
    expectLastLineError("출력(참 && 1)", wrong);
    expectSameErrorOnBoth("비교 \"a\":\n    경우 \"a\" 또는 \"b\":\n        출력(1)\n",
        "[2행] 에러: " + wrong + "\n      경우 \"a\" 또는 \"b\":\n");
}

TEST(ErrorMessageTest, EndlessRecursionAsksForAStoppingCondition) {
    const std::string deep = "함수 호출이 너무 많이 겹쳤습니다. 멈추는 조건이 있는지 확인하세요.";
    expectSameErrorOnBoth("함수 f(정수 n):\n    f(n + 1)\nf(0)\n", "[2행] 에러: " + deep + "\n      f(n + 1)\n");
    expectSameErrorOnBoth(
        "함수 f(정수 n):\n    매핑([n], f)\nf(0)\n", "[2행] 에러: " + deep + "\n      매핑([n], f)\n");
}

TEST(ErrorMessageTest, WrongDefaultInAnImportedFileNamesThatFile) {
    const std::string file = "wrong_default.hik";
    std::ofstream(file) << "함수 f(정수 나이 = \"12\"):\n    출력(나이)\n"
                           "클래스 반:\n    생성(실수 평균 = 5 / 2):\n        출력(평균)\n"
                           "    함수 나누기(정수 몫 = 1 / 0):\n        출력(몫)\n"
                           "함수 부르기(함수 일):\n    일()\n";
    const std::string import = "가져오기 \"" + file + "\"\n";
    const std::string named  = "Error: [" + file + " 줄 ";
    const std::string text   = "'나이'는 정수인데 문자 값을 넣었습니다. 정수변환(값)으로 바꾸세요.";
    expectSameErrorOnBoth(import + "f()\n", named + "1] " + text + "\n");
    expectSameErrorOnBoth(
        import + "반()\n", named
                               + "4] '평균'은 실수인데 정수 값을 넣었습니다. 정수끼리 나누면 소수점 아래를 버립니다. "
                                 "/ 2.0이나 / 실수변환(값)처럼 실수로 나누세요.\n");
    expectSameErrorOnBoth(import + "반(1.0).나누기()\n", "1.0\n" + named + "6] 0으로 나눌 수 없습니다.\n");
    expectSameErrorOnBoth(import + "함수 g(정수 나이 = \"12\"):\n    출력(나이)\n부르기(g)\n",
        "[2행] 에러: " + text + "\n  함수 g(정수 나이 = \"12\"):\n");
    std::remove(file.c_str());
}

TEST(ErrorMessageTest, OperatorsThatDoNotFitTheTypeNameBothSides) {
    const std::string wrong = ": 좌항과 우항의 타입을 연산할 수 없습니다.";
    expectLastLineError("출력(\"가\" - \"나\")", "문자 - 문자" + wrong);
    expectLastLineError("출력(참 < 거짓)", "논리 < 논리" + wrong);
    expectLastLineError("출력(2.5 & 1.5)", "실수 & 실수" + wrong);
    expectLastLineError("출력(3 | 1.5)", "정수 | 실수" + wrong);
    expectLastLineError("출력(1.5 & 3)", "실수 & 정수" + wrong);
}

TEST(ErrorMessageTest, UndeclaredIndexIsNotTakenForAFunction) {
    expectLastLineError("출력(index)", "'index'을(를) 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.");
}

TEST(ErrorMessageTest, IncrementInsideAnExpressionIsRejectedBeforeRunning) {
    const std::string message = " 에러: 증감 연산자는 변수에만 사용할 수 있습니다.\n  ";
    for (const std::string line : {"출력(명단의 길이++)", "출력(명단[0]++)", "정수 x = 명단[0]--",
             "명단[0] = 명단[0]++", "명단[0]++ + 1", "출력(3++)", "3++", "길이(명단)++"}) {
        expectSameErrorOnBoth("배열 명단 = [1]\n출력(1)\n" + line + "\n", "[3행]" + message + line + "\n");
    }
    expectSameOutputOnBoth("배열 명단 = [1]\n명단[0]++\n정수 x = 1\n출력(x++ + 1, 명단)\n", "2 [2]\n");
}

TEST(ErrorMessageTest, FunctionThatEndsWithoutReturningPointsAtItsLastStatement) {
    const std::string message = " 에러: 정수를 돌려줘야 하는데 돌려준 값이 없습니다. '리턴 값'으로 돌려주세요.\n  ";
    const std::string head    = "함수 f(정수 n) -> 정수:\n    정수 k = 0\n";
    const std::pair<std::string, std::string> endings[] = {
        {"만약 n > 9 라면:", "\n        리턴 1\n"},
        {"만약 n > 9 라면:", "\n        리턴 1\n    아니면:\n        k = 1\n"},
        {"반복 정수 i = 0 부터 2 전까지:", "\n        k += i\n"},
        {"반복 k < 2 동안:", "\n        k++\n"},
        {"각각 정수 i [1, 2] 에서:", "\n        k += i\n"},
        {"비교 n:", "\n        경우 9:\n            리턴 1\n        기본:\n            k = 1\n"},
        {"시도:", "\n        k = 1\n    실패 오류:\n        리턴 1\n"},
        {"함수 안():", "\n        리턴 1\n"},
        {"k = 정수변환(", "\n        1)\n"},
        {"정수 a, 정수 b = 1, 2", "\n"},
    };
    for (const auto& [first, rest] : endings) {
        expectSameErrorOnBoth(head + "    " + first + rest + "f(1)\n", "[3행]" + message + "    " + first + "\n");
    }
}

TEST(ErrorMessageTest, MissingReturnValueNamesTheTypeAndTheKeyword) {
    const std::string advice = " 돌려줘야 하는데 돌려준 값이 없습니다. '리턴 값'으로 돌려주세요.\n  ";
    expectSameErrorOnBoth("함수 f() -> 문자:\n    리턴 없음\nf()\n", "[2행] 에러: 문자를" + advice + "    리턴 없음\n");
    expectSameErrorOnBoth("클래스 점:\n    정수 x = 0\n    함수 옮긴점() -> 점:\n        자기.x = 1\n점().옮긴점()\n",
        "[4행] 에러: '점' 객체를" + advice + "        자기.x = 1\n");
    expectSameErrorOnBoth("함수 f() -> 정수:\n    리턴 \"가\"\nf()\n",
        "[2행] 에러: 함수 반환 타입과 실제 반환의 타입이 일치하지 "
        "않습니다. (정수 필요, 문자 반환)\n      리턴 \"가\"\n");
    for (const bool useVM : {true, false}) {
        const auto run =
            runSourceFile("배열 a = []\n함수 f = 함수(정수 x) -> 정수 추가(a, x)\nf(1)\n", useVM, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("(정수 필요, 없음 반환)"), std::string::npos) << run.output;
    }
}
