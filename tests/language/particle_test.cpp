// 조사: 이름에 붙여 쓰는 문법 낱말(끝까지, 명단에서)과 조사로 부르는 함수(명단에 3을 추가)
#include "../run_source_helper.h"
#include "runtime/builtin_registry.h"
#include "syntax/particles.h"
#include <set>

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    void expectError(const std::string& source, const std::string& message) {
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_NE(result.output.find(message), std::string::npos) << source << "\n→ " << result.output;
        }
    }
} // namespace

TEST(AttachedKeywordTest, RangeBoundsMayBeNames) {
    expectSameOutputOnBoth("정수 시작 = 1\n정수 끝 = 5\n정수 간격 = 2\n"
                           "반복 정수 i = 시작부터 끝까지:\n    출력(i)\n"
                           "반복 정수 i = 시작부터 끝까지 포함 간격씩:\n    출력(i)\n",
        "1\n2\n3\n4\n5\n1\n3\n5\n");
}

TEST(AttachedKeywordTest, ConditionsAndEachMayTouchNames) {
    expectSameOutputOnBoth("배열 명단 = [1, 2]\n논리 켜짐 = 참\n논리 회원 = 참\n"
                           "각각 정수 수 명단에서:\n    출력(수)\n"
                           "반복 켜짐동안:\n    켜짐 = 거짓\n"
                           "만약 켜짐라면:\n    출력(\"켜짐\")\n아니면 만약 회원이라면:\n    출력(\"회원\")\n"
                           "만약 1 == 1이라면:\n    출력(\"같다\")\n",
        "1\n2\n회원\n같다\n");
}

// '높이라면'은 '높 + 이라면'이 아니라 선언한 이름 '높이 + 라면'이다.
TEST(AttachedKeywordTest, DeclaredNameWinsOverParticle) {
    expectSameOutputOnBoth("정수 높 = 1\n정수 높이 = 3\n만약 3 == 높이라면:\n    출력(\"높이\")\n", "높이\n");
    expectSameOutputOnBoth("배열 명단 = [1]\n만약 1 == 명단의 길이라면:\n    출력(\"길이\")\n", "길이\n");
}

TEST(AttachedKeywordTest, NamesEndingInKeywordStillWork) {
    expectSameOutputOnBoth(
        "정수 끝까지 = 2\n반복 정수 i = 0 부터 끝까지 전까지:\n    출력(i)\n출력(끝까지)\n", "0\n1\n2\n");
}

TEST(ParticleCallTest, BuiltinsReadAsSentences) {
    expectSameOutputOnBoth("문자 이름 = \"홍길동\"\n배열 명단 = [3, 1]\n사전 표 = {\"가\": 1}\n"
                           "이름을 출력\n"
                           "명단에 2를 추가\n2를 명단에 추가\n"
                           "(명단을 정렬)을 출력\n"
                           "표에 \"나\"를 2로 설정\n표에서 \"가\"를 삭제\n표를 출력\n"
                           "배열 낱말 = \"a,b\"를 \",\"로 분리\n낱말을 출력\n"
                           "(\"바나나\"에서 \"나\"를 \"다\"로 치환)을 출력\n",
        "홍길동\n[1, 2, 2, 3]\n{\"나\": 2}\n[a, b]\n바다다\n");
}

TEST(ParticleCallTest, PossessiveBindsTighterThanOperators) {
    expectSameOutputOnBoth("배열 명단 = [1, 2]\n정수 수 = 10 + 명단의 길이 * 2\n수를 출력\n"
                           "만약 명단의 길이 > 1 라면:\n    출력(\"{명단의 길이}명\", 명단의 합계)\n",
        "14\n2명 3\n");
}

// 깨지면: '-3의 절대값'이 -(3의 절대값)으로 묶여 오류 없이 -3이 나온다.
TEST(ParticleCallTest, SignBelongsToTheOwner) {
    expectSameOutputOnBoth("(-3의 절대값)을 출력\n함수 비었나(배열 것) -> 논리:\n    리턴 것의 길이 == 0\n"
                           "배열 명단 = [1]\n만약 !명단의 비었나 라면:\n    출력(\"있다\")\n",
        "3\n있다\n");
}

TEST(ParticleCallTest, MinusNegatesTheWholePossessive) {
    expectSameOutputOnBoth("정수 온도 = 3\n배열 명단 = [1, 2]\n클래스 계좌:\n    정수 잔액\n"
                           "    생성():\n        자기.잔액 = 5\n    함수 빚() -> 정수:\n        리턴 자기의 잔액 * 2\n"
                           "계좌 철수 = 계좌()\n"
                           "출력(-온도의 절대값, -명단의 길이, -철수의 잔액, -철수의 빚)\n"
                           "출력(-[1, 2]의 길이, 10 - 명단의 길이, -철수의 잔액의 절대값, - -3의 절대값)\n"
                           "출력(-3의 절대값, -2.5의 절대값, -(3)의 절대값)\n"
                           "-온도의 절대값을 출력\n\"{-온도의 절대값}\"을 출력\n",
        "-3 -2 -5 -10\n-2 8 -5 -3\n3 2.5 -3\n-3\n-3\n");
}

// 깨지면: '철수의 점수들[0]'은 되는데 부호를 붙인 '-철수의 점수들[0]'은 배열에 '-'를 쓴 것이 되어 오류가 난다.
TEST(ParticleCallTest, PrefixCoversIndexAndMemberAfterThePossessive) {
    expectSameOutputOnBoth(
        "클래스 상자:\n    정수 무게\n    배열 칸들\n    상자? 안쪽\n"
        "    생성(정수 무게):\n        자기.무게 = 무게\n        자기.칸들 = [무게, 참]\n"
        "    함수 두배() -> 정수:\n        리턴 자기.무게 * 2\n"
        "상자 큰것 = 상자(3)\n큰것.안쪽 = 상자(4)\n"
        "출력(-큰것의 칸들[0], !큰것의 칸들[1], -큰것의 안쪽.무게, -큰것의 안쪽.두배(), -큰것의 안쪽의 무게)\n"
        "출력(2 ** -큰것의 칸들[0], -큰것의 칸들[0] ** 2, -3의 절대값 ** 2)\n",
        "-3 거짓 -4 -8 -4\n0.125 9 9\n");
}

TEST(ParticleCallTest, ParticleAfterLambdaBelongsToTheSentence) {
    expectSameOutputOnBoth("배열 명단 = [3, 1]\n(명단을 함수(정수 x) x * x로 매핑)을 출력\n", "[9, 1]\n");
}

namespace {
    const std::string kAccount = "클래스 계좌:\n    문자 주인\n    정수 잔액\n    계좌? 짝\n"
                                 "    생성(문자 주인):\n        자기의 주인 = 주인\n        자기.잔액 = 100\n"
                                 "    함수 소개() -> 문자:\n        리턴 \"{자기의 주인} {자기의 잔액}원\"\n"
                                 "    함수 입금(정수 금액):\n        자기의 잔액 += 금액\n"
                                 "계좌 철수 = 계좌(\"철수\")\n";
}

TEST(ParticleCallTest, PossessiveReadsFieldsAndMethods) {
    expectSameOutputOnBoth(kAccount
                               + "철수.입금(50)\n철수의 잔액을 출력\n철수의 소개를 출력\n\"{철수의 주인}님\"을 출력\n"
                                 "만약 철수의 잔액 > 100 라면:\n    철수의 주인의 길이를 출력\n",
        "150\n철수 150원\n철수님\n2\n");
}

TEST(ParticleCallTest, PossessiveFieldsMayBeAssigned) {
    expectSameOutputOnBoth(kAccount
                               + "계좌 영희 = 계좌(\"영희\")\n철수의 잔액 = 5\n철수의 잔액 += 2\n철수의 잔액++\n"
                                 "철수의 잔액, 영희의 잔액 = 영희의 잔액, 철수의 잔액\n"
                                 "출력(철수의 잔액, 영희의 잔액)\n철수의 짝 = 영희\n철수의 짝의 주인을 출력\n",
        "100 8\n영희\n");
}

// 깨지면: 필드 이름이 '길이'인 클래스를 하나 만들었다고 배열의 길이를 읽는 코드가 망가진다.
TEST(ParticleCallTest, PossessiveChoosesByTheOwner) {
    expectSameOutputOnBoth("클래스 끈:\n    정수 길이\n    생성():\n        자기.길이 = 70\n"
                           "끈 줄 = 끈()\n배열 명단 = [1, 2]\n함수 두배(끈 것) -> 정수:\n    리턴 것의 길이 * 2\n"
                           "출력(줄의 길이, 명단의 길이, 줄의 두배)\n",
        "70 2 140\n");
}

TEST(ParticleCallTest, PossessiveErrors) {
    expectError(kAccount + "철수의 잔엑을 출력\n", "'잔엑'을 찾을 수 없습니다");
    expectError(kAccount + "철수의 입금을 출력\n", "입금");
    expectError("클래스 가:\n    함수 말() -> 정수:\n        리턴 1\n클래스 나 < 가:\n"
                "    함수 말() -> 정수:\n        리턴 부모의 말\n",
        "'부모' 뒤에는 '의' 대신 점을 씁니다");
}

TEST(ParticleCallTest, WholeOperatorExpressionIsTheArgument) {
    expectSameOutputOnBoth("정수 점수 = 3\n점수 + 1을 출력\n[1, 2]를 출력\n(점수 * 2)를 출력\n", "4\n[1, 2]\n6\n");
}

TEST(ParticleCallTest, DeclaredParticlesPickTheParameter) {
    expectSameOutputOnBoth("문자 철수 = \"철수\"\n"
                           "함수 보내기(문자 내용 을, 문자 사람 에게, 정수 횟수 로 = 1):\n"
                           "    출력(\"{사람}: {내용} {횟수}\")\n"
                           "\"안녕\"을 철수에게 보내기\n"
                           "철수에게 \"안녕\"을 2로 보내기\n"
                           "보내기(\"안녕\", 철수)\n",
        "철수: 안녕 1\n철수: 안녕 2\n철수: 안녕 1\n");
}

TEST(ParticleCallTest, OneParameterFunctionNeedsNoDeclaration) {
    expectSameOutputOnBoth(
        "함수 두배(정수 수) -> 정수:\n    리턴 수 * 2\n정수 값 = 4를 두배\n값을 출력\n(값의 두배)를 출력\n", "8\n16\n");
}

TEST(ParticleCallTest, UserFunctionReplacesBuiltinParticles) {
    expectSameOutputOnBoth(
        "함수 추가(정수 가 와, 정수 나 을) -> 정수:\n    리턴 가 * 10 + 나\n(1과 2를 추가)를 출력\n", "12\n");
}

TEST(ParticleCallTest, FieldsAndMethodNamesDoNotInterfere) {
    expectSameOutputOnBoth("클래스 가방:\n    배열 물건\n    생성():\n        자기.물건 = []\n"
                           "    함수 추가(문자 것):\n        자기.물건에 것을 추가\n"
                           "가방 짐 = 가방()\n짐.추가(\"책\")\n짐.물건을 출력\n짐.물건의 길이를 출력\n",
        "[책]\n1\n");
}

// 조사로 끝나는 이름을 쓰던 코드
TEST(ParticleCallTest, NamesEndingInParticleStillWork) {
    expectSameOutputOnBoth("클래스 결과:\n    정수 값\n    생성(정수 값):\n        자기.값 = 값\n"
                           "함수 읽기(결과 마을) -> 정수:\n    리턴 마을.값\n"
                           "결과 경로 = 결과(3)\n출력(읽기(경로))\n경로를 읽기\n정수 가을 = 2\n가을을 출력\n",
        "3\n2\n");
}

TEST(ParticleCallTest, DefaultValuesReadAsSentences) {
    expectSameOutputOnBoth(
        "배열 명단 = [3, 1, 2]\n"
        "함수 f(배열 a, 정수 n = a의 길이, 배열 차례 = 명단을 정렬, 정수 끝 = 차례[a의 길이]) -> 문자:\n"
        "    리턴 \"{n} {차례} {끝}\"\n출력(f([7]))\n"
        "함수 g(배열 짝 을, 배열 것 로 = [명단의 길이, 9], 정수 합 = (명단의 합계) + 1) -> 문자:\n"
        "    리턴 \"{짝} {것} {합}\"\n([1]을 g)를 출력\n",
        "1 [1, 2, 3] 2\n[1] [3, 9] 7\n");
    expectSameOutputOnBoth("클래스 통장:\n    정수 한도 = 50\n    정수 잔액\n"
                           "    생성(문자 이름, 정수 잔액 = 이름의 길이):\n        자기.잔액 = 잔액\n"
                           "    함수 출금(정수 금액 = 자기의 한도) -> 정수:\n        리턴 금액 + 자기.잔액\n"
                           "출력(통장(\"철수\").출금())\n",
        "52\n");
}

TEST(ParticleCallTest, ParameterNamesEndingInParticleStayWholeInDefaults) {
    expectSameOutputOnBoth(
        "정수 최고가 = 9\n"
        "함수 f(정수 결과, 정수 정도 = 결과 - 1, 정수 회의 = 정도 + 최고가) -> 정수:\n    리턴 회의\n"
        "출력(f(3))\n함수 g(함수 바꾸기 = 함수(정수 나이) 나이 - 1, 정수 값을 = 5) -> 정수:\n"
        "    리턴 바꾸기(값을)\n출력(g())\n",
        "11\n4\n");
}

// '이/가'는 앞말이 선언된 이름이거나 값일 때만 조사로 읽는다.
TEST(ParticleCallTest, SubjectParticles) {
    expectSameOutputOnBoth("배열 명단 = [\"영희\"]\n문자 이름 = \"영희\"\n정수 높 = 1\n정수 높이 = 3\n"
                           "만약 명단에 이름이 포함 라면:\n    출력(1)\n"
                           "만약 명단에 \"철수\"가 포함 라면:\n    출력(2)\n"
                           "만약 이름이 \"영\"으로 시작확인 라면:\n    출력(3)\n"
                           "높이를 출력\n",
        "1\n3\n3\n");
    expectSameOutputOnBoth(
        "정수 가 = 1\n정수 이 = 2\n배열 나 = [1, 2]\n만약 나에 가가 포함 라면:\n    출력(가, 이)\n", "1 2\n");
}

TEST(ParticleCallTest, SubjectParticlesFollowBuiltinNames) {
    expectSameOutputOnBoth(
        "문자 이름 = \"Abc\"\n배열 수들 = [1, 2, 3]\n"
        "만약 이름의 소문자가 \"a\"로 시작확인 라면:\n    출력(1)\n"
        "출력([6]에 수들의 합계가 포함, [[3, 2, 1]]에 수들의 뒤집기가 포함, [1]에 수들의 길이가 포함)\n",
        "1\n참 참 거짓\n");
}

// 깨지면: '합계가'라는 변수를 쓰던 코드가 '합계 + 가'로 갈라져 문법 오류가 난다.
TEST(ParticleCallTest, DeclaredNameWinsOverBuiltinName) {
    expectSameOutputOnBoth(
        "정수 합계가 = 4\n배열 정렬이 = [1, 2]\n"
        "출력(합계가 - 1, 정렬이 [0])\n합계가를 출력\n각각 정수 난수가 정렬이에서:\n    출력(난수가)\n"
        "만약 4 == 합계가라면:\n    출력(\"같다\")\n",
        "3 1\n4\n1\n2\n같다\n");
}

// 깨지면: '번호에서 1을 삭제'가 값 1이 아니라 둘째 원소를 말없이 지운다.
TEST(ParticleCallTest, RemovingFromArrayNeedsParentheses) {
    const std::string message = "[2행] 에러: 배열에는 '삭제'를 조사로 부를 수 없습니다. 자리로 지우려면 삭제(배열, "
                                "인덱스), 값으로 지우려면 삭제(배열, 찾기(배열, 값))으로 씁니다.";
    expectError("배열 번호 = [1, 2, 3]\n번호에서 1을 삭제\n", message);
    expectError("배열 번호 = [1, 2, 3]\n1을 번호에서 삭제\n", message);
    expectError("배열 번호 = [1, 2, 3]\n출력(번호에서 1을 삭제)\n", message);
    expectSameOutputOnBoth("배열 번호 = [1, 2, 3]\n시도:\n    번호에서 1을 삭제\n실패 오류:\n    번호를 출력\n"
                           "삭제(번호, 0)\n번호.삭제(0)\n번호를 출력\n삭제(번호, 찾기(번호, 3))\n번호를 출력\n"
                           "사전 표 = {\"가\": 1, \"나\": 2}\n표에서 \"가\"를 삭제\n표를 출력\n",
        "[1, 2, 3]\n[3]\n[]\n{\"나\": 2}\n");
}

TEST(ParticleCallTest, UserFunctionNamedRemoveTakesArrays) {
    expectSameOutputOnBoth("함수 삭제(배열 것 에서, 정수 값 을) -> 정수:\n    리턴 값\n"
                           "배열 번호 = [1, 2]\n(번호에서 7을 삭제)를 출력\n",
        "7\n");
}

TEST(ParticleCallTest, NotExplainsParentheses) {
    const std::string advice = "문장 전체를 뒤집으려면 괄호로 묶습니다. (예: !(명단에 \"영희\"가 포함))";
    expectError("배열 명단 = [\"영희\"]\n출력(!명단에 \"영희\"가 포함)\n", advice);
    expectSameOutputOnBoth("배열 명단 = [\"영희\"]\n논리 회원 = 참\n"
                           "출력(!(명단에 \"영희\"가 포함))\n!회원을 출력\n",
        "거짓\n거짓\n");
}

TEST(ParticleCallTest, BuiltinsWithoutParticlesShowTheirCall) {
    expectError("1에서 10으로 난수\n", "'난수'는 값 2개를 조사로 받지 않습니다. 괄호로 부릅니다. (예: 난수(1, 10))");
    expectError("3.14159를 2로 반올림\n",
        "'반올림'은 값 2개를 조사로 받지 않습니다. 괄호로 부릅니다. (예: 반올림(3.14159, 2))");
    expectError("\"=\"를 10으로 되풀이\n", "(예: 되풀이(\"=\", 10))");
    expectError("함수 난수(정수 가, 정수 나):\n    출력(가)\n1에서 10으로 난수\n", "선언에 조사를 적습니다");
}

TEST(ParticleCallTest, ErrorsExplainTheFix) {
    expectError("배열 가 = [2]\n가를 정렬을 출력\n", "안쪽 문장은 괄호로 묶습니다");
    expectError("배열 가 = [2]\n가에게 3을 추가\n", "'추가'는 '에게'를 받지 않습니다. 받는 조사: 에, 을/를");
    expectError("정수 가 = 2\n가로 출력\n", "'출력'은 '로'를 받지 않습니다. 받는 조사: 을/를");
    expectError("배열 가 = [2]\n3을 추가\n", "'추가'에 '에'로 넘길 값이 없습니다");
    expectError("함수 더하기(정수 가, 정수 나):\n    출력(가)\n1을 2에 더하기\n", "조사를 정하지 않은 함수");
    expectError("배열 가 = [2]\n가를 출력()\n", "괄호를 붙이지 않습니다");
    expectError("배열 가 = [2]\n가를 정렬 + 1\n", "문장은 함수 이름으로 끝납니다");
    expectError("함수 보내기(문자 가 을, 문자 나 를):\n    출력(가)\n", "두 번");
    expectError(
        "클래스 새:\n    정수 수\n    생성():\n        자기.수 = 1\n    함수 날기(정수 가 을):\n        출력(가)\n",
        "메서드");
}

namespace {
    const std::string kPiggyBank =
        "클래스 통장:\n    정수 잔액 = 7\n    통장? 짝\n    함수 비우기():\n        자기.잔액 = 0\n"
        "    함수 입금(정수 금액, 문자 메모 = \"\"):\n        자기.잔액 += 금액\n"
        "통장 철수 = 통장()\n철수.짝 = 통장()\n정수 월급 = 5\n정수 수 = 3\n";
}

TEST(ParticleMethodTest, ErrorsShowTheMethodCall) {
    const auto advice = [](const std::string& name, const std::string& example) {
        return "'" + name + "'" + (name == "비우기" ? "는" : "은") + " 메서드라서 점과 괄호로 부릅니다. (예: " + example
             + ")";
    };
    expectError(kPiggyBank + "철수를 입금\n", advice("입금", "철수.입금(…)"));
    expectError(kPiggyBank + "철수에 (1 + 2)를 \"용돈\"으로 입금\n", advice("입금", "철수.입금(…, \"용돈\")"));
}

TEST(ParticleMethodTest, SentencesCallMethods) {
    for (const std::string sentence : {"철수를 비우기", "철수에게 비우기", "철수.짝을 비우기\n철수의 짝을 비우기\n철수를 비우기"}) {
        expectSameOutputOnBoth(kPiggyBank + sentence + "\n출력(철수.잔액)\n", "0\n");
    }
    expectSameOutputOnBoth(kPiggyBank + "철수에 500을 입금\n월급을 철수에게 입금\n출력(철수.잔액)\n", "512\n");
    expectError(kPiggyBank + "3에 500을 입금\n", "정수에는 '입금'이 없습니다");
}

// 깨지면: 객체가 아닌 값이나 다시 선언한 함수에도 메서드로 부르라고 알린다.
TEST(ParticleMethodTest, FunctionsAndOtherValuesAreLeftAlone) {
    expectError(kPiggyBank + "수를 비우기\n", "정수에는 '비우기'가 없습니다");
    expectError(kPiggyBank + "함수 입금(정수 가, 정수 나):\n    출력(가)\n1에 2를 입금\n", "조사를 정하지 않은 함수");
    expectSameOutputOnBoth(kPiggyBank
                               + "함수 비우기(통장 것):\n    출력(\"함수\")\n철수를 비우기\n"
                                 "함수 g(함수 입금):\n    철수를 입금\ng(함수(통장 것) 출력(것.잔액))\n",
        "함수\n7\n");
}

TEST(ParticleConditionTest, ComparingInWordsShowsTheOperators) {
    const std::string head    = "정수 나이 = 17\n정수 기준 = 18\n배열 명단 = [1]\n";
    const std::string compare = "[4행] 에러: 값을 견줄 때는 ==, >=, < 같은 기호를 씁니다. (예: 만약 나이 >= 18 라면:)";
    for (const std::string condition :
        {"나이가 18보다 크다", "나이가 18이상", "나이가 기준보다 크다", "나이가 17이 그리고 기준이 18이",
            "나이가 17 그리고 기준이 18이"}) {
        expectError(head + "만약 " + condition + "라면:\n    출력(1)\n", compare);
        expectError(head + "만약 거짓 라면:\n    출력(1)\n아니면 만약 " + condition + "라면:\n    출력(1)\n",
            "[6행] 에러: 값을 견줄 때는");
    }
    expectError(head + "반복 나이가 18보다 작다 동안:\n    출력(1)\n", compare);
}

TEST(ParticleConditionTest, OtherMistakesKeepTheirMessages) {
    const std::string head = "정수 점수 = 3\n배열 명단 = [1]\n";
    expectError(head + "만약 점수를 반올림 + 1 라면:\n    출력(1)\n", "문장은 함수 이름으로 끝납니다");
    expectError(head + "만약 명단에 3이 포험 라면:\n    출력(1)\n", "조사를 정하지 않은 함수");
    expectError(head + "만약 점수가 길이라면:\n    출력(1)\n", "받는 조사");
    expectError(head + "점수가 3보다 크다\n", "문장은 함수 이름으로 끝납니다");
    expectError(head + "만약 참 라면:\n    점수가 3보다 크다\n", "문장은 함수 이름으로 끝납니다");
}

TEST(ParticleCallTest, UndefinedNameIsReportedWithoutItsParticle) {
    expectError("없는이름을 출력\n", "'없는이름'을 찾을 수 없습니다");
}

TEST(ParticleCallTest, AssigningThroughNonInstanceReadsTheSameOnBoth) {
    expectError("정수 온도 = 3\n온도의 눈금 = 5\n", "[2행] 에러: 정수에는 '눈금'이 없습니다.");
    expectError("정수 온도 = 3\n합계의 눈금 = 5\n", "[2행] 에러: 내장함수에는 '눈금'이 없습니다.");
    expectError("배열 명단 = [1]\n명단의 길이 = 5\n", "[2행] 에러: 멤버 설정은 인스턴스에서만 사용할 수 있습니다.");
}

namespace {
    const std::string kTwoLists = "배열 a = [1, 2]\n배열 c = [3]\n문자 이름 = \"김철수\"\n논리 b = 참\n논리 x = 참\n"
                                  "논리 y = 거짓\n배열 논리들 = [거짓]\n";
}

TEST(ParticleLogicTest, SentencesJoinWithLogicalOperators) {
    for (const std::string both : {"그리고", "&&"}) {
        expectSameOutputOnBoth(kTwoLists + "만약 a에 1이 포함 " + both + " a에 2가 포함 라면:\n    출력(1)\n"
                                   + "만약 b " + both + " a에 1이 포함이라면:\n    출력(2)\n" + "만약 a의 길이 > 1 "
                                   + both + " a에 1이 포함 라면:\n    출력(3)\n" + "만약 a에 1이 포함 " + both
                                   + " a의 길이 > 1 라면:\n    출력(4)\n" + "논리 결과 = a에 1이 포함 " + both
                                   + " a에 3이 포함\n출력(결과)\n",
            "1\n2\n3\n4\n거짓\n");
    }
    for (const std::string either : {"또는", "||"}) {
        expectSameOutputOnBoth(kTwoLists + "출력(a에 9가 포함 " + either + " 이름이 \"김\"으로 시작확인, y " + either
                                   + " 이름이 \"김\"으로 끝확인)\n\"{a에 9가 포함 " + either
                                   + " c에 3이 포함}\"을 출력\n",
            "참 거짓\n참\n");
    }
}

// 깨지면: 조사 문장을 이은 식에서만 '또는'이 '그리고'보다 먼저 묶인다.
TEST(ParticleLogicTest, JoinedSentencesKeepOperatorPrecedence) {
    expectSameOutputOnBoth(kTwoLists
                               + "출력(a에 1이 포함 또는 a에 1이 포함 그리고 y)\n출력(b 또는 a에 1이 포함 그리고 y)\n"
                                 "출력(y 그리고 a에 1이 포함 또는 b)\n출력(a에 9가 포함 그리고 b 또는 c에 3이 포함)\n"
                                 "출력(y 또는 b 그리고 c에 3이 포함 그리고 이름이 \"수\"로 끝확인)\n",
        "참\n참\n참\n참\n참\n");
}

// 깨지면: 전부터 돌던 문장의 뜻이 말없이 바뀐다.
TEST(ParticleLogicTest, LogicalOperatorsInsideAnArgumentKeepTheirMeaning) {
    expectSameOutputOnBoth(kTwoLists
                               + "출력((x 그리고 y가 논리들에 포함), (논리들에 x 그리고 y가 포함))\n"
                                 "(x 그리고 y가 논리들에 포함)을 출력\nx 그리고 y를 출력\nx 또는 y를 출력\n"
                                 "출력((\"김\" + 이름이 \"김김\"으로 시작확인), ([[3, 1]]에 c + [1]이 포함))\n",
        "참 참\n참\n거짓\n참\n참 참\n");
    expectSameOutputOnBoth(
        "함수 포함(논리 것 에, 논리 값 이) -> 문자:\n    리턴 \"{것} {값}\"\n논리 b = 참\n논리 a = 거짓\n"
        "(b 그리고 a에 b가 포함)을 출력\n",
        "거짓 참\n");
    expectSameOutputOnBoth(
        "함수 둘(논리 것 에, 논리 값 을) -> 문자:\n    리턴 \"{것} {값}\"\n논리 포함 = 참\n논리 a = 거짓\n"
        "(a에 포함 그리고 a를 둘)을 출력\n",
        "거짓 거짓\n");
}

TEST(ParticleLogicTest, LogicalOperatorsJoinSentencesInLambdasAndBesideMethodsNamedAlike) {
    expectSameOutputOnBoth(kTwoLists + "(걸러내기([1, 2, 3], 함수(정수 n) n > 1 그리고 a에 n이 포함))을 출력\n"
                               + "클래스 집합:\n    배열 것들 = [1]\n    함수 포함(정수 n) -> 논리:\n"
                                 "        리턴 자기.것들에 n이 포함 그리고 n > 0\n출력(집합().포함(1))\n",
        "[2]\n참\n");
}

// 깨지면: 오류 문장이 알려 준 대로 괄호로 묶어도 같은 오류가 다시 난다.
TEST(ParticleLogicTest, JoinedSentencesInParenthesesTakeParticles) {
    expectSameOutputOnBoth(
        kTwoLists
            + "(a에 1이 포함 그리고 a에 2가 포함)을 출력\n(a에 9가 포함 또는 b 또는 c에 3이 포함)을 출력\n"
              "출력((논리들에 (a에 1이 포함 그리고 a에 9가 포함)이 포함))\n",
        "참\n참\n참\n");
}

TEST(ParticleLogicTest, SentenceAfterJoinedSentencesNeedsParentheses) {
    expectError(kTwoLists + "a에 1이 포함 그리고 y를 출력\n", "안쪽 문장은 괄호로 묶습니다");
}

// 깨지면: 내장 함수를 더하거나 이름을 바꿨는데 조사 표가 그대로라, 그 이름 뒤의 조사나 오류 문장의 예가 틀린다.
TEST(ParticleCallTest, EveryBuiltinHasParticlesOrExampleCall) {
    std::set<std::string> known;
    for (const auto& [name, taken] : KnownNames().functions) {
        known.insert(name);
    }
    for (const auto& [name, example] : particles::exampleCalls()) {
        EXPECT_TRUE(known.insert(name).second) << name << "이 두 표에 있다";
    }
    std::set<std::string> builtins(BuiltinRegistry::names().begin(), BuiltinRegistry::names().end());
    builtins.insert(BuiltinRegistry::specialOperatorNames().begin(), BuiltinRegistry::specialOperatorNames().end());
    EXPECT_EQ(known, builtins);
}

TEST(ParticleCallTest, ExampleCallsRun) {
    for (const auto& [name, example] : particles::exampleCalls()) {
        EXPECT_TRUE(example.starts_with(name + "(")) << example;
        if (name == "입력" || name == "파일읽기" || name == "오류내기") {
            continue;
        }
        for (const bool useVM : {true, false}) {
            const auto result = runSourceFile("출력(" + example + ")\n", useVM);
            EXPECT_EQ(result.output.find("에러"), std::string::npos) << example << "\n→ " << result.output;
            EXPECT_EQ(result.exitCode, 0) << example;
        }
    }
}

TEST(BoundConditionTest, InclusiveAndExclusiveBoundaries) {
    expectSameOutputOnBoth("정수 나이 = 19\n정수 기준 = 19\n"
                           "나이가 19이상이라면:\n    출력(1)\n"
                           "만약 나이가 기준 이하라면:\n    출력(2)\n"
                           "나이가 19 미만이라면:\n    출력(3)\n"
                           "아니면 나이가 19 초과라면:\n    출력(4)\n"
                           "아니면:\n    출력(5)\n",
        "1\n2\n5\n");
}

TEST(BoundConditionTest, LogicalPrecedenceAndFinalBoolean) {
    expectSameOutputOnBoth("정수 점수 = 80\n논리 회원 = 거짓\n"
                           "점수가 90 미만이거나 점수가 70 이상이고 회원이라면:\n    출력(1)\n"
                           "만약 점수가 80 이상이고 회원이라면:\n    출력(2)\n"
                           "아니면:\n    출력(3)\n",
        "1\n3\n");
}

TEST(BoundConditionTest, ExistingNamesAndLiteralsRemainIntact) {
    expectSameOutputOnBoth("정수 높이 = 4\n정수 이상 = 2\n정수 값 = 3\n"
                           "만약 높이 >= 이상 라면:\n    출력(높이)\n"
                           "값이 2 초과라면:\n    출력(값)\n"
                           "출력(\"값이 2 초과라면:\")\n",
        "4\n3\n값이 2 초과라면:\n");
}

TEST(VerbEndingTest, BuiltinAndUserCalls) {
    expectSameOutputOnBoth("함수 인사하다(문자 이름 에게):\n    이름을 출력한다\n"
                           "배열 명단 = [\"세종\"]\n명단에 \"영희\"를 추가한다\n"
                           "각각 문자 이름 명단에서:\n    이름에게 인사한다\n"
                           "인사하다(\"민수\")\n",
        "세종\n영희\n민수\n");
}

TEST(VerbEndingTest, ExactNameWins) {
    expectSameOutputOnBoth("함수 출력한다(정수 값):\n    출력(값 + 1)\n"
                           "1을 출력한다\n출력한다(2)\n출력(\"출력한다\")\n", "2\n3\n출력한다\n");
}

TEST(VerbEndingTest, AmbiguousStemNeedsExplicitCall) {
    expectError("함수 출력하다(정수 값):\n    출력(값)\n1을 출력한다\n", "원래 이름이 모호합니다");
}

TEST(SentenceDeclarationTest, ObjectAction) {
    expectSameOutputOnBoth(R"(클래스 캐릭터:
    정수 체력 = 100
    정수 공격력 = 15
함수 (캐릭터 공격자)가 (캐릭터 대상)을 공격하다:
    대상.체력 -= 공격자.공격력
캐릭터 몬스터 = 캐릭터()
캐릭터 플레이어 = 캐릭터()
몬스터가 플레이어를 공격한다
출력(플레이어.체력)
출력(몬스터.체력)
)", "85\n100\n");
}

TEST(SentenceDeclarationTest, ReturnTypeAndOrder) {
    expectSameOutputOnBoth("함수 (정수 원본)에서 (정수 양)을 차감하다 -> 정수:\n    리턴 원본 - 양\n"
                           "출력(차감하다(10, 3))\n출력((3을 10에서 차감하다))\n", "7\n7\n");
}

TEST(SentenceDeclarationTest, ImportedSignatureAndClassicFunction) {
    const std::string file = "hongik_sentence_declaration.hik";
    std::ofstream(file) << "함수 (문자 이름)에게 (문자 내용)을 전달하다:\n    출력(이름 + 내용)\n";
    expectSameOutputOnBoth("가져오기 \"" + file + "\"\n함수 기존(문자 이름):\n"
                           "    \"안녕\"을 이름에게 전달한다\n기존(\"세종\")\n", "세종안녕\n");
    std::remove(file.c_str());
}

TEST(SentenceDeclarationTest, RejectsInvalidAndRepeatedParticles) {
    expectError("함수 (정수 값)에게서 표시하다:\n    출력(값)\n", "매개변수에 쓸 수 없는 조사");
    expectError("함수 (정수 값)을 (정수 수)를 표시하다:\n    출력(값)\n", "두 번 나왔습니다");
}

TEST(QuantitySentenceTest, BattleReadsBothObjectsOnEachTurn) {
    expectSameOutputOnBoth(R"(클래스 캐릭터:
    정수 체력 = 100
    정수 공격력 = 15
함수 (캐릭터 공격자)가 (캐릭터 대상)을 공격하다:
    대상의 체력을 공격자의 공격력만큼 줄인다
캐릭터 몬스터 = 캐릭터()
캐릭터 플레이어 = 캐릭터()
정수 횟수 = 0
플레이어의 체력이 0보다 큰 동안:
    몬스터가 플레이어를 공격한다
    횟수를 1만큼 늘린다
    출력(플레이어.체력)
    만약 횟수 > 7 라면:
        중단
출력(횟수)
출력(몬스터.체력)
)", "85\n70\n55\n40\n25\n10\n-5\n7\n100\n");
}

TEST(QuantitySentenceTest, NamedBoundAndInclusiveStop) {
    expectSameOutputOnBoth(R"(정수 개수 = 0
정수 목표 = 3
정수 간격 = 1
개수가 목표보다 작은 동안:
    개수를 간격만큼 늘린다
출력(개수)
개수가 목표보다 큰 동안:
    출력(99)
    중단
반복 개수가 0보다 큰 동안:
    개수를 1만큼 줄인다
출력(개수)
실수 온도 = 1.0
온도를 0.5만큼 늘린다
출력(온도)
)", "3\n0\n1.5\n");
}

TEST(QuantitySentenceTest, DeclaredVerbAndQuotedText) {
    expectSameOutputOnBoth("함수 늘린다(정수 값):\n    출력(값 + 10)\n"
                           "1을 늘린다\n출력(\"체력을 9만큼 줄인다\")\n", "11\n체력을 9만큼 줄인다\n");
}

TEST(QuantitySentenceTest, MissingAmountIsRejected) {
    expectError("정수 값 = 2\n값을 만큼 늘린다\n", "[2행] 에러");
}

TEST(SentenceGrammarTest, CompletePatternWinsOverUnrelatedDeclarations) {
    expectSameOutputOnBoth("정수 체력 = 10\n체력을 1만큼 줄인다\n"
                           "함수 줄인다(정수 수):\n    출력(수)\n줄인다(체력)\n"
                           "정수 나이 = 20\n정수 나이가 = 0\n"
                           "나이가 19 이상이라면:\n    출력(나이가)\n", "9\n0\n");
}

TEST(SentenceGrammarTest, RejectsWrongAttachedParticles) {
    expectError("정수 사과 = 1\n사과을 출력\n", "받침에 맞지 않습니다");
    expectError("정수 이름 = 1\n이름를 출력\n", "받침에 맞지 않습니다");
    expectError("정수 나이 = 20\n나이이 19 이상이라면:\n    출력(1)\n", "받침에 맞지 않습니다");
}

TEST(VerbChainTest, OrderAndCopy) {
    expectSameOutputOnBoth("배열 명단 = [3, 1]\n명단에 2를 추가하고\n// 이어서\n\n"
                           "명단을 정렬한 결과를 출력한 뒤\n명단을 출력한다\n", "[1, 2, 3]\n[3, 1, 2]\n");
}

TEST(VerbChainTest, UserVerbAndResultOnce) {
    expectSameOutputOnBoth("함수 (정수 첫째)와 (정수 둘째)를 더하다 -> 정수:\n"
                           "    출력(99)\n    리턴 첫째 + 둘째\n"
                           "정수 결과 = 3과 5를 더한 결과\n결과를 출력한다\n", "99\n8\n");
}

TEST(VerbChainTest, DanglingAndCrossBlock) {
    expectError("1을 출력하고\n", "같은 블록");
    expectError("1을 출력한 뒤\n정수 값 = 2\n", "같은 블록");
    expectError("만약 참 라면:\n    1을 출력하고\n2를 출력한다\n", "같은 블록");
}

TEST(VerbChainTest, ExceptionStopsChain) {
    expectSameOutputOnBoth("함수 실패하다(문자 내용):\n    오류내기(내용)\n시도:\n"
                           "    \"중단됨\"을 실패하고\n    2를 출력한다\n실패 오류:\n    출력(오류)\n", "중단됨\n");
}

TEST(VerbChainTest, ExactNameWins) {
    expectSameOutputOnBoth("함수 출력하고(정수 값):\n    출력(값 + 1)\n1을 출력하고\n", "2\n");
}

TEST(VerbChainTest, LoopAndUserLinks) {
    expectSameOutputOnBoth("함수 인사하다(문자 이름 에게):\n    출력(이름)\n"
                           "반복 정수 i = 0부터 2 전까지:\n    \"가\"에게 인사하고\n"
                           "    \"나\"에게 인사한 뒤\n    i를 출력한다\n", "가\n나\n0\n가\n나\n1\n");
}

TEST(VerbChainTest, GroupingAndArithmetic) {
    expectSameOutputOnBoth("함수 더하다(정수 x 와, 정수 y 를) -> 정수:\n    리턴 x + y\n"
                           "함수 곱하다(정수 x 에, 정수 y 를) -> 정수:\n    리턴 x * y\n"
                           "출력(3과 (5에 2를 곱한 결과)를 더한 결과)\n"
                           "출력((3과 5를 더한 결과)에 2를 곱한 결과)\n"
                           "출력(3과 5를 더한 결과 * 2)\n", "13\n16\n16\n");
}

TEST(GeneralVerbTest, VowelRieulAndConsonant) {
    expectSameOutputOnBoth(R"(함수 (문자 내용)을 (문자 사람)에게 보내다 활용:
    출력(사람 + 내용)
함수 만들다(문자 대상) 활용:
    출력(대상)
함수 읽다(문자 대상) 활용:
    출력(대상)
함수 기다리다(문자 대상) 활용:
    출력(대상)
"편지"를 만들고
"책"을 읽은 뒤
"안녕"을 "영희"에게 보낸다
"집"을 만든다
"시"를 읽는다
"답장"을 기다린다
)", "편지\n책\n영희안녕\n집\n시\n답장\n");
}

TEST(GeneralVerbTest, ExplicitIrregularAndReturnValue) {
    expectSameOutputOnBoth("함수 듣다(문자 소리) -> 문자 활용(관형=\"들은\"):\n    리턴 소리\n"
                           "\"빗소리\"를 들은 결과를 출력한다\n출력(듣다(\"바람\"))\n", "빗소리\n바람\n");
}

TEST(GeneralVerbTest, OverrideAllForms) {
    expectSameOutputOnBoth("함수 묻다(문자 말) 활용(종결=\"질문한다\", 연결=\"질문하고\", 관형=\"물은\"):\n"
                           "    출력(말)\n\"가\"를 질문하고\n\"나\"를 물은 뒤\n\"다\"를 질문한다\n", "가\n나\n다\n");
}

TEST(GeneralVerbTest, RejectBadDeclarations) {
    expectError("함수 읽기(문자 값) 활용:\n    출력(값)\n", "기본형");
    expectError("함수 듣다(문자 값) 활용(관형=\"들은\", 관형=\"듣은\"):\n    출력(값)\n", "중복");
    expectError("함수 듣다(문자 값) 활용(관형=\"들은 뒤\"):\n    출력(값)\n", "한 낱말");
    expectError("함수 듣다(문자 값) 활용(관형=\"만약\"):\n    출력(값)\n", "한 낱말");
    expectError("함수 듣다(문자 값) 활용(종결=\"듣고\"):\n    출력(값)\n", "종결형과 연결형");
}

TEST(GeneralVerbTest, ExactNameAndNoOptIn) {
    expectSameOutputOnBoth("함수 읽다(정수 값) 활용:\n    출력(1)\n함수 읽는다(정수 값):\n    출력(2)\n"
                           "3을 읽는다\n읽다(3)\n", "2\n1\n");
    expectError("함수 먹다(정수 값):\n    출력(값)\n1을 먹는다\n", "먹는다");
}

TEST(GeneralVerbTest, ImportAndAmbiguity) {
    const std::string file = "hongik_verb_import.hik";
    std::ofstream(file) << "함수 보내다(문자 내용) 활용:\n    출력(내용)\n";
    expectSameOutputOnBoth("가져오기 \"" + file + "\"\n\"편지\"를 보낸다\n", "편지\n");
    std::remove(file.c_str());
    expectError("함수 울다(정수 값) 활용:\n    출력(값)\n함수 우다(정수 값) 활용:\n    출력(값)\n"
                "1을 운다\n", "모호합니다");
}

TEST(GeneralVerbTest, RegularModifiersAndMixedChain) {
    expectSameOutputOnBoth("함수 보내다(문자 값) -> 문자 활용:\n    리턴 값\n"
                           "함수 만들다(문자 값) -> 문자 활용:\n    리턴 값\n"
                           "함수 읽다(문자 값) -> 문자 활용:\n    리턴 값\n"
                           "함수 듣다(문자 값) 활용(관형=\"들은\"):\n    출력(값)\n"
                           "\"편지\"를 보낸 결과를 출력하고\n\"집\"을 만든 결과를 출력한 뒤\n"
                           "\"시\"를 읽은 결과를 듣는다\n", "편지\n집\n시\n");
}

TEST(GeneralVerbTest, InvalidAnnotationAndCrossRoleConflict) {
    expectError("함수 듣다(문자 값) 활용(관형=\"\"):\n    출력(값)\n", "한 낱말");
    expectError("함수 듣다(문자 값) 활용(관형=들은):\n    출력(값)\n", "큰따옴표");
    expectError("함수 듣다(문자 값) 활용(과거=\"들은\"):\n    출력(값)\n", "활용 항목");
    expectError("함수 듣다(정수 값) 활용(연결=\"읽는다\"):\n    출력(값)\n"
                "함수 읽다(정수 값) 활용:\n    출력(값)\n1을 읽는다\n", "모호합니다");
}

TEST(PredicateTest, ComparisonBoundariesAndElseIf) {
    expectSameOutputOnBoth(R"(체력은 10이다
한도는 10이다
체력이 한도보다 크다면:
    출력(0)
아니면 체력이 한도보다 작다면:
    출력(1)
아니면:
    출력(2)
만약 체력이 0보다 크다면:
    출력(3)
체력이 10보다 크지 않다면:
    출력(4)
체력이 한도보다 작지 않다면:
    출력(5)
)", "2\n3\n4\n5\n");
}

TEST(PredicateTest, MembershipAndFields) {
    expectSameOutputOnBoth(R"(클래스 팀:
    정수 인원 = 2
팀 우리 = 팀()
우리의 인원이 3보다 작다면:
    출력(1)
배열 명단 = ["영희", "민수"]
이름은 "철수"이다
명단에 "영희"가 있다면:
    출력(2)
만약 명단에 이름이 없다면:
    출력(3)
명단에 "민수"가 없다면:
    출력(4)
)", "1\n2\n3\n");
}

TEST(PredicateTest, RegularFileAndPathPolicy) {
    const std::string file = "hongik_empty_predicate_test.txt";
    std::ofstream(file).close();
    expectSameOutputOnBoth("파일은 \"" + file + "\"이다\n파일이 존재한다면:\n    출력(1)\n"
                           "\"hongik_missing_x47.txt\"가 존재하지 않는다면:\n    출력(2)\n"
                           "출력(파일존재(\".\"))\n", "1\n2\n거짓\n");
    std::remove(file.c_str());
    expectError("출력(파일존재(\"../금지\"))\n", "파일 경로");
    expectError("출력(파일존재(1))\n", "문자열");
}

TEST(PredicateTest, PhrasesAreNotReservedAndMalformedHeadersFail) {
    expectSameOutputOnBoth("정수 크다면 = 2\n정수 있다면 = 3\n출력(크다면 + 있다면)\n"
                           "출력(\"파일이 존재하지 않는다면:\")\n", "5\n파일이 존재하지 않는다면:\n");
    expectError("값은 3이다\n값이 0 크다면:\n    출력(1)\n", "[2행] 에러");
    expectError("배열 명단 = [1]\n명단에 1을 있다면:\n    출력(1)\n", "[2행] 에러");
}

// 깨지면: 음수로 선언한 값을 한국어 문장으로 비교할 수 없다.
TEST(PredicateTest, NegativeNumbers) {
    expectSameOutputOnBoth(R"(온도는 -3이다
온도가 -5보다 크다면:
    출력(1)
온도가 -3보다 크지 않다면:
    출력(2)
온도가 -2.5보다 작다면:
    출력(3)
온도가 -5 이상이고 온도가 -1 미만이라면:
    출력(4)
만약 온도가 -9 이하이거나 온도가 -3 이상이라면:
    출력(5)
온도가 -5보다 큰 동안:
    온도를 1만큼 줄인다
출력(온도)
배열 기록 = [-3, 4]
기록에 -3이 있다면:
    출력(6)
기록에 -4가 없다면:
    출력(7)
)", "1\n2\n3\n4\n5\n-5\n6\n7\n");
}

TEST(PredicateTest, MinusNeedsANumber) {
    expectError("온도는 -3이다\n온도가 - 이상이라면:\n    출력(1)\n", "[2행] 에러");
}

const std::string kBuiltinVerbs = "배열 점수 = [3, -2, 1]\n문자 글 = \"a,b\"\n사전 표 = {\"가\": 1}\n"
                                  "함수 양수(정수 값) -> 논리:\n    리턴 값 > 0\n"
                                  "함수 두배(정수 값) -> 정수:\n    리턴 값 * 2\n";

TEST(BuiltinVerbTest, ResultsAreReadAsVerbs) {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"점수를 양수로 걸러낸", "[3, 1]"}, {"점수를 두배로 매핑한", "[6, -4, 2]"}, {"점수를 뒤집은", "[1, -2, 3]"},
        {"글을 \",\"로 분리한", "[a, b]"}, {"[\"a\", \"b\"]를 \"-\"로 합친", "a-b"},
        {"글에서 \"a\"를 \"c\"로 치환한", "c,b"}, {"점수에서 1을 찾은", "2"}, {"\" 가 \"를 자른", "가"},
        {"3.6을 반올림한", "4"}, {"\"3\"을 정수변환한", "3"}, {"3을 문자변환한", "3"}};
    for (const auto& [sentence, output] : cases) {
        expectSameOutputOnBoth(kBuiltinVerbs + sentence + " 결과를 출력한다\n", output + "\n");
    }
}

TEST(BuiltinVerbTest, StatementsAreFinishedAndLinked) {
    expectSameOutputOnBoth(kBuiltinVerbs + "표에 \"나\"를 2로 설정하고\n표에서 \"가\"를 삭제한 뒤\n표를 출력한다\n"
                                           "표에서 \"나\"를 삭제한다\n표를 출력한다\n",
        "{\"나\": 2}\n{}\n");
}

TEST(BuiltinVerbTest, DeclaredVerbsWin) {
    expectSameOutputOnBoth("함수 삭제하다(정수 값):\n    출력(\"내 삭제\")\n1을 삭제한다\n", "내 삭제\n");
    expectSameOutputOnBoth("함수 찾다(정수 값) -> 정수 활용:\n    리턴 값 + 1\n1을 찾은 결과를 출력한다\n", "2\n");
    expectSameOutputOnBoth("함수 분리한다(정수 값):\n    출력(\"내 분리\")\n1을 분리한다\n", "내 분리\n");
    expectError("함수 찾다(정수 값) -> 정수:\n    리턴 값\n1을 찾은 결과를 출력한다\n", "[3행] 에러");
}

TEST(GeneralVerbTest, ImportedAmbiguityIsIndependentOfOrder) {
    const std::string a = "hongik_v2_cry.hik";
    const std::string b = "hongik_v2_other.hik";
    std::ofstream(a) << "함수 울다(정수 값) 활용:\n    출력(1)\n";
    std::ofstream(b) << "함수 우다(정수 값) 활용:\n    출력(2)\n";
    for (const auto& first : {a, b}) {
        const auto imports = "가져오기 \"" + first + "\"\n가져오기 \"" + (first == a ? b : a) + "\"\n";
        expectError(imports + "1을 운다\n", "모호합니다");
        expectSameOutputOnBoth(imports + "울다(1)\n우다(1)\n", "1\n2\n");
    }
    std::remove(a.c_str());
    std::remove(b.c_str());
}
