// 한국어 조건 문장: 만약과 반복 … 동안의 조건
#include "run_source_helper.h"
#include <string>
#include <utility>
#include <vector>

using namespace test_helper;

namespace {
    void expectError(const std::string& source, const std::string& message) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_NE(result.output.find(message), std::string::npos) << source << "\n→ " << result.output;
        }
    }

    const std::string kHead = "정수 체력 = 10\n정수 힘 = 2\n논리 회원 = 참\n배열 명단 = [\"영희\"]\n문자 이름 = \"영희\"\n";

    void expectConditions(const std::vector<std::pair<std::string, bool>>& cases) {
        for (const auto& [condition, holds] : cases) {
            expectSameOutputOnBoth(kHead + condition + ":\n    출력(\"예\")\n아니면:\n    출력(\"아니오\")\n",
                holds ? "예\n" : "아니오\n");
        }
    }
} // namespace

TEST(ConditionTest, SingleComparisons) {
    expectConditions({{"체력이 10 이상이라면", true}, {"체력이 10 초과라면", false}, {"체력이 힘 * 5 이하라면", true},
        {"명단의 길이가 1 이상이라면", true}, {"체력이 힘 * 2보다 크다면", true}, {"체력이 10보다 작지 않다면", true},
        {"체력이 -5보다 작다면", false}, {"체력이 10이라면", true}, {"체력이 10이 아니라면", false},
        {"이름이 \"영희\"라면", true}, {"회원이라면", true}, {"회원이 아니라면", false}, {"명단에 이름이 있다면", true},
        {"명단에 \"철수\"가 없다면", true}, {"체력 > 5 라면", true}, {"만약 체력이 10이라면", true}, {"체력이 힘이라면", false},
        {"체력이 -힘보다 크다면", true}});
}

TEST(ConditionTest, LoopsReadTheSameWords) {
    expectSameOutputOnBoth(kHead + "체력이 9 이상인 동안:\n    체력 -= 1\n출력(체력)\n"
                                   "체력이 5보다 큰 동안:\n    체력 -= 1\n출력(체력)\n"
                                   "회원인 동안:\n    회원 = 거짓\n출력(회원)\n", "8\n5\n거짓\n");
}

TEST(ConditionTest, LoopsReadEqualityAndNegation) {
    expectSameOutputOnBoth(kHead + "체력이 10인 동안:\n    체력 -= 1\n출력(체력)\n"
                                   "체력이 5가 아닌 동안:\n    체력 -= 1\n출력(체력)\n"
                                   "체력이 5보다 크지 않은 동안:\n    체력 += 1\n출력(체력)\n"
                                   "이름이 \"영희\"인 동안:\n    이름 = \"철수\"\n출력(이름)\n", "9\n5\n6\n철수\n");
}

TEST(ConditionTest, CommentsAndBracketsAroundConditions) {
    expectConditions({{"체력이 (힘 +\n  8)이라면", true}, {"만약 (체력이 5 이상이고 회원) 라면", true}});
    expectSameOutputOnBoth(kHead + "체력이 10이라면: // 5 이상이라면:\n    출력(1)\n", "1\n");
}

TEST(ConditionTest, NamesAndFunctionsWin) {
    expectSameOutputOnBoth("정수 이상 = 3\n정수 높이 = 3\n논리 깊이 = 참\n"
                           "만약 높이 >= 이상이라면:\n    출력(1)\n높이가 9 이상이라면:\n    출력(2)\n"
                           "깊이라면:\n    출력(3)\n높이가 높이라면:\n    출력(4)\n", "1\n3\n4\n");
    expectSameOutputOnBoth("함수 있다(정수 값 이) -> 논리:\n    리턴 거짓\n정수 체력 = 1\n"
                           "만약 체력이 있다 라면:\n    출력(1)\n아니면:\n    출력(2)\n", "2\n");
    expectConditions({{"만약 명단에 이름이 포함이라면", true}, {"만약 이름이 \"영\"으로 시작확인이라면", true},
        {"만약 이름 == \"체력이 5 이상이라면:\" 라면", false}});
}

TEST(ConditionTest, ElseIfNeedsNoIfWord) {
    expectSameOutputOnBoth(kHead + "체력 > 50 라면:\n    출력(1)\n아니면 체력 > 5 라면:\n    출력(2)\n", "2\n");
    expectSameOutputOnBoth(kHead + "체력이 5라면:\n    출력(1)\n아니면 회원이 아니라면:\n    출력(2)\n"
                                   "아니면 체력이 10이라면:\n    출력(3)\n", "3\n");
}

TEST(ConditionTest, LinkedComparisons) {
    expectConditions({{"체력이 5보다 크고 힘이 1보다 크다면", true}, {"체력이 5보다 크고 회원이라면", true},
        {"체력이 10이고 힘이 3이라면", false}, {"체력이 3이거나 힘이 2라면", true},
        {"명단에 이름이 있고 회원이 아니라면", false}, {"명단에 이름이 없거나 회원이라면", true},
        {"회원이고 체력이 5 이상이고 힘이 1 이상이라면", true}, {"체력이 10이 아니고 회원이라면", false},
        {"체력이 5 이상 그리고 회원 라면", true}, {"참 그리고 체력이 10이라면", true},
        // 이고가 이거나보다 먼저 묶인다
        {"회원이거나 회원이고 체력이 1이라면", true}});
    expectSameOutputOnBoth(kHead + "체력이 8보다 크고 회원인 동안:\n    체력 -= 1\n출력(체력)\n", "8\n");
}

TEST(ConditionTest, LinkingKeepsOldMeanings) {
    // (켜짐 그리고 밝음)을 넘긴다: 거짓이 목록에 있다
    expectSameOutputOnBoth("논리 켜짐 = 거짓\n논리 밝음 = 참\n배열 목록 = [거짓]\n"
                           "만약 켜짐 그리고 밝음이 목록에 포함 라면:\n    출력(1)\n아니면:\n    출력(2)\n", "1\n");
    expectSameOutputOnBoth("정수 높이 = 10\n정수 깊이 = 3\n높이가 깊이보다 크고 높이가 10이라면:\n    출력(1)\n", "1\n");
    expectSameOutputOnBoth("논리 회원이고 = 참\n만약 회원이고 라면:\n    출력(1)\n", "1\n");
    expectSameOutputOnBoth("함수 크고(정수 값 이) -> 논리:\n    리턴 참\n정수 체력 = 1\n"
                           "만약 체력이 크고 라면:\n    출력(1)\n", "1\n");
}

TEST(ConditionTest, RightSideIsNotEvaluatedWhenDecided) {
    expectSameOutputOnBoth(kHead + "체력이 1이고 10 / 0이 1이라면:\n    출력(1)\n아니면:\n    출력(2)\n", "2\n");
}

TEST(ConditionTest, SymbolAfterEqualityIsAnError) {
    expectError(kHead + "체력이 10 그리고 회원 라면:\n    출력(1)\n", "비교를 이을 때는 '이고'나 '이거나'를 씁니다");
}

TEST(ConditionTest, UnsupportedWordsShowTheRightSentence) {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"체력이 5보다 크거나 같다면", "'크거나 같다'는 '이상'으로 적습니다. (예: 체력이 5 이상이라면:)"},
        {"체력이 5보다 작거나 같다면", "'작거나 같다'는 '이하'로 적습니다. (예: 체력이 5 이하라면:)"},
        {"체력이 5 이상이 아니라면", "'이상이 아니다'는 '미만'으로 적습니다. (예: 체력이 5 미만이라면:)"},
        {"체력이 5 이하가 아니라면", "'이하가 아니다'는 '초과'로 적습니다. (예: 체력이 5 초과라면:)"},
        {"체력이 10과 같다면", "'같다'는 값에 바로 '이라면'을 붙입니다. (예: 체력이 10이라면:)"},
        {"체력이 5보다 크다라면", "문장으로는 체력이 5 이상이라면, 체력이 5보다 크다면, 체력이 10이라면처럼 적습니다."}};
    for (const auto& [condition, message] : cases) {
        expectError(kHead + condition + ":\n    출력(1)\n", message);
    }
}

TEST(QuantityExpressionTest, AmountsMayBeExpressions) {
    expectSameOutputOnBoth(kHead + "체력을 힘 * 2만큼 줄인다\n출력(체력)\n체력을 (힘 + 1)만큼 늘린다\n출력(체력)\n"
                                   "체력을 명단의 길이만큼 늘린다\n출력(체력)\n체력을 -3만큼 줄인다\n출력(체력)\n",
        "6\n9\n10\n13\n");
    expectError(kHead + "체력을 이름을 출력만큼 줄인다\n", "[6행] 에러");
}

const std::string kCalls = "정수 체력 = 10\n논리 켜짐 = 거짓\n논리 밝음 = 참\n배열 목록 = [거짓]\n"
                           "함수 반대하다(논리 값 이) -> 논리:\n    리턴 !값\n";

TEST(ConditionTest, JoinedValueIsStillPassedToAConjugatedCall) {
    for (const std::string condition : {"켜짐 그리고 밝음이 반대한 결과 라면", "켜짐 그리고 밝음이 반대한 결과라면",
             "켜짐 그리고 밝음이 반대한 결과 == 참 라면"}) {
        expectSameOutputOnBoth(kCalls + "만약 " + condition + ":\n    출력(1)\n아니면:\n    출력(2)\n", "1\n");
    }
    expectSameOutputOnBoth(
        kCalls + "반복 켜짐 그리고 밝음이 반대한 결과 동안:\n    출력(1)\n    중단\n", "1\n");
}

TEST(ConditionTest, LinkingWordStartsANewClauseBeforeACall) {
    expectSameOutputOnBoth(kCalls + "체력이 50 이상이고 밝음이 목록에 포함 라면:\n    출력(1)\n아니면:\n    출력(2)\n"
                                    "체력이 5 이상이거나 켜짐이 목록에 포함 라면:\n    출력(3)\n아니면:\n    출력(4)\n",
        "2\n3\n");
}

TEST(ConditionTest, MembershipReadsInEitherOrderAndAfterSymbols) {
    expectConditions({{"이름이 명단에 있다면", true}, {"\"철수\"가 명단에 없다면", true},
        {"만약 회원 그리고 명단에 이름이 없다면", false}, {"만약 거짓 또는 명단에 이름이 있다면", true},
        {"체력이 5 이상 그리고 이름이 명단에 있다면", true}, {"이름이 명단에 있고 회원이라면", true}});
}

TEST(ConditionTest, NamesThatContainAnotherNameWithAParticle) {
    expectSameOutputOnBoth("클래스 종이:\n    정수 크기\n    생성(정수 크기):\n        자기.크기 = 크기\n"
                           "정수 종 = 3\n배열 묶음 = [종이(5)]\n"
                           "만약 길이(걸러내기(묶음, 함수(종이 하나) 하나.크기 > 1)) > 0 라면:\n    출력(1)\n", "1\n");
    expectSameOutputOnBoth("정수 높 = 1\n정수 높이 = 3\n정수 체력 = 6\n"
                           "함수 나눠(정수 a 을, 정수 b 로) -> 논리:\n    리턴 a % b == 0\n"
                           "만약 체력을 높이 로 나눠 라면:\n    출력(1)\n", "1\n");
    expectSameOutputOnBoth("정수 나이 = -3\n정수 나이가 = 0\n나이가 -5 이상이라면:\n    출력(1)\n"
                           "나이가 -5보다 크고 나이가 3 이하라면:\n    출력(2)\n", "1\n2\n");
}

TEST(ConditionTest, LaterClausesShareTheSubject) {
    expectConditions({{"체력이 5보다 크고 20보다 작다면", true}, {"체력이 5보다 크고 힘 * 2보다 작다면", false},
        {"체력이 5 이상이고 20 이하라면", true}, {"체력이 50 이상이거나 힘 이하라면", false},
        {"체력이 5 이상 그리고 9 이하라면", false}, {"체력이 3이거나 10이라면", true}, {"체력이 3이거나 4라면", false},
        {"체력이 5 이상이고 10이 아니라면", false}, {"이름이 \"철수\"이거나 \"영희\"라면", true},
        {"명단의 길이가 1 이상이고 3 이하라면", true}, {"체력이 1 이상이고 5 이상이고 9 이하라면", false},
        {"체력이 -5보다 크고 -1이 아니라면", true}, {"체력이 3이거나 10이고 회원이라면", true},
        // 이름 하나는 논리값이다
        {"체력이 5 이상이고 회원이라면", true}, {"체력이 5 이상이고 회원이 아니라면", false}});
    expectSameOutputOnBoth(kHead + "체력이 5보다 크고 20보다 작은 동안:\n    체력 -= 1\n출력(체력)\n", "5\n");
}

TEST(ConditionTest, SubjectMustBeWrittenWhenItCannotBeShared) {
    const std::string message = "주어를 적습니다. (예: 체력이 5보다 크고 체력이 20보다 작다면:)";
    for (const std::string condition : {"회원이고 20보다 작다면", "명단에 이름이 있고 3 이하라면", "회원이거나 3이라면",
             "체력이 5 이상이고 회원이고 20 이하라면", "절대값(체력)이 5보다 크고 20보다 작다면",
             "(체력을 절대값)이 5보다 크고 20보다 작다면"}) {
        expectError(kHead + condition + ":\n    출력(1)\n", message);
    }
}

TEST(ConditionTest, CallsCanBeNegated) {
    expectConditions({{"명단에 이름이 포함이 아니라면", false}, {"이름이 \"철\"로 시작확인이 아니라면", true},
        {"명단에 \"철수\"가 포함이 아니고 회원이라면", true}});
    expectSameOutputOnBoth(kCalls + "밝음이 반대하다가 아니라면:\n    출력(1)\n", "1\n");
}

TEST(ConditionTest, FunctionNameBeforeASymbolIsNotAnEqualityMistake) {
    expectError(kCalls + "만약 켜짐이 반대하다 그리고 밝음 라면:\n    출력(1)\n", "문장은 함수 이름으로 끝납니다");
}

TEST(ConditionTest, LongProgramsAreNotDeepExpressions) {
    for (const std::string line : {"체력이 5보다 크고 20보다 작다면:\n    체력 = 1\n", "명단에 체력을 추가한다\n"}) {
        std::string source = "정수 체력 = 1\n배열 명단 = [1]\n";
        for (int i = 0; i < 3100; i++) {
            source += line;
        }
        expectSameOutputOnBoth(source + "출력(체력)\n", "1\n");
    }
}

TEST(ConditionTest, LaterClausesShareTheCollection) {
    expectConditions({{"명단에 \"영희\"가 있고 \"철수\"가 없다면", true}, {"명단에 \"철수\"가 있거나 이름이 있다면", true},
        {"이름이 명단에 있고 \"철수\"가 있다면", false}, {"명단에 이름이 있고 \"철수\"가 없고 회원이라면", true}});
    for (const std::string condition : {"이름이 있다면", "명단에 이름이 있고 회원이고 \"철수\"가 없다면"}) {
        expectError(kHead + condition + ":\n    출력(1)\n", "어디에 있는지 적습니다. (예: 명단에 이름이 있다면:)");
    }
    expectError(kHead + "체력이 5 이상이고 20 이상이 아니라면:\n    출력(1)\n", "'이상이 아니다'는 '미만'으로 적습니다");
}

TEST(ConditionTest, NestedResultNeedsExplicitSubjectBoundary) {
    expectError("함수 계산하다() -> 정수:\n    리턴 120\n만약 계산한 결과가 100 이상이라면:\n    출력(1)\n",
                "안쪽 호출을 괄호로");
    for (const auto* condition : {"점수를 합산한 결과가 100 이상이라면",
                                  "회원이고 점수에서 60 이상인 것만 골라 합산한 결과가 100 이상이라면"}) {
        expectError(kHead + "배열 점수 = [60, 70]\n만약 " + condition + ":\n    출력(1)\n",
                    "(점수를 합산한 결과)가");
    }
}

TEST(ConditionTest, MixedConditionsRespectGroupingAndShortCircuit) {
    expectSameOutputOnBoth(R"(함수 확인() -> 논리:
    출력(99)
    리턴 참
점수는 [40, 60, 70]이다
회원은 참이다
만약 회원이고 (점수에서 60 이상인 것만 골라 합산한 결과)가 100 이상이라면:
    출력(1)
만약 참 또는 확인() 그리고 거짓 라면:
    출력(2)
만약 (참 또는 확인()) 그리고 거짓 라면:
    출력(3)
만약 거짓 그리고 확인() 또는 (점수를 합산한 결과) == 170 라면:
    출력(4)
)", "1\n2\n4\n");
}
