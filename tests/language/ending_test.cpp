#include "run_source_helper.h"
#include "syntax/endings.h"

using namespace test_helper;

namespace {
    const std::string kHead = "정수 체력 = 10\n정수 힘 = 2\n논리 회원 = 참\n배열 명단 = [\"영희\"]\n배열 점수 = [3, 1]\n"
                              "사전 표 = {\"가\": 1}\n문자 이름 = \"영희\"\n"
                              "클래스 사람:\n    문자 별명\n    정수 돈 = 5\n    배열 짐 = [1]\n    생성(문자 별명):\n"
                              "        자기.별명 = 별명\n사람 철수 = 사람(\"철\")\n";

    void expectOutput(const std::string& source, const std::string& output) {
        expectSameOutputOnBoth(kHead + source, output);
    }

    void expectError(const std::string& source, const std::string& message) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(kHead + source, useVM, TypeCheckMode::Off);
            EXPECT_NE(result.output.find(message), std::string::npos) << source << "\n→ " << result.output;
        }
    }
}

TEST(EndingsTest, FollowTheFinalConsonant) {
    const auto joined = [](const std::string& stem) {
        const auto forms = endings::of(stem);
        return forms.link + " " + forms.either + " " + forms.modifier + " " + forms.when;
    };
    EXPECT_EQ(joined("크"), "크고 크거나 큰 크면");
    EXPECT_EQ(joined("작"), "작고 작거나 작은 작으면");
    EXPECT_EQ(joined("줄이"), "줄이고 줄이거나 줄인 줄이면");
    EXPECT_EQ(joined("늘"), "늘고 늘거나 는 늘면");
}

TEST(EndingTest, AssignmentsLinkToTheNextSentence) {
    expectOutput("체력을 1만큼 줄이고\n체력을 출력한다\n", "9\n");
    expectOutput("체력을 1만큼 늘린 뒤\n체력을 힘 * 2로 바꾸고\n체력을 출력한다\n", "4\n");
    expectOutput("명단에 \"민수\"를 추가하고\n체력을 힘만큼 줄인다\n체력을 출력한다\n", "8\n");
    expectOutput("철수의 돈을 3만큼 줄이고\n철수의 돈을 출력한다\n", "2\n");
    for (const std::string source : {"체력을 1만큼 줄이고\n", "체력을 5로 바꾼 뒤\n힘 = 3\n"}) {
        expectError(source, "연결 어미 뒤에는 같은 블록에서 문장을 이어 쓰고 종결형으로 끝내세요.");
    }
}

TEST(EndingTest, ElementsCanBeChanged) {
    expectOutput("점수[0]을 5로 바꾼다\n점수[힘 - 1]을 2만큼 늘린다\n점수를 출력한다\n", "[5, 3]\n");
    expectOutput("표[\"가\"]를 7로 바꾸고\n표를 출력한다\n", "{\"가\": 7}\n");
    expectOutput("철수의 짐[0]을 9로 바꾼다\n철수의 짐을 출력한다\n", "[9]\n");
}

TEST(EndingTest, FunctionsWithoutParametersConjugate) {
    const std::string head = "함수 인사하다():\n    \"안녕\"을 출력한다\n함수 정하다() -> 정수:\n    리턴 3\n";
    expectOutput(head + "인사한다\n인사하고\n인사한 뒤\n인사한다\n", "안녕\n안녕\n안녕\n안녕\n");
    expectOutput(head + "정한 결과를 출력한다\n정수 수 = 정한 결과\n출력(수 + 1)\n", "3\n4\n");
    expectOutput(head + "정수 인사한다 = 1\n출력(인사한다)\n", "1\n");
    expectError(head + "인사하고\n", "연결 어미 뒤에는");
    expectError("함수 부르다(문자 말) 활용:\n    출력(말)\n부른다\n", "'부른다'를 찾을 수 없습니다");
}

TEST(EndingTest, ConditionsMayEndWithMyeon) {
    const std::vector<std::pair<std::string, bool>> cases = {{"체력이 5 이상이면", true}, {"체력이 5보다 크면", true},
        {"체력이 5보다 작으면", false}, {"체력이 5보다 크지 않으면", false}, {"회원이면", true}, {"회원이 아니면", false},
        {"체력이 10이면", true}, {"힘이 2면", true}, {"체력이 5면", false}, {"체력이 10이 아니면", false}, {"명단에 이름이 있으면", true},
        {"명단에 이름이 없으면", false}, {"만약 회원이면", true}, {"체력이 5보다 크고 20보다 작으면", true},
        {"명단에 이름이 포함이면", true}, {"체력 > 5 이면", true}, {"힘이 나이면", true}, {"\"없음\"이 존재하면", false},
        {"\"없음\"이 존재하지 않으면", true}, {"\"없음\"이 존재하거나 회원이면", true}};
    for (const auto& [condition, holds] : cases) {
        expectOutput("정수 나이 = 2\n" + condition + ":\n    출력(1)\n아니면:\n    출력(0)\n", holds ? "1\n" : "0\n");
    }
    expectOutput("체력이 3이면:\n    출력(1)\n아니면 회원이면:\n    출력(2)\n", "2\n");
    expectOutput("명단에 이름이 있는 동안:\n    명단 = []\n출력(명단)\n", "[]\n");
}

TEST(EndingTest, NamesEndingInMyeonStillWork) {
    expectOutput("정수 화면 = 10\n비교 화면:\n    경우 화면:\n        출력(1)\n만약 체력 == 화면 라면:\n    출력(2)\n",
        "1\n2\n");
    expectOutput("클래스 장면:\n    정수 수 = 1\n출력(장면().수)\n", "1\n");
}

TEST(EndingTest, CasesReadBounds) {
    const std::string body = "        출력(1)\n    기본:\n        출력(0)\n";
    for (const auto& [bound, holds] : std::vector<std::pair<std::string, bool>>{{"10 이상", true}, {"10 초과", false},
             {"10 이하", true}, {"10 미만", false}, {"힘 * 5 이상", true}, {"9.5 초과", true}, {"-1 이하", false}}) {
        expectOutput("비교 체력:\n    경우 " + bound + ":\n" + body, holds ? "1\n" : "0\n");
    }
    expectOutput("비교 이름:\n    경우 5 이상:\n" + body, "0\n");
    expectOutput("비교 체력:\n    경우 5 이상 만약 회원:\n" + body, "1\n");
    expectOutput("비교 9007199254740993:\n    경우 9007199254740992 초과:\n" + body, "1\n");
    expectError("비교 체력:\n    경우 \"가\" 이상:\n" + body, "숫자");
}

TEST(EndingTest, TopicsTakeValuesWhoseTypeIsKnown) {
    expectOutput("목록은 [1, 2]이다\n목록을 출력한다\n", "[1, 2]\n");
    expectOutput("묶음은 {\"가\": 1}이다\n묶음을 출력한다\n", "{\"가\": 1}\n");
    expectOutput("영수는 사람(\"영\")이다\n영수의 별명을 출력한다\n", "영\n");
    expectOutput("철수의 돈은 힘 * 4이다\n철수의 돈을 출력한다\n", "8\n");
}

TEST(EndingTest, TypedTopicsTakeAnyValue) {
    expectOutput("정수 합은 점수의 합계이다\n합을 출력한다\n", "4\n");
    expectOutput("정수 합은 체력 + 1이다\n합을 출력한다\n", "11\n");
    expectOutput("배열 순위는 점수를 정렬한 결과이다\n순위를 출력한다\n", "[1, 3]\n");
    expectOutput("사람 영수는 사람(\"영\")이다\n영수의 별명을 출력한다\n", "영\n");
    expectOutput("정수? 답은 없음이다\n답을 출력한다\n", "없음\n");
    expectOutput("정수 높은 = 3\n출력(높은)\n", "3\n");
    expectError("합은 점수의 합계이다\n", "처음 값의 타입을 정할 수 없습니다.");
    expectError("정수 체력는 힘이다\n", "조사가 받침에 맞지 않습니다");
}

TEST(EndingTest, InferredTopicsKeepTheFullName) {
    expectOutput("정수 길 = 3\n정수 길이 = 7\n가로는 길이다\n세로는 길이이다\n출력(가로, 세로)\n", "3 7\n");
    expectOutput("정수 길이 = 7\n세로는 (길이)이다\n출력(세로)\n", "7\n");
    expectError("정수 길이 = 7\n세로는 길이다\n", "'길'과 '이다'");
    expectError("개수는 점수의 길이다\n", "대상의 길이");
    expectOutput("통과는 점수에서 2 이상인 것만 고른 결과이다\n"
                 "개수는 길이(통과)이다\n정수 수 = 통과의 길이\n출력(개수, 수)\n", "1 1\n");
}

TEST(EndingTest, InferredTopicsAreScopedAndEvaluateOnce) {
    expectOutput("함수 두배(정수 수) -> 정수:\n    출력(1)\n    답은 수 * 2이다\n    리턴 답\n"
                 "결과는 두배(4)이다\n출력(결과)\n", "1\n8\n");
    expectOutput("다음은 체력 + 1이다\n성공은 다음이 10 이상이다\n출력(다음, 성공)\n", "11 참\n");
    expectError("후보는 없음이다\n", "정수? 후보 = 없음");
    expectError("정수? 후보 = 없음\n복사는 후보이다\n", "타입을 정할 수 없습니다");
}
