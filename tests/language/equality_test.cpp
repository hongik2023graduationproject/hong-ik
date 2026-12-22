#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;

TEST(EqualityTest, CollectionsCompareByContent) {
    expectSameOutputOnBoth(R"(출력([1, [2, "가"]] == [1, [2, "가"]])
출력([1, 2] == [2, 1])
출력([1] != ["1"])
출력((1, 2) == (1, 2))
출력({"가": 1, "나": [2]} == {"나": [2], "가": 1})
출력({"가": 1} != {"가": 2})
)",
        "true\nfalse\ntrue\ntrue\ntrue\ntrue\n");
}

TEST(EqualityTest, InstancesCompareByIdentity) {
    expectSameOutputOnBoth(R"(클래스 점:
    정수 x
점 p = 점()
점 q = p
출력(p == q)
출력(p == 점())
출력(포함([점(), p], q))
)",
        "true\nfalse\ntrue\n");
}

TEST(EqualityTest, MatchCasesOfAnotherTypeDoNotMatch) {
    expectSameOutputOnBoth(R"(함수 이름(배열 상자) -> 문자:
    비교 상자[0]:
        경우 "1":
            리턴 "글자"
        경우 없음:
            리턴 "비었음"
        경우 [1]:
            리턴 "배열"
        경우 1:
            리턴 "숫자"
        기본:
            리턴 "모름"
출력(이름([1]))
출력(이름(["1"]))
출력(이름([없음]))
출력(이름([[1]]))
출력(이름([true]))
)",
        "숫자\n글자\n비었음\n배열\n모름\n");
}

TEST(EqualityTest, SearchDoesNotConfuseTextAndNumbers) {
    expectSameOutputOnBoth("출력(포함([[\"1\"]], [1]))\n출력(찾기([[2], [1]], [1]))\n", "false\n1\n");
}
