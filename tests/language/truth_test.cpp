// 조건을 논리 값으로 쓴다: 논리 성인 = 나이가 19 이상인지
#include "run_source_helper.h"

using namespace test_helper;

namespace {
    const std::string kHead = "정수 나이 = 20\n정수 기준 = 19\n논리 회원 = 거짓\n배열 명단 = [\"영희\"]\n문자 이름 = \"영희\"\n";

    void expectOutput(const std::string& source, const std::string& output) {
        expectSameOutputOnBoth(kHead + source, output);
    }
}

TEST(TruthTest, ConditionIsAValue) {
    for (const auto& [condition, truth] : std::vector<std::pair<std::string, std::string>>{
             {"나이가 19 이상인지", "참"}, {"나이가 기준 이하인지", "거짓"}, {"나이가 기준보다 큰지", "참"},
             {"나이가 기준보다 작은지", "거짓"}, {"나이가 기준보다 크지 않은지", "거짓"}, {"나이가 20인지", "참"},
             {"나이가 20이 아닌지", "거짓"}, {"명단에 이름이 있는지", "참"}, {"명단에 이름이 없는지", "거짓"},
             {"회원인지", "거짓"}, {"회원이 아닌지", "참"}, {"나이가 19 이상이고 회원인지", "거짓"},
             {"나이가 19보다 크고 30보다 작은지", "참"}}) {
        expectOutput("논리 답 = " + condition + "\n답을 출력한다\n", truth + "\n");
        expectOutput("출력(" + condition + ")\n", truth + "\n");
        expectOutput(condition + "를 출력한다\n", truth + "\n");
        expectOutput("함수 확인() -> 논리:\n    " + condition + "를 돌려준다\n출력(확인())\n", truth + "\n");
    }
}

TEST(TruthTest, BareBoundIsAValue) {
    expectOutput("논리 성인 = 나이가 19 이상\n성인을 출력한다\n", "참\n");
    expectOutput("출력(나이가 19 미만)\n", "거짓\n");
}

TEST(TruthTest, AssignsAndCombines) {
    expectOutput("회원 = 나이가 19 이상인지\n회원이라면:\n    출력(1)\n", "1\n");
    expectOutput("출력(나이가 19 이상인지, 회원인지)\n", "참 거짓\n");
    expectOutput("만약 (나이가 19 이상인지) == 회원 라면:\n    출력(1)\n아니면:\n    출력(2)\n", "2\n");
}

TEST(TruthTest, NamesStillWork) {
    expectOutput("정수 인지 = 1\n정수 큰지 = 2\n출력(인지 + 큰지)\n인지를 출력한다\n", "3\n1\n");
}
