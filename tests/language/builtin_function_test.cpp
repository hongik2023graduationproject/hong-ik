#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;

TEST(BuiltinFunctionTest, JoinIsTheInverseOfSplit) {
    expectSameOutputOnBoth(R"(출력(합치기(["가", "나", "다"], "-"))
출력(합치기([1, 2.5, true], ", "))
출력(합치기([], ","))
출력(분리("a,b", ",").합치기("+"))
)",
        "가-나-다\n1, 2.5, 참\n\na+b\n");
}

TEST(BuiltinFunctionTest, RoundToDigits) {
    expectSameOutputOnBoth(R"(출력(반올림(3.14159, 2))
출력(반올림(2.675, 1))
출력(반올림(1234.5, -2))
출력(반올림(7, 2))
출력(반올림(3.6))
)",
        "3.14\n2.7\n1200.0\n7.0\n4\n");
}

TEST(BuiltinFunctionTest, RangeAndValues) {
    expectSameOutputOnBoth(R"(출력(범위(0, 5))
출력(범위(5, 0, -2))
출력(범위(1, 4).매핑(함수(정수 x) x * x))
출력(값목록({"가": 1, "나": 2}))
)",
        "[0, 1, 2, 3, 4]\n[5, 3, 1]\n[1, 4, 9]\n[1, 2]\n");
}

TEST(BuiltinFunctionTest, RepeatText) {
    expectSameOutputOnBoth("출력(되풀이(\"가나\", 3))\n출력(\"-\".되풀이(5))\n", "가나가나가나\n-----\n");
}

TEST(BuiltinFunctionTest, PadOnEitherSide) {
    expectSameOutputOnBoth(R"(출력(앞채우기("7", 3, "0"), 채우기("사과", 5, "."))
출력(앞채우기("가나", 5, "·"), 앞채우기("12345", 3, "0"), 앞채우기("abc", 3, "0"), 앞채우기("", 2, "-"))
정수 분 = 5
"9:{앞채우기(문자변환(분), 2, "0")}"을 출력
"3".앞채우기(2, " ")을 출력
)",
        "007 사과...\n···가나 12345 abc --\n9:05\n 3\n");
}

TEST(BuiltinFunctionTest, PadErrorsNameTheFunction) {
    const std::pair<std::string, std::string> cases[] = {
        {"(7, 3, \"0\")", " 함수의 첫 번째 인자는 문자열이어야 합니다."},
        {"(\"7\", \"3\", \"0\")", " 함수의 두 번째 인자는 정수이어야 합니다."},
        {"(\"7\", 3, 0)", " 함수의 세 번째 인자는 문자열이어야 합니다."},
        {"(\"7\", 3, \"00\")", " 함수의 세 번째 인자는 한 글자여야 합니다."},
        {"(\"7\", 3)", " 함수는 인자를 3개 받습니다 (문자열, 길이, 채울문자)."},
    };
    for (const std::string name : {"앞채우기", "채우기"}) {
        for (const auto& [arguments, message] : cases) {
            for (const bool useVM : {true, false}) {
                const auto run = test_helper::runSourceFile(name + arguments + "\n", useVM, TypeCheckMode::Off);
                EXPECT_NE(run.output.find("에러: " + name + message), std::string::npos) << run.output;
            }
        }
    }
}

TEST(BuiltinFunctionTest, FindInText) {
    expectSameOutputOnBoth("출력(찾기(\"안녕 세상\", \"세상\"))\n출력(찾기(\"안녕\", \"x\"))\n", "3\n-1\n");
}

TEST(BuiltinFunctionTest, SortMixesNumbersAndTakesAKey) {
    expectSameOutputOnBoth(R"(출력(정렬([10, 2.5, 9]))
출력(정렬(["다", "가", "나"]))
배열 학생들 = [{"이름": "가", "점수": 70}, {"이름": "나", "점수": 95}, {"이름": "다", "점수": 70}]
각각 사전 학생 정렬(학생들, 함수(사전 s) -s["점수"]) 에서:
    출력(학생["이름"])
출력(["ccc", "a", "bb"].정렬(길이))
)",
        "[2.5, 9, 10]\n[가, 나, 다]\n나\n가\n다\n[a, bb, ccc]\n");
}

TEST(BuiltinFunctionTest, CurrentTime) {
    expectSameOutputOnBoth(R"(사전 지금 = 현재시각()
출력(키목록(지금))
출력(지금["년"] >= 2024, 지금["월"] >= 1 && 지금["월"] <= 12, 지금["일"] >= 1 && 지금["일"] <= 31)
출력(지금["시"] >= 0 && 지금["시"] < 24, 지금["분"] < 60, 지금["초"] <= 60, 끝확인(지금["요일"], "요일"))
)",
        "[년, 월, 일, 요일, 시, 분, 초]\n참 참 참\n참 참 참 참\n");
}

TEST(BuiltinFunctionTest, ReplaceRejectsAnEmptyTarget) {
    expectSameOutputOnBoth("출력(치환(\"가나\", \"나\", \"\"))\n치환(\"가나\", \"\", \"x\")\n",
        "가\n[2행] 에러: 치환 함수의 두 번째 인자는 빈 문자열일 수 없습니다.\n  치환(\"가나\", \"\", \"x\")\n");
}

TEST(BuiltinFunctionTest, EulersNumberKeepsItsOldName) {
    expectSameOutputOnBoth("출력(자연상수())\n출력(자연상수() == 자연수e())\n", "2.718281828459045\n참\n");
}
