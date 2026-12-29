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
