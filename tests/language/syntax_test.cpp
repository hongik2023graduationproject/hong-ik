#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    void expectErrorOnBoth(const std::string& source, const std::string& message) {
        for (bool useVM : {true, false}) {
            auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_NE(run.output.find(message), std::string::npos)
                << (useVM ? "VM" : "트리워킹") << ": " << run.output << "\n"
                << source;
        }
    }
    const std::string kPoint = "클래스 점:\n    정수 x\n    생성(정수 x):\n        자기.x = x\n";
} // namespace

TEST(SyntaxTest, BracketsMaySpanLines) {
    expectSameOutputOnBoth(R"(배열 a = [
    1,   // 첫째

    2
]
사전 d = {
    "가": 1,
    "나": [
        2,
        3
    ]
}
함수 더하기(정수 x,
        정수 y) -> 정수:
    리턴 (x
        + y)
만약 길이(
    a) == 2 라면:
    출력(더하기(
        1,
        2
    ))
출력(a)
출력(d["나"])
)",
        "3\n[1, 2]\n[2, 3]\n");
}

TEST(SyntaxTest, UnclosedBracketPointsAtTheOpeningOne) {
    expectErrorOnBoth("출력(1)\n출력((2)\n출력(3)\n", "[2행] 에러: 여는 괄호 '('의 짝이 없습니다.");
}

TEST(SyntaxTest, ReturnWithoutValue) {
    expectSameOutputOnBoth(R"(함수 작으면출력(정수 x):
    만약 x > 1 라면:
        리턴
    출력(x)
작으면출력(1)
작으면출력(2)
)",
        "1\n");
}

TEST(SyntaxTest, QuotesInsideInterpolation) {
    expectSameOutputOnBoth(R"(사전 학생 = {"이름": "민수", "점수": [90, 85]}
출력("{학생["이름"]}님 {학생["점수"][0]}점")
출력("{치환("가나", "나", "다")}!")
출력("{학생[\"이름\"]}")
출력("{" + "글자" + "}")
)",
        "민수님 90점\n가다!\n민수\n{글자}\n");
}

TEST(SyntaxTest, NestedIndexAssignment) {
    expectSameOutputOnBoth(R"(배열 a = [[1, 2], [3, 4]]
a[0][1] = 9
a[1][0] += 5
a[-1][1] -= 1
출력(a)
사전 d = {"수": 1}
d["수"] *= 10
출력(d["수"])
)",
        "[[1, 9], [8, 3]]\n10\n");
}

TEST(SyntaxTest, CompoundAssignmentEvaluatesTheTargetOnce) {
    expectSameOutputOnBoth(R"(배열 a = [1, 2]
함수 번호() -> 정수:
    출력("번호")
    리턴 0
a[번호()] += 10
출력(a)
)",
        "번호\n[11, 2]\n");
}

TEST(SyntaxTest, FieldAssignment) {
    expectSameOutputOnBoth(kPoint + R"(    함수 늘리기():
        자기.x += 1
점 p = 점(3)
p.x = 4
p.x *= 2
p.늘리기()
출력(p.x)
배열 목록 = [점(1), 점(2)]
목록[1].x = 7
출력(목록[1].x)
)",
        "9\n7\n");
}

TEST(SyntaxTest, FieldAssignmentKeepsTheDeclaredType) {
    expectErrorOnBoth(kPoint + "점 p = 점(1)\np.x = \"a\"\n", "'x'은(는) 정수인데 문자 값을 넣었습니다.");
    expectErrorOnBoth(kPoint + "점 p = 점(1)\np.y = 1\n", "인스턴스에 'y' 필드가 존재하지 않습니다.");
}

TEST(SyntaxTest, OnlyVariablesIndexesAndFieldsCanBeAssigned) {
    expectErrorOnBoth("1 + 2 = 3\n", "'='의 왼쪽에는 변수, 인덱스, 필드만 올 수 있습니다.");
}

TEST(SyntaxTest, ClassTypedFieldsBuildALinkedList) {
    expectSameOutputOnBoth(R"(클래스 노드:
    정수 값
    노드? 다음
    생성(정수 값, 노드? 다음 = 없음):
        자기.값 = 값
        자기.다음 = 다음
노드 목록 = 노드(1, 노드(2, 노드(3)))
노드? 지금 = 목록
반복 지금 != 없음 동안:
    출력(지금.값)
    지금 = 지금.다음
)",
        "1\n2\n3\n");
}

TEST(SyntaxTest, ConstructorDefaultsAndParentConstructor) {
    expectSameOutputOnBoth(R"(클래스 동물:
    문자 이름
    정수 나이
    생성(문자 이름, 정수 나이 = 1):
        자기.이름 = 이름
        자기.나이 = 나이
        자기.알리기()
    함수 알리기():
        출력("동물")
클래스 개 < 동물:
    문자 견종
    생성(문자 이름, 문자 견종):
        부모.생성(이름)
        자기.견종 = 견종
    함수 알리기():
        출력("개")
개 d = 개("뽀삐", "진돗개")
출력("{d.이름} {d.나이} {d.견종}")
)",
        "개\n뽀삐 1 진돗개\n");
}

TEST(SyntaxTest, ParentMethodSeesOverriddenMethods) {
    expectSameOutputOnBoth(R"(클래스 동물:
    함수 소리() -> 문자:
        리턴 "..."
    함수 소개() -> 문자:
        리턴 "소리: " + 자기.소리()
클래스 개 < 동물:
    함수 소리() -> 문자:
        리턴 "멍"
    함수 소개() -> 문자:
        리턴 부모.소개() + "!"
출력(개().소개())
)",
        "소리: 멍!\n");
}

TEST(SyntaxTest, KoreanLogicalOperators) {
    expectSameOutputOnBoth(R"(정수 나이 = 20
논리 회원 = false
만약 나이 >= 19 그리고 !회원 라면:
    출력("가입")
출력(회원 또는 나이 < 10)
출력(true 또는 false 그리고 false)
)",
        "가입\n거짓\n참\n");
}

TEST(SyntaxTest, RangeStep) {
    expectSameOutputOnBoth(R"(반복 정수 i = 0 부터 10 전까지 3씩:
    출력(i)
정수 간격 = -2
반복 정수 i = 5 부터 0 전까지 간격 씩:
    만약 i == 3 라면:
        계속
    출력(i)
반복 정수 i = 3 부터 0 전까지:
    출력("안 나옴")
)",
        "0\n3\n6\n9\n5\n1\n");
    expectErrorOnBoth("반복 정수 i = 0 부터 3 전까지 0씩:\n    출력(i)\n", "반복 간격은 0일 수 없습니다.");
}

TEST(SyntaxTest, RangeIncludesTheEndWhenAsked) {
    expectSameOutputOnBoth(R"(반복 정수 i = 1 부터 3 까지 포함:
    출력(i)
반복 정수 i = 0 부터 6 까지 포함 3씩:
    출력(i)
반복 정수 i = 2 부터 0 까지 포함 -1씩:
    출력(i)
반복 정수 i = 0 부터 5 까지 포함 2씩:
    출력(i)
반복 정수 i = 7 부터 7 까지 포함:
    출력(i)
반복 정수 i = 3 부터 1 까지 포함:
    출력("안 나옴")
)",
        "1\n2\n3\n0\n3\n6\n2\n1\n0\n0\n2\n4\n7\n");
    expectErrorOnBoth("반복 정수 i = 1 부터 3 까지 포함\n    출력(i)\n", "콜론(:)이 와야 할 자리");
    expectErrorOnBoth(
        "반복 정수 i = 9223372036854775807 부터 9223372036854775807 까지 포함:\n    출력(1)\n    출력(2)\n",
        "[1행] 에러: 정수 연산 결과가 범위를 넘었습니다.");
    expectErrorOnBoth("반복 정수 i = 0 부터 0 까지 포함 0씩:\n    출력(i)\n", "반복 간격은 0일 수 없습니다.");
}

TEST(SyntaxTest, ForEachWalksDictionaryKeys) {
    expectSameOutputOnBoth(R"(사전 d = {"가": 1, "나": 2}
각각 문자 키 d 에서:
    출력("{키}={d[키]}")
)",
        "가=1\n나=2\n");
}

TEST(SyntaxTest, LineNumbersAfterAMultiLineString) {
    expectErrorOnBoth("문자 s = \"가\n나\"\n출력(없는이름)\n",
        "[3행] 에러: '없는이름'을 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.\n  출력(없는이름)");
}

TEST(SyntaxTest, DigitSeparators) {
    expectSameOutputOnBoth("출력(1_000_000)\n출력(1_000.5)\n", "1000000\n1000.5\n");
}

TEST(SyntaxTest, TrailingCommas) {
    expectSameOutputOnBoth(R"(함수 합(정수 a, 정수 b,) -> 정수:
    리턴 a + b
출력(합(1, 2,))
출력([1, 2,])
출력({"가": 1,})
출력((1, 2,))
)",
        "3\n[1, 2]\n{\"가\": 1}\n(1, 2)\n");
}

TEST(CommentTest, BlockCommentDoesNotAffectBlocks) {
    expectSameOutputOnBoth(R"(만약 true 라면:
/* 본문 앞
여러 줄 */
    출력(1)
/* 한 줄 */
    출력(2)
        /* 깊게 들인
주석 */   // 덧붙인 주석
    /* 앞 주석 */ 출력(3)
출력(4)
/* 끝 */
)",
        "1\n2\n3\n4\n");
    auto run = test_helper::runSourceFile("/* 가\n나 */\n출력(1 / 0)\n", true, TypeCheckMode::Off);
    EXPECT_EQ(run.output.substr(0, run.output.find(']') + 1), "[3행]");
}

TEST(BooleanTest, KoreanAndEnglishWordsAreTheSameValue) {
    expectSameOutputOnBoth(R"HIK(논리 회원 = 참
출력(회원, !회원, 참 == true, 거짓 == false)
출력("{회원}", 문자변환(1 > 2), [참, false])
비교 회원:
    경우 거짓:
        출력("손님")
    경우 참:
        출력("회원")
문자 참값 = "낱말 안의 참"
출력(참값)
)HIK",
        "참 거짓 참 참\n참 거짓 [참, 거짓]\n회원\n낱말 안의 참\n");
}

TEST(BooleanTest, JsonKeepsItsOwnWords) {
    expectSameOutputOnBoth("출력(JSON_직렬화({\"가\": 참, \"나\": 거짓}))\n출력(JSON_파싱(\"[true, false]\"))\n",
        "{\"가\":true,\"나\":false}\n[참, 거짓]\n");
}

TEST(BooleanTest, WordsCannotBeNames) {
    auto run = test_helper::runSourceFile("논리 참 = true\n", true, TypeCheckMode::Off);
    EXPECT_EQ(run.output.substr(0, run.output.find('\n')),
        "[1행] 에러: '참'은 문법에 쓰는 낱말이라 이름으로 쓸 수 없습니다. 다른 이름을 쓰세요.");
}

TEST(OperatorTest, BitOperatorsBindTighterThanComparisonAndLooserThanAddition) {
    expectSameOutputOnBoth(R"(정수 표시 = 6
출력(표시 & 3 == 2, 2 == 표시 & 3, 표시 | 1 > 6, 표시 & 4 != 0 && 표시 & 1 == 0)
출력(표시 & 1 + 1, 1 + 1 | 4, 1 | 2 & 2, 4 | 표시 & 3)
)",
        "참 참 참 참\n2 6 3 6\n");
}

TEST(OperatorTest, AddingArraysMakesANewArray) {
    expectSameOutputOnBoth(R"(배열 a = [1, 2]
배열 b = a
배열 c = a + ["셋", [4]]
c에 5를 추가
출력(a, c, a + a, [] + [])
a += [3]
출력(a, b)
배열 겹 = [[1]]
겹[0] += [2]
배열 이음 = 겹 + 겹
이음[0]에 3을 추가
출력(겹, a[0:1] + a[2:3])
)",
        "[1, 2] [1, 2, 셋, [4], 5] [1, 2, 1, 2] []\n[1, 2, 3] [1, 2]\n[[1, 2, 3]] [1, 3]\n");
}

TEST(OperatorTest, RepeatingTextNamesTheFunctionForIt) {
    const std::string hint =
        "좌항과 우항의 타입을 연산할 수 없습니다. 글자를 되풀이하려면 되풀이(\"가\", 3)처럼 적으세요.";
    expectErrorOnBoth("출력(\"가\" * 3)\n", "[1행] 에러: 문자 * 정수: " + hint);
    expectErrorOnBoth("출력(3 * \"가\")\n", "[1행] 에러: 정수 * 문자: " + hint);
    expectErrorOnBoth("문자 줄 = \"-\"\n줄 *= 10\n", "[2행] 에러: 문자 * 정수: " + hint);
    expectErrorOnBoth("출력([1] * 3)\n", "배열 * 정수: 좌항과 우항의 타입을 연산할 수 없습니다.\n");
    expectErrorOnBoth("출력([1] - [1])\n", "배열 - 배열: 좌항과 우항의 타입을 연산할 수 없습니다.\n");
}
