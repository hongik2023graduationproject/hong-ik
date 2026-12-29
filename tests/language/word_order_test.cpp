// 한국어 어순으로 쓴 반복, 돌려주기, 메서드 호출
#include "run_source_helper.h"

using namespace test_helper;

namespace {
    const std::string kHead = "정수 체력 = 3\n정수 횟수 = 2\n배열 명단 = [\"영희\", \"철수\"]\n";
    const std::string kBankbook = "클래스 통장:\n    정수 잔액 = 5\n    함수 입금(정수 양):\n        자기.잔액 += 양\n"
                                  "    함수 인출하다(정수 양) -> 정수:\n        자기.잔액 -= 양\n        리턴 자기.잔액\n"
                                  "    함수 비우기():\n        자기.잔액 = 0\n"
                                  "    함수 옮기다(통장 받는이, 정수 양):\n        받는이.잔액 += 양\n"
                                  "통장 저금 = 통장()\n";

    void expectOutput(const std::string& source, const std::string& output) {
        expectSameOutputOnBoth(source, output);
    }

    void expectError(const std::string& source, const std::string& message) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_NE(result.output.find(message), std::string::npos) << source << "\n→ " << result.output;
        }
    }
}

TEST(WordOrderTest, RepeatsACount) {
    for (const std::string count : {"3번", "3 번", "체력번", "(횟수 + 1)번", "횟수 + 1번"}) {
        expectOutput(kHead + count + " 반복:\n    출력(1)\n", "1\n1\n1\n");
    }
    expectOutput(kHead + "2번 반복:\n    2번 반복:\n        출력(1)\n    중단한다\n", "1\n1\n");
    expectOutput(kHead + "0번 반복:\n    출력(1)\n출력(2)\n", "2\n");
}

TEST(WordOrderTest, RepeatsARange) {
    expectOutput("1부터 2까지 반복:\n    출력(1)\n", "1\n1\n");
    expectOutput("정수 i를 1부터 3까지 반복:\n    i를 출력한다\n", "1\n2\n3\n");
    expectOutput("정수 수를 0부터 4 전까지 2씩 반복:\n    수를 출력한다\n", "0\n2\n");
    expectOutput("정수 칸을 3부터 2까지 -1씩 반복:\n    칸을 출력한다\n", "3\n2\n");
}

TEST(WordOrderTest, LoopVariableParticleFollowsTheFinalConsonant) {
    expectError("정수 수을 1부터 2까지 반복:\n    출력(1)\n", "받침에 맞지 않습니다");
}

TEST(WordOrderTest, RepeatsWhileAndForever) {
    expectOutput(kHead + "체력이 1보다 큰 동안 반복:\n    체력을 1만큼 줄인다\n체력을 출력한다\n", "1\n");
    expectOutput(kHead + "계속 반복:\n    체력을 1만큼 줄인다\n    체력이 1이면:\n        중단한다\n체력을 출력한다\n", "1\n");
}

TEST(WordOrderTest, VisitsEachElement) {
    expectOutput(kHead + "명단의 문자 이름마다:\n    이름을 출력한다\n", "영희\n철수\n");
    expectOutput("[1, 2]의 정수 수마다:\n    수를 출력한다\n", "1\n2\n");
    expectOutput(kHead + "명단을 뒤집은 결과의 문자 이름마다:\n    이름을 출력한다\n", "철수\n영희\n");
    expectOutput(kBankbook + "배열 장부 = [저금]\n장부의 통장 하나마다:\n    출력(하나.잔액)\n", "5\n");
    expectError(kHead + "명단의 이름마다:\n    출력(1)\n", "변수 앞에 타입을 적습니다. (예: 명단의 문자 이름마다:)");
}

TEST(WordOrderTest, NamesThatLookLikeLoopWordsStillWork) {
    expectOutput("정수 당번 = 1\n정수 날마다 = 2\n반복 당번 < 3 동안:\n    당번 += 1\n출력(당번, 날마다)\n", "3 2\n");
}

TEST(WordOrderTest, ReturnsWithASentence) {
    expectOutput("함수 두배(정수 수) -> 정수:\n    수 * 2를 돌려준다\n출력(두배(3))\n", "6\n");
    expectOutput("함수 확인() -> 논리:\n    참을 돌려준다\n출력(확인())\n", "참\n");
    expectOutput("함수 찾아() -> 정수?:\n    없음을 돌려준다\n출력(찾아())\n", "없음\n");
    expectOutput("함수 순위(배열 점수) -> 배열:\n    점수를 정렬한 결과를 돌려준다\n출력(순위([2, 1]))\n", "[1, 2]\n");
    expectOutput("함수 말하다(문자 말):\n    말을 출력하고\n    돌려준다\n    출력(9)\n말하다(\"가\")\n", "가\n");
    expectOutput("함수 세다(정수 끝) -> 정수:\n    정수 i를 1부터 끝까지 반복:\n        i를 생산한다\n"
                 "세다(2)의 정수 수마다:\n    수를 출력한다\n", "1\n2\n");
    expectOutput("함수 돌려주다(문자 책) 활용:\n    출력(책)\n\"책\"을 돌려준다\n", "책\n");
}

TEST(WordOrderTest, LeavesLoops) {
    expectOutput("정수 i를 1부터 5까지 반복:\n    i가 2이면:\n        계속한다\n    i가 4이면:\n        중단한다\n"
                 "    i를 출력한다\n", "1\n3\n");
    expectError("중단한다\n", "반복문 안에서만 쓸 수 있습니다");
}

TEST(WordOrderTest, MethodsTakeParticles) {
    expectOutput(kBankbook + "저금에 3을 입금한다\n저금의 잔액을 출력한다\n", "8\n");
    expectOutput(kBankbook + "저금에서 2를 인출한다\n저금에서 1을 인출한 결과를 출력한다\n", "2\n");
    expectOutput(kBankbook + "저금에 3을 입금하고\n저금을 비운 뒤\n저금의 잔액을 출력한다\n", "0\n");
    expectOutput(kBankbook + "함수 입금하다(정수 양 을):\n    출력(양)\n3을 입금한다\n", "3\n");
    expectOutput(kBankbook + "함수 부르기(함수 비우기):\n    저금을 비우기\n부르기(함수(통장 것) 출력(것.잔액))\n", "5\n");
    expectError(kBankbook + "저금이 저금에게 3을 옮기다\n", "메서드라서 점과 괄호로 부릅니다");
}

TEST(WordOrderTest, CountIsReadOnce) {
    expectOutput(kHead + "횟수번 반복:\n    횟수를 1만큼 늘린다\n횟수를 출력한다\n", "4\n");
}
