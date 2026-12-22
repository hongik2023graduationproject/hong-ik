#include "run_source_helper.h"

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {
    const std::string kPoint = R"(클래스 점:
    정수 x
    생성(정수 a):
        자기.x = a
    함수 값() -> 정수:
        리턴 자기.x
    함수 더하기(정수 b) -> 정수:
        리턴 자기.x + b
)";
} // namespace

TEST(ClassTest, MethodCallOnConstructorResult) {
    expectSameOutputOnBoth(kPoint + "출력(점(3).값())\n", "3\n");
}

TEST(ClassTest, ConstructorInsideLargerExpression) {
    expectSameOutputOnBoth(
        kPoint + "출력(1 + 점(3).값() + 점(4).값())\n배열 목록 = [점(1), 점(2)]\n출력(길이(목록))\n", "8\n2\n");
}

TEST(ClassTest, InstanceCreatedInsideTopLevelForEach) {
    expectSameOutputOnBoth(kPoint + R"(각각 정수 i [1, 2] 에서:
    점 p = 점(i)
    출력(p.값())
)",
        "1\n2\n");
}

TEST(ClassTest, ParentMethodCall) {
    expectSameOutputOnBoth(R"(클래스 동물:
    문자 이름
    생성(문자 이름):
        자기.이름 = 이름
    함수 소개(문자 인사) -> 문자:
        리턴 인사 + " " + 자기.이름
클래스 개 < 동물:
    함수 소개(문자 인사) -> 문자:
        리턴 부모.소개(인사) + " 멍"
출력(개("뽀삐").소개("안녕"))
)",
        "안녕 뽀삐 멍\n");
}

TEST(ClassTest, ParentRefersToTheClassThatDefinesTheMethod) {
    expectSameOutputOnBoth(R"(클래스 가:
    함수 이름() -> 문자:
        리턴 "가"
클래스 나 < 가:
    함수 이름() -> 문자:
        리턴 부모.이름() + "나"
클래스 다 < 나:
    함수 다른이름() -> 문자:
        리턴 "다"
클래스 라 < 다:
    함수 이름() -> 문자:
        리턴 부모.이름() + "라"
출력(다().이름())
출력(라().이름())
)",
        "가나\n가나라\n");
}

TEST(ClassTest, BothBackendsRejectWrongMethodArgumentType) {
    const std::string source = kPoint + "점 p = 점(1)\n출력(p.더하기(\"b\"))\n";
    for (bool useVM : {true, false}) {
        auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("인자 타입 오류: 1번째 인자"), std::string::npos) << run.output;
    }
}

TEST(ClassTest, BothBackendsRejectWrongConstructorArgumentType) {
    const std::string source = kPoint + "점 p = 점(\"글자\")\n출력(\"도달\")\n";
    for (bool useVM : {true, false}) {
        auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("인자 타입 오류: 1번째 인자"), std::string::npos) << run.output;
        EXPECT_EQ(run.output.find("도달"), std::string::npos) << run.output;
    }
}

TEST(ClassTest, EndlessMethodRecursionStopsWithAnError) {
    const std::string source = R"(클래스 점:
    함수 무한() -> 정수:
        리턴 자기.무한()
출력(점().무한())
)";
    for (bool useVM : {true, false}) {
        auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("초과했습니다"), std::string::npos) << run.output;
    }
}

TEST(ClassTest, ChildInstanceIsAcceptedWhereParentIsDeclared) {
    expectSameOutputOnBoth(R"(클래스 동물:
    함수 소리() -> 문자:
        리턴 "..."
클래스 개 < 동물:
    함수 소리() -> 문자:
        리턴 "멍"
함수 울기(동물 a) -> 문자:
    리턴 a.소리()
함수 만들기() -> 동물:
    리턴 개()
출력(울기(개()))
출력(만들기().소리())
)",
        "멍\n멍\n");
}
