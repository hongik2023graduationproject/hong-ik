// 점수에서 0보다 큰 것만 고른 결과
#include "run_source_helper.h"

using namespace test_helper;

namespace {
    const std::string kHead = "배열 점수 = [-3, 0, 5, 12]\n배열 명단 = [\"영희\", \"철수\"]\n정수 기준 = 4\n";

    void expectOutput(const std::string& source, const std::string& output) {
        expectSameOutputOnBoth(kHead + source, output);
    }

    void expectPicked(const std::string& sentence, const std::string& output) {
        expectOutput("출력(" + sentence + ")\n", output + "\n");
        expectOutput(sentence + "를 출력한다\n", output + "\n");
        expectOutput("배열 고른것 = " + sentence + "\n고른것을 출력한다\n", output + "\n");
    }

    void expectError(const std::string& source, const std::string& message) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(kHead + source, useVM, TypeCheckMode::Off);
            EXPECT_NE(result.output.find(message), std::string::npos) << source << "\n→ " << result.output;
        }
    }
}

TEST(PickTest, PicksByComparison) {
    expectPicked("점수에서 0보다 큰 것만 고른 결과", "[5, 12]");
    expectPicked("점수에서 기준보다 작은 것만 고른 결과", "[-3, 0]");
    expectPicked("점수에서 0 이상인 것만 고른 결과", "[0, 5, 12]");
    expectPicked("점수에서 0보다 크지 않은 것만 고른 결과", "[-3, 0]");
    expectPicked("점수에서 기준 + 1보다 큰 것만 고른 결과", "[12]");
}

TEST(PickTest, PicksByEqualityAndMembership) {
    expectPicked("명단에서 \"영희\"인 것만 고른 결과", "[영희]");
    expectPicked("명단에서 \"영희\"가 아닌 것만 고른 결과", "[철수]");
    expectPicked("점수에서 0이 아닌 것만 고른 결과", "[-3, 5, 12]");
    expectPicked("[\"영희\", \"민수\"]에서 명단에 있는 것만 고른 결과", "[영희]");
    expectPicked("[\"영희\", \"민수\"]에서 명단에 없는 것만 고른 결과", "[민수]");
}

TEST(PickTest, JoinsClauses) {
    expectPicked("점수에서 0보다 크고 10보다 작은 것만 고른 결과", "[5]");
    expectPicked("점수에서 0보다 작거나 10 이상인 것만 고른 결과", "[-3, 12]");
}

TEST(PickTest, ResultIsAValue) {
    expectPicked("점수에서 0 이상인 것만 고른 결과에서 10보다 작은 것만 고른 결과", "[0, 5]");
    expectPicked("(점수에서 0 이상인 것만 고른 결과)에서 10보다 작은 것만 고른 결과", "[0, 5]");
    expectPicked("점수에서 0보다 큰 것만 고른 결과를 뒤집은 결과", "[12, 5]");
    expectOutput("정수 수 = 점수에서 0보다 큰 것만 고른 결과의 길이\n수를 출력한다\n", "2\n");
    expectOutput("점수에서 0보다 큰 것만 고른 결과의 정수 수마다:\n    수를 출력한다\n", "5\n12\n");
    expectOutput("만약 점수에서 0보다 큰 것만 고른 결과의 길이가 2 이상이라면:\n    출력(1)\n", "1\n");
    expectOutput("점수에서 0보다 큰 것만 고른 결과의 길이가 1보다 크고 기준이 4라면:\n    출력(1)\n", "1\n");
    expectOutput("함수 큰것(배열 값들, 정수 끝) -> 배열:\n    값들에서 끝보다 큰 것만 고른 결과를 돌려준다\n"
                 "출력(큰것(점수, 5))\n", "[12]\n");
    expectOutput("점수에서 0보다 큰 것만 고른 결과를 출력하고\n점수를 출력한다\n", "[5, 12]\n[-3, 0, 5, 12]\n");
}

TEST(PickTest, PicksByField) {
    const std::string students = "클래스 학생:\n    문자 이름\n    정수 나이\n    생성(문자 이름, 정수 나이):\n"
                                 "        자기.이름 = 이름\n        자기.나이 = 나이\n"
                                 "배열 학생들 = [학생(\"영희\", 20), 학생(\"민수\", 17), 학생(\"지아\", 31)]\n";
    const auto expectNames = [&](const std::string& condition, const std::string& names) {
        expectOutput(students + "학생들에서 " + condition + " 것만 고른 결과의 학생 하나마다:\n    하나의 이름을 출력한다\n", names);
    };
    expectNames("나이가 19 이상인", "영희\n지아\n");
    expectNames("나이가 기준보다 큰", "영희\n민수\n지아\n");
    expectNames("나이가 19 이상이고 30 미만인", "영희\n");
    expectNames("나이가 19 미만이거나 이름이 \"지아\"인", "민수\n지아\n");
    expectNames("이름이 명단에 있는", "영희\n");
    expectNames("이름이 \"영희\"가 아닌", "민수\n지아\n");
    expectNames("이름의 길이가 2인", "영희\n민수\n지아\n");
    expectOutput(students + "정수 나이 = 1\n학생들에서 나이가 19 이상인 것만 고른 결과의 길이를 출력한다\n", "2\n");
}

TEST(PickTest, PicksByFunction) {
    const std::string function = "함수 짝수(정수 수) -> 논리:\n    리턴 수 % 2 == 0\n";
    expectOutput(function + "점수에서 짝수인 것만 고른 결과를 출력한다\n", "[0, 12]\n");
    expectOutput(function + "점수에서 짝수가 아닌 것만 고른 결과를 출력한다\n", "[-3, 5]\n");
    expectOutput(function + "점수에서 짝수이고 5보다 큰 것만 고른 결과를 출력한다\n", "[12]\n");
    expectOutput(function + "점수에서 0보다 크고 짝수인 것만 고른 결과를 출력한다\n", "[12]\n");
}

TEST(PickTest, NamesStillWork) {
    expectOutput("정수 것만 = 1\n정수 고른 = 2\n출력(것만 + 고른)\n", "3\n");
}

TEST(PickTest, ErrorsExplainTheFix) {
    expectError("출력(0보다 큰 것만 고른 결과)\n", "어디에서 고르는지 적습니다. (예: 점수에서 0보다 큰 것만 고른 결과)");
    expectError("출력(점수에서 것만 고른 결과)\n", "'것만' 앞에 조건을 적습니다. (예: 점수에서 0보다 큰 것만 고른 결과)");
    expectError("출력(점수에서 좋은 것만 고른 결과)\n", "'것만' 앞에 조건을 적습니다. (예: 점수에서 0보다 큰 것만 고른 결과)");
    expectError("출력(기준에서 0보다 큰 것만 고른 결과)\n", "배열이어야 합니다");
    expectError("출력(명단에서 0보다 큰 것만 고른 결과)\n", "문자");
}

TEST(PickTest, PassesPickedArrayAsObject) {
    expectOutput("점수에서 0보다 큰 것만 골라 출력한다\n", "[5, 12]\n");
    expectOutput("점수에서 20 이상인 것만 골라 출력한다\n", "[]\n");
    expectOutput("[85, 42, 90, 73, 100]에서 60 이상인 것만 골라\n    정렬한 결과를 출력한다\n출력(1)\n",
                 "[73, 85, 90, 100]\n1\n");
    expectOutput("함수 자료() -> 배열:\n    출력(1)\n    리턴 [2, 1]\n"
                 "함수 표시하다(배열 값 을):\n    출력(값)\n"
                 "만약 참 라면:\n    자료()에서 0보다 큰 것만 골라\n        표시한다\n출력(2)\n",
                 "1\n[2, 1]\n2\n");
    expectOutput("점수에서 0보다 큰 것만 골라 출력하고\n점수를 출력한다\n", "[5, 12]\n[-3, 0, 5, 12]\n");
}

TEST(PickTest, RejectsUnfinishedConnectorAndResultTypos) {
    for (const auto* typo : {"결과물", "결과123", "결과값", "결과가짜"}) {
        expectError(std::string("출력(점수에서 0보다 큰 것만 고른 ") + typo + ")\n", "결과");
    }
    expectError("점수에서 0보다 큰 것만 골라\n", "골라");
    expectError("점수에서 0보다 큰 것만 골라\n출력한다\n", "들여");
    expectError("점수에서 0보다 큰 것만 골라\n    출력한다\n    출력(2)\n", "한 줄");
}

TEST(PickTest, ConnectorPreservesRolesAndEvaluationOrder) {
    expectOutput("함수 내림차순(정수 값) -> 정수:\n    리턴 -값\n"
                 "점수에서 0보다 큰 것만 골라 내림차순으로 정렬한 결과의 정수 수마다:\n    수를 출력한다\n",
                 "12\n5\n");
    expectOutput("시도:\n    기준에서 0보다 큰 것만 골라 출력한다\n실패 오류:\n    출력(42)\n", "42\n");
    expectOutput("정수 골라 = 2\n출력(골라, \"것만 골라\")\n", "2 것만 골라\n");
    expectError("점수에서 0보다 큰 것만 골라 점수를 출력한다\n", "두 번");
}

TEST(PickTest, NeverDropsAnUnfinishedOuterArgument) {
    expectError("출력(10과 점수에서 0보다 큰 것만 고른 결과의 합계)\n", "호출을 끝내");
    expectError("출력(10과 점수에서 0보다 큰 것만 고른 결과)\n", "호출을 끝내");
    expectOutput("함수 더하다(정수 가산 와, 정수 값 을) -> 정수:\n    리턴 가산 + 값\n"
                 "출력(10과 점수에서 0보다 큰 것만 고른 결과의 합계를 더한 결과)\n"
                 "출력(10과 (점수에서 0보다 큰 것만 고른 결과의 합계)를 더한 결과)\n", "27\n27\n");
}

TEST(PickTest, SumsFeedArithmeticWithoutDroppingFullPriceItems) {
    expectSameOutputOnBoth(R"(상품가격은 [12000, 35000, 8000, 24000]이다
정수 할인대상액 = 상품가격에서 10000 이상인 것만 골라 합산한 결과
정수 결제금액 = 합계(상품가격) - 할인대상액 * 10 / 100
출력(할인대상액, 결제금액)
출력((상품가격에서 10000 이상인 것만 골라 합산한 결과) * 10 / 100)
출력(상품가격에서 50000 이상인 것만 골라 합산한 결과)
출력([1, 2.5]를 합산한 결과)
)", "71000 71900\n7100\n0\n3.5\n");
}

TEST(PickTest, CustomSumVerbWins) {
    expectOutput("함수 합산하다(배열 목록) -> 정수:\n    리턴 42\n"
                 "점수에서 0보다 큰 것만 골라 합산한 결과를 출력한다\n", "42\n");
}

TEST(PickTest, ExistingSumMethodWins) {
    expectSameOutputOnBoth(R"(클래스 장부:
    정수 값 = 3
    함수 합산() -> 정수:
        리턴 자기.값
장부 책 = 장부()
책을 합산한 결과를 출력한다
)", "3\n");
}

TEST(PickTest, CheckoutThreshold) {
    expectSameOutputOnBoth(R"(
함수 결제액(배열 상품가격) -> 정수:
    정수 할인대상액 = 상품가격에서 10000 이상인 것만 골라 합산한 결과
    정수 할인액 = 할인대상액 * 10 / 100
    리턴 합계(상품가격) - 할인액

상품가격은 [12000, 35000, 8000, 24000]이다
결제금액은 결제액(상품가격)이다
"결제 금액은 {결제금액}원입니다"를 출력한다
출력(결제액([]), 결제액([9999]), 결제액([10000]), 결제액([10001]))
)", "결제 금액은 71900원입니다\n0 9999 9000 9001\n");
}
