#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;

TEST(ValueTest, TupleReadsLikeAnArray) {
    expectSameOutputOnBoth(R"(튜플 t = (1, 2, 3)
출력(t[-1])
출력(길이(t))
출력(t.길이())
출력(포함(t, 2))
정수 합 = 0
각각 정수 i t 에서:
    합 += i
출력(합)
)",
        "3\n3\n3\ntrue\n6\n");
}

TEST(ValueTest, FloatsPrintTheShortestExactForm) {
    expectSameOutputOnBoth(R"(출력(0.0000001)
출력(1.0 / 3.0)
출력(2.0)
출력(0.1)
출력(175.5)
출력(2 ** 100)
출력(제곱근(2))
출력("{0.5}")
출력(문자변환(1.25))
출력(JSON_직렬화([0.1, 3.0]))
)",
        "1e-07\n0.3333333333333333\n2.0\n0.1\n175.5\n1.2676506002282294e+30\n1.4142135623730951\n0.5\n1.25\n[0.1,3.0]"
        "\n");
}

TEST(ValueTest, GeneratorYieldsFromEveryKindOfBlock) {
    expectSameOutputOnBoth(R"(함수 세기(정수 끝) -> 정수:
    반복 정수 i = 0 부터 끝 까지:
        비교 i:
            경우 1:
                계속
            기본:
                생산 i
        시도:
            생산 10 / (i - 2)
        실패 오류:
            생산 -1
각각 정수 n 세기(4) 에서:
    출력(n)
)",
        "0\n-5\n2\n-1\n3\n10\n");
}

TEST(ValueTest, GeneratorHelpersKeepTheirOwnValues) {
    expectSameOutputOnBoth(R"(함수 안(정수 x) -> 정수:
    생산 x
    생산 x + 1
함수 밖() -> 정수:
    생산 0
    각각 정수 i 안(5) 에서:
        생산 i
각각 정수 n 밖() 에서:
    출력(n)
)",
        "0\n5\n6\n");
}

TEST(ValueTest, OnlyATrailingExpressionIsPrintedAtTheEnd) {
    expectSameOutputOnBoth("정수 x = 1\nx + 1\n", "2\n");
    expectSameOutputOnBoth("출력(1)\n정수 x = 5\n", "1\n");
    expectSameOutputOnBoth("정수 i = 0\n반복 i < 3 동안:\n    i += 1\n", "");
}

TEST(ValueTest, DictionaryKeepsInsertionOrder) {
    expectSameOutputOnBoth(R"(사전 학생 = {"이름": "민수", "나이": 20, "가입": true}
학생["새것"] = 1
학생["이름"] = "지연"
출력(학생)
삭제(학생, "나이")
학생["나이"] = 21
출력(키목록(학생))
출력(값목록(학생))
출력(JSON_직렬화(JSON_파싱("\{\"z\": 1, \"a\": 2\}")))
각각 문자 키 학생 에서:
    출력(학생[키])
)",
        "{\"이름\": 지연, \"나이\": 20, \"가입\": true, \"새것\": 1}\n[이름, 가입, 새것, 나이]\n[지연, true, 1, 21]\n"
        "{\"z\":1,\"a\":2}\n지연\ntrue\n1\n21\n");
}
