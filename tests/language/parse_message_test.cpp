#include "run_source_helper.h"

using test_helper::runSourceFile;

namespace {
    std::string firstLine(const std::string& source) {
        const auto vm   = runSourceFile(source, /*useVM=*/true, TypeCheckMode::Off).output;
        const auto eval = runSourceFile(source, /*useVM=*/false, TypeCheckMode::Off).output;
        EXPECT_EQ(vm, eval) << source;
        return vm.substr(0, vm.find('\n'));
    }
} // namespace

TEST(ParseMessageTest, SaysWhatIsMissingInPlainKorean) {
    EXPECT_EQ(firstLine("만약 true 라면\n    출력(1)\n"), "[1행] 에러: 콜론(:)이 와야 할 자리에서 줄이 끝났습니다.");
    EXPECT_EQ(firstLine("만약 true:\n    출력(1)\n"), "[1행] 에러: '라면'이 와야 할 자리에 콜론(:)이 있습니다.");
    EXPECT_EQ(firstLine("만약 true 라면:\n출력(1)\n"), "[2행] 에러: 들여 쓴 블록이 와야 할 자리에 '출력'이 있습니다.");
    EXPECT_EQ(firstLine("정수 x = \n"), "[1행] 에러: 값이나 식이 와야 할 자리에서 줄이 끝났습니다.");
    EXPECT_EQ(firstLine("출력(1 2)\n"), "[1행] 에러: 닫는 괄호 ')'가 와야 할 자리에 '2'이(가) 있습니다.");
    EXPECT_EQ(firstLine("    출력(1)\n"), "[1행] 에러: 값이나 식이 와야 할 자리에 들여쓰기가 있습니다.");
}

TEST(ParseMessageTest, ExplainsThatAKeywordCannotBeAName) {
    EXPECT_EQ(firstLine("정수 계속 = 1\n"),
        "[1행] 에러: '계속'은 문법에 쓰는 낱말이라 이름으로 쓸 수 없습니다. 다른 이름을 쓰세요.");
}

TEST(ParseMessageTest, UnknownNamesAreExplained) {
    EXPECT_EQ(firstLine("출력(점수표)\n"),
        "[1행] 에러: '점수표'를 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.");
}

TEST(ParseMessageTest, LeavingALoopIsRejectedOutsideALoop) {
    const std::string leaving = "에러: '중단'은 반복문 안에서만 쓸 수 있습니다.";
    EXPECT_EQ(firstLine("출력(1)\n중단\n"), "[2행] " + leaving);
    EXPECT_EQ(firstLine("만약 참 라면:\n    계속\n"), "[2행] 에러: '계속'은 반복문 안에서만 쓸 수 있습니다.");
    EXPECT_EQ(firstLine("반복 정수 i = 0 부터 2 전까지:\n    중단\n중단\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("반복 정수 i = 0 부터 2 전까지:\n    함수 f():\n        중단\n    f()\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("클래스 점:\n    함수 f():\n        중단\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("클래스 점:\n    생성():\n        중단\n"), "[3행] " + leaving);
    EXPECT_EQ(firstLine("반복 정수 i = 0 부터 2 전까지:\n    함수 f = 함수() 중단\n"),
        "[2행] 에러: 값이나 식이 와야 할 자리에 '중단'이 있습니다.");
}

TEST(ParseMessageTest, ClassIsDeclaredOnlyAtTheTop) {
    const std::string onlyAtTheTop = "[2행] 에러: 클래스는 맨 바깥에서만 선언할 수 있습니다.";
    EXPECT_EQ(firstLine("함수 f():\n    클래스 B:\n        정수 x\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("만약 참 라면:\n    클래스 B:\n        정수 x\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("클래스 A:\n    클래스 B:\n        정수 x\n"), onlyAtTheTop);
}

TEST(ParseMessageTest, EmptyClassShowsTheSmallestBody) {
    const std::string animal = "클래스 동물:\n    정수 나이 = 1\n";
    const std::string advice = " 클래스 아래에는 필드나 함수를 네 칸 들여 하나는 적으세요. (예: 정수 값 = 0)";
    EXPECT_EQ(firstLine(animal + "클래스 고양이 < 동물:\n"),
        "[3행] 에러: 들여 쓴 블록이 와야 할 자리에서 코드가 끝났습니다." + advice);
    EXPECT_EQ(firstLine(animal + "클래스 고양이 < 동물:\n    // 나중에\n출력(1)\n"),
        "[5행] 에러: 들여 쓴 블록이 와야 할 자리에 '출력'이 있습니다." + advice);
    EXPECT_EQ(firstLine(animal + "클래스 고양이 < 동물\n"), "[3행] 에러: 콜론(:)이 와야 할 자리에서 줄이 끝났습니다.");
}

TEST(ParseMessageTest, InheritanceWrittenAsInOtherLanguagesShowsTheRightForm) {
    const std::string animal = "클래스 동물:\n    정수 나이 = 1\n";
    const std::string shown  = "[3행] 에러: 상속은 '<'로 적습니다. (예: 클래스 고양이 < 동물:)";
    for (const std::string written : {"고양이(동물):", "고양이 상속 동물:", "고양이 extends 동물:", "고양이: 동물",
             "고양이 : 동물:", "고양이(동물)", "고양이 extends 동물"}) {
        EXPECT_EQ(firstLine(animal + "클래스 " + written + "\n    정수 수 = 2\n"), shown) << written;
    }
    EXPECT_EQ(firstLine("클래스 강아지(동물):\n    정수 수 = 2\n"),
        "[1행] 에러: 상속은 '<'로 적습니다. (예: 클래스 강아지 < 동물:)");
}

TEST(ParseMessageTest, OtherBrokenClassLinesAreNotTakenForInheritance) {
    EXPECT_EQ(firstLine("클래스 고양이(문자 이름):\n    정수 수\n"),
        "[1행] 에러: 콜론(:)이 와야 할 자리에 여는 괄호 '('가 있습니다.");
    EXPECT_EQ(
        firstLine("클래스 고양이 < 동물\n    정수 수\n"), "[1행] 에러: 콜론(:)이 와야 할 자리에서 줄이 끝났습니다.");
    EXPECT_EQ(
        firstLine("클래스 고양이: 나이 = 3\n    정수 수\n"), "[1행] 에러: 줄 끝이 와야 할 자리에 '나이'가 있습니다.");
}

TEST(ParseMessageTest, ImportIsAllowedOnlyAtTheTop) {
    const std::string onlyAtTheTop = "[2행] 에러: 가져오기는 맨 바깥에서만 쓸 수 있습니다.";
    EXPECT_EQ(firstLine("함수 f():\n    가져오기 \"수.hik\"\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("만약 참 라면:\n    가져오기 \"수.hik\"\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("시도:\n    가져오기 \"수.hik\"\n실패 오류:\n    출력(오류)\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("클래스 A:\n    가져오기 \"수.hik\"\n    정수 x\n"), onlyAtTheTop);
    EXPECT_EQ(firstLine("함수 f():\n    가져오기 3\n"), "[2행] 에러: 문자열이 와야 할 자리에 '3'이(가) 있습니다.");
}

TEST(ParseMessageTest, ConstructorDoesNotReturnAValue) {
    const std::string noValue = "에러: 생성자는 값을 돌려줄 수 없습니다. '리턴'만 씁니다.";
    EXPECT_EQ(firstLine("클래스 A:\n    생성():\n        리턴 1\n"), "[3행] " + noValue);
    EXPECT_EQ(firstLine("클래스 A:\n    생성():\n        반복 정수 i = 0 부터 2 전까지:\n            리턴 없음\n"),
        "[4행] " + noValue);
}

TEST(ParseMessageTest, BrokenStatementIsNotBlamedOnItsPlace) {
    EXPECT_EQ(firstLine("중단 = 3\n"), "[1행] 에러: 줄 끝이 와야 할 자리에 등호(=)가 있습니다.");
    EXPECT_EQ(firstLine("계속 출력(1)\n"), "[1행] 에러: 줄 끝이 와야 할 자리에 '출력'이 있습니다.");
    EXPECT_EQ(firstLine("함수 f():\n    클래스 = 3\n"), "[2행] 에러: 이름이 와야 할 자리에 등호(=)가 있습니다.");
    EXPECT_EQ(firstLine("클래스 A:\n    생성():\n        리턴 = 3\n"),
        "[3행] 에러: 값이나 식이 와야 할 자리에 등호(=)가 있습니다.");
}

TEST(ParseMessageTest, CarelessSourceStopsBeforeRunningOnBothBackends) {
    for (const bool useVM : {true, false}) {
        EXPECT_EQ(runSourceFile("만약 거짓 라면:\n    출력(1)\n   출력(2)\n", useVM, TypeCheckMode::Off).output,
            "[3행] 에러: 들여쓰기는 공백 4칸 단위입니다. 이 줄은 3칸입니다.\n     출력(2)\n");
        EXPECT_EQ(runSourceFile("출력(1)\n/* 설명\n출력(2)\n", useVM, TypeCheckMode::Off).output,
            "[2행] 에러: 여기서 연 주석을 닫는 */가 없습니다.\n  /* 설명\n");
    }
}

TEST(ParseMessageTest, DeclarationWithoutAValueShowsHowToGiveOne) {
    const std::string error = "[1행] 에러: 처음 값을 함께 적습니다. (예: ";
    EXPECT_EQ(firstLine("정수 총점\n"), error + "정수 총점 = 0)");
    EXPECT_EQ(firstLine("정수 총점"), error + "정수 총점 = 0)");
    EXPECT_EQ(firstLine("실수 평균\n"), error + "실수 평균 = 0.0)");
    EXPECT_EQ(firstLine("문자 이름\n"), error + "문자 이름 = \"\")");
    EXPECT_EQ(firstLine("논리 끝\n"), error + "논리 끝 = 거짓)");
    EXPECT_EQ(firstLine("배열 명단\n"), error + "배열 명단 = [])");
    EXPECT_EQ(firstLine("사전 점수\n"), error + "사전 점수 = {})");
    EXPECT_EQ(firstLine("정수? 총점\n"), error + "정수? 총점 = 없음)");
    EXPECT_EQ(firstLine("함수 f():\n    정수 총점\n"), "[2행] 에러: 처음 값을 함께 적습니다. (예: 정수 총점 = 0)");
}

TEST(ParseMessageTest, NamesThatCannotBeUsedAreExplained) {
    EXPECT_EQ(firstLine("정수 1등 = 3\n"), "[1행] 에러: 이름은 숫자로 시작할 수 없습니다.");
    EXPECT_EQ(firstLine("정수? 1등 = 3\n"), "[1행] 에러: 이름은 숫자로 시작할 수 없습니다.");
    EXPECT_EQ(
        firstLine("반복 정수 1번 = 0 부터 3 전까지:\n    출력(1)\n"), "[1행] 에러: 이름은 숫자로 시작할 수 없습니다.");
    EXPECT_EQ(firstLine("정수 내 점수 = 3\n"), "[1행] 에러: 이름에는 빈칸을 쓸 수 없습니다. (예: 내_점수)");
    EXPECT_EQ(firstLine("정수 학생 1 = 3\n"), "[1행] 에러: 이름에는 빈칸을 쓸 수 없습니다. (예: 학생_1)");
    EXPECT_EQ(firstLine("문자 e-mail = \"a\"\n"), "[1행] 에러: 이름에는 글자, 숫자, _만 쓸 수 있습니다.");
    EXPECT_EQ(firstLine("정수 총점.합 = 3\n"), "[1행] 에러: 이름에는 글자, 숫자, _만 쓸 수 있습니다.");
}

TEST(ParseMessageTest, FieldNamesThatCannotBeUsedAreExplained) {
    EXPECT_EQ(firstLine("클래스 점:\n    정수 1등\n"), "[2행] 에러: 이름은 숫자로 시작할 수 없습니다.");
    EXPECT_EQ(firstLine("클래스 점:\n    정수 내 점수\n"), "[2행] 에러: 이름에는 빈칸을 쓸 수 없습니다. (예: 내_점수)");
    EXPECT_EQ(firstLine("클래스 점:\n    문자? e-mail\n"), "[2행] 에러: 이름에는 글자, 숫자, _만 쓸 수 있습니다.");
    EXPECT_EQ(
        firstLine("클래스 점:\n    정수 내 점수 = 3\n"), "[2행] 에러: 이름에는 빈칸을 쓸 수 없습니다. (예: 내_점수)");
    EXPECT_EQ(
        firstLine("클래스 점:\n    문자 e-mail = \"a\"\n"), "[2행] 에러: 이름에는 글자, 숫자, _만 쓸 수 있습니다.");
    EXPECT_EQ(firstLine("클래스 점:\n    정수 x = 3 4\n"), "[2행] 에러: 줄 끝이 와야 할 자리에 '4'이(가) 있습니다.");
}

TEST(ParseMessageTest, OtherBrokenDeclarationsPointAtTheWrongToken) {
    EXPECT_EQ(firstLine("정수 = 5\n"), "[1행] 에러: 이름이 와야 할 자리에 등호(=)가 있습니다.");
    EXPECT_EQ(firstLine("정수 총점 합계(점수들)\n"), "[1행] 에러: 등호(=)가 와야 할 자리에 '합계'가 있습니다.");
    EXPECT_EQ(firstLine("정수 총점 3\n"), "[1행] 에러: 등호(=)가 와야 할 자리에 '3'이(가) 있습니다.");
    EXPECT_EQ(firstLine("정수(\"3\")\n"), "[1행] 에러: 값이나 식이 와야 할 자리에 '정수'가 있습니다.");
}

TEST(ParseMessageTest, LoopVariableNeedsAType) {
    EXPECT_EQ(firstLine("반복 i = 0 부터 3 까지:\n    출력(i)\n"),
        "[1행] 에러: 변수 앞에 타입을 적습니다. (예: 반복 정수 i = 0 부터 3 까지)");
    EXPECT_EQ(firstLine("정수 끝 = 3\n반복 번호 = 0부터 끝까지:\n    출력(번호)\n"),
        "[2행] 에러: 변수 앞에 타입을 적습니다. (예: 반복 정수 번호 = 0 부터 3 까지)");
    EXPECT_EQ(firstLine("정수 x = 3\n반복 x = 3 동안:\n    출력(x)\n"),
        "[2행] 에러: '동안'이 와야 할 자리에 등호(=)가 있습니다. 같은지 견줄 때는 '=='를 씁니다.");
}

TEST(ParseMessageTest, EachVariableNeedsAType) {
    const std::string needsType = "[2행] 에러: 변수 앞에 타입을 적습니다. (예: 각각 문자 과일 …)";
    const std::string fruits    = "배열 과일들 = [\"사과\"]\n";
    EXPECT_EQ(firstLine(fruits + "각각 과일 [\"사과\"] 에서:\n    출력(과일)\n"), needsType);
    EXPECT_EQ(firstLine(fruits + "각각 과일 과일들 에서:\n    출력(과일)\n"), needsType);
    EXPECT_EQ(firstLine(fruits + "각각 과일 과일들에서:\n    출력(과일)\n"), needsType);
    EXPECT_EQ(firstLine(fruits + "각각 과일 뒤집기(과일들) 에서:\n    출력(과일)\n"), needsType);
    EXPECT_EQ(firstLine("클래스 점:\n    정수 x\n각각 점 p[점()] 에서:\n    출력(p.x)\n"), "없음");
}

TEST(ParseMessageTest, ParameterNeedsATypeAndAName) {
    const std::string pair = "에러: 매개변수는 '타입 이름'으로 적습니다. (예: 정수 a)";
    EXPECT_EQ(firstLine("함수 더하기(a, b):\n    리턴 a + b\n"), "[1행] " + pair);
    EXPECT_EQ(firstLine("함수 제곱(a):\n    리턴 a * a\n"), "[1행] " + pair);
    EXPECT_EQ(firstLine("함수 제곱(a = 1):\n    리턴 a * a\n"), "[1행] " + pair);
    EXPECT_EQ(firstLine("함수 제곱(정수):\n    리턴 1\n"), "[1행] " + pair);
    EXPECT_EQ(firstLine("클래스 점:\n    생성(a):\n        출력(a)\n"), "[2행] " + pair);
    EXPECT_EQ(firstLine("함수 제곱 = 함수(a) a * a\n"), "[1행] " + pair);
}

TEST(ParseMessageTest, FunctionWithoutAResultHasNoArrow) {
    const std::string noArrow = "에러: 돌려주는 값이 없으면 '->'를 적지 않습니다.";
    EXPECT_EQ(firstLine("함수 f() -> 없음:\n    출력(1)\n"), "[1행] " + noArrow);
    EXPECT_EQ(firstLine("클래스 점:\n    함수 f() -> 없음:\n        출력(1)\n"), "[2행] " + noArrow);
    EXPECT_EQ(firstLine("함수 f = 함수() -> 없음 출력(1)\n"), "[1행] " + noArrow);
}

TEST(ParseMessageTest, RangeMarkersMustAgree) {
    for (const auto& header : {"반복 정수 i = 1부터 3 전까지 포함", "반복 정수 i = 0 부터 3 전 까지 포함",
                               "1부터 3 전까지 포함 2씩 반복"}) {
        EXPECT_NE(firstLine(std::string(header) + ":\n    출력(1)\n").find("'전까지'와 '포함'"), std::string::npos);
    }
}

TEST(ParseMessageTest, QuotedTextCannotMarkRange) {
    for (const auto& end : {"3 \"전\" 까지", "3까지 \"포함\"", "3까지 2 \"씩\""}) {
        EXPECT_NE(firstLine(std::string("반복 정수 i = 1부터 ") + end + ":\n    출력(i)\n").find("에러"), std::string::npos);
    }
}

TEST(ParseMessageTest, RangeNameRequiresGrouping) {
    for (const auto& step : {"포함씩", "포함 씩", "포함 + 1씩"}) {
        EXPECT_NE(firstLine(std::string("정수 포함 = 2\n정수 i를 1부터 5까지 ") + step + " 반복:\n    출력(i)\n")
                      .find("(포함)씩"), std::string::npos);
    }
}

TEST(ParseMessageTest, QuotedAfterCannotLinkStatements) {
    EXPECT_NE(firstLine("체력은 10이다\n체력을 2만큼 줄인 \"뒤\"\n체력을 출력한다\n").find("에러"), std::string::npos);
    EXPECT_NE(firstLine("함수 시작하다():\n    출력(1)\n시작한 \"뒤\"\n2를 출력한다\n").find("에러"), std::string::npos);
}

TEST(ParseMessageTest, ComparisonChainNeedsExplicitGrouping) {
    for (const auto& expr : {"1 < 2 < 3", "1 == 2 == 거짓", "1 <= 2 != 참", "참 == 2 >= 1", "1 < (2) < 3"}) {
        const auto message = firstLine(std::string("출력(") + expr + ")\n");
        EXPECT_NE(message.find("그리고"), std::string::npos) << expr;
        EXPECT_NE(message.find("괄호"), std::string::npos) << expr;
    }
}

TEST(GrammarV2Test, ComparisonBoundaries) {
    test_helper::expectSameOutputOnBoth(R"(출력((1 == 2) == 거짓)
출력(참 == (2 >= 1))
출력(1 < 2 그리고 2 < 3 또는 4 < 5)
출력(1 < 2, 3 > 4)
출력(-2 ** 2, -(2 ** 2))
)", "참\n참\n참\n참 거짓\n4 -4\n");
}

TEST(GrammarV2Test, LiteralsCannotDeclareTypesOrParticles) {
    for (const auto& source : {
             "명단의 \"정수\" 값마다:\n    출력(값)\n",
             "각각 3 값 [] 에서:\n    출력(값)\n",
             "함수 f(\"정수\" x):\n    출력(x)\n",
             "함수 f() -> \"정수\":\n    리턴 2\n",
             "함수 f = 함수(\"정수\" x) x\n",
             "클래스 A:\n    생성(\"정수\" x):\n        출력(x)\n",
             "함수 f(정수 x \"을\"):\n    출력(x)\n"}) {
        EXPECT_NE(firstLine(std::string("배열 명단 = [1]\n") + source).find("에러"), std::string::npos) << source;
    }
}

TEST(GrammarV2Test, DefaultBranchIsUniqueAndLast) {
    const std::string start = "비교 3:\n    경우 1:\n        출력(1)\n    기본:\n        출력(2)\n";
    EXPECT_NE(firstLine(start + "    기본:\n        출력(3)\n").find("한 번"), std::string::npos);
    EXPECT_NE(firstLine(start + "    경우 3:\n        출력(3)\n").find("마지막"), std::string::npos);
    test_helper::expectSameOutputOnBoth("비교 1:\n    기본:\n        출력(1)\n", "1\n");
}

TEST(GrammarV2Test, TypeGuardsAndNestedDefaults) {
    test_helper::expectSameOutputOnBoth(R"(비교 3:
    경우 정수 만약 거짓:
        출력(0)
    경우 정수 만약 참:
        비교 "정수":
            경우 정수:
                출력(1)
            기본:
                출력(2)
    기본:
        출력(3)
)", "2\n");
}
