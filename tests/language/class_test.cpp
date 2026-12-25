#include "run_source_helper.h"
#include <cstdio>
#include <fstream>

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
        EXPECT_NE(run.output.find("함수 호출이 너무 많이 겹쳤습니다"), std::string::npos) << run.output;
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

namespace {
    const std::string kReturningConstructor = R"(클래스 계좌:
    정수 잔액
    생성(정수 금액):
        자기.잔액 = 0
        만약 금액 < 0 라면:
            리턴
        자기.잔액 = 금액
        리턴
)";
} // namespace

TEST(ClassTest, ReturnInAConstructorKeepsTheObject) {
    expectSameOutputOnBoth(kReturningConstructor + R"(계좌 가 = 계좌(-1)
계좌 나 = 계좌(5)
출력(가.잔액, 나.잔액)
)",
        "0 5\n");
}

TEST(ClassTest, ReturnInsideALoopOrTryOfAConstructorKeepsTheObject) {
    expectSameOutputOnBoth(R"(클래스 찾기결과:
    정수 자리
    생성(배열 목록, 정수 찾는값):
        자기.자리 = 0
        각각 정수 값 목록 에서:
            시도:
                만약 값 == 찾는값 라면:
                    리턴
            실패 오류:
                출력(오류)
            자기.자리 += 1
        자기.자리 = -1
출력(찾기결과([4, 5, 6], 5).자리)
출력(찾기결과([4, 5, 6], 9).자리)
시도:
    출력(1 / 0)
실패 오류:
    출력("잡음")
)",
        "1\n-1\n잡음\n");
}

TEST(ClassTest, ReturnInAnInheritedConstructorKeepsTheObject) {
    expectSameOutputOnBoth(kReturningConstructor + R"(클래스 통장 < 계좌:
    함수 두배() -> 정수:
        리턴 자기.잔액 * 2
클래스 적금 < 계좌:
    문자 이름
    생성(정수 금액):
        자기.이름 = "적금"
        부모.생성(금액)
        만약 금액 < 0 라면:
            리턴
        자기.이름 = "큰 적금"
통장 가 = 통장(-1)
통장 나 = 통장(4)
적금 다 = 적금(-1)
적금 라 = 적금(3)
출력(가.두배(), 나.두배())
출력(다.이름, 다.잔액, 라.이름, 라.잔액)
)",
        "0 8\n적금 0 큰 적금 3\n");
}

TEST(ClassTest, FunctionInsideAConstructorReturnsItsOwnValue) {
    expectSameOutputOnBoth(R"(클래스 점:
    정수 x
    생성(정수 a):
        함수 두배(정수 n) -> 정수:
            리턴 n * 2
        자기.x = 두배(a)
출력(점(4).x)
)",
        "8\n");
}

TEST(ClassTest, ParentConstructorCallGivesTheObject) {
    expectSameOutputOnBoth(kReturningConstructor + R"(클래스 적금 < 계좌:
    생성(정수 금액):
        적금 나 = 부모.생성(금액)
        출력(나 == 자기, 나.잔액)
적금 가 = 적금(-1)
적금 다 = 적금(3)
)",
        "참 0\n참 3\n");
}

TEST(FieldDefaultTest, FieldsStartWithTheirDefaults) {
    expectSameOutputOnBoth(R"(정수 시작 = 10
클래스 통장:
    문자 주인
    정수 잔액 = 시작 * 2
    배열 기록 = []
    통장? 다음 = 없음
    함수 계산 = 함수(정수 x) x + 자기.잔액
    생성(문자 주인, 정수 더 = 20):
        자기.주인 = 주인
        자기.잔액 += 더
클래스 묶음:
    통장 첫째 = 통장("영희", 1)
    정수 합 = 자기.첫째의 잔액 + 1
통장 철수 = 통장("철수")
출력(철수.주인, 철수.잔액, 철수.기록, 철수.다음, 철수.계산(2))
묶음 모음 = 묶음()
출력(모음.첫째.주인, 모음.합)
)",
        "철수 40 [] 없음 42\n영희 22\n");
}

TEST(FieldDefaultTest, EveryObjectGetsItsOwnValue) {
    expectSameOutputOnBoth(R"(클래스 가방:
    배열 물건 = []
가방 a = 가방()
가방 b = 가방()
a.물건에 "책"을 추가
출력(a.물건, b.물건)
)",
        "[책] []\n");
}

TEST(FieldDefaultTest, ParentFieldsComeFirstAndTheConstructorLast) {
    const std::string classes = R"(함수 값(정수 x) -> 정수:
    출력(x)
    리턴 x
클래스 가:
    정수 a = 값(1)
    정수 b = 값(자기.a + 1)
    생성(정수 z = 값(4)):
        출력("생성", z)
    함수 둘째() -> 정수:
        리턴 자기.b
클래스 나 < 가:
    정수 c = 값(부모.둘째() + 1)
클래스 다 < 나:
    정수 d = 값(100)
    생성():
        부모.생성(5)
        출력(자기.a, 자기.d)
)";
    expectSameOutputOnBoth(classes + "나 x = 나()\n출력(x.c)\n", "1\n2\n3\n4\n생성 4\n3\n");
    expectSameOutputOnBoth(classes + "다 x = 다()\n출력(x.c)\n", "1\n2\n3\n100\n생성 5\n1 100\n3\n");
}

TEST(FieldDefaultTest, RedeclaredFieldReplacesTheParentDefault) {
    expectSameOutputOnBoth(R"(클래스 가:
    정수 a = 1
    정수 b = 2
클래스 나 < 가:
    문자 a = "글"
    정수? b
나 x = 나()
출력(x.a, x.b)
)",
        "글 없음\n");
}

TEST(FieldDefaultTest, RedeclaredDefaultIsComputedInTheParentPlace) {
    const std::string parent = "클래스 가:\n    정수 값 = 1\n    정수 두배 = 자기.값 * 2\n";
    expectSameOutputOnBoth(parent + "클래스 나 < 가:\n    정수 값 = 5\n출력(나().두배, 가().두배)\n", "10 2\n");
    expectSameOutputOnBoth(parent
                               + "클래스 나 < 가:\n    정수 세배 = 자기.값 * 3\n"
                                 "클래스 다 < 나:\n    정수 값 = 7\n출력(다().두배, 다().세배)\n",
        "14 21\n");
    expectSameOutputOnBoth(parent
                               + "클래스 나 < 가:\n    정수 값 = 5\n    정수 두배 = 자기.값 * 20\n"
                                 "클래스 다 < 나:\n    정수 값 = 6\n출력(다().두배, 나().두배)\n",
        "120 100\n");
    expectSameOutputOnBoth("클래스 가:\n    정수 값\n    정수 두배 = 자기.값 * 2\n"
                           "클래스 나 < 가:\n    정수 값 = 5\n출력(나().두배)\n",
        "10\n");
    expectSameOutputOnBoth("클래스 가:\n    정수 값 = 1\n    정수 두배 = 자기.값 * 2\n"
                           "클래스 나 < 가:\n    정수? 값\n    정수 두배 = 0\n"
                           "클래스 다 < 나:\n    정수 값 = 3\n    정수 두배 = 자기.값 * 2\n출력(다().두배, 나().값)\n",
        "6 없음\n");
}

TEST(FieldDefaultTest, RedeclaredDefaultCannotReadALaterParentField) {
    for (bool useVM : {true, false}) {
        const auto run = runSourceFile(
            "클래스 가:\n    정수 값 = 1\n    정수 뒤 = 3\n클래스 나 < 가:\n    정수 값 = 자기.뒤\n나()\n", useVM);
        EXPECT_EQ(run.output,
            "[5행] 에러: 선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.\n      정수 값 = 자기.뒤\n");
    }
}

TEST(FieldDefaultTest, FieldWrittenTwiceKeepsTheLastDeclaration) {
    for (bool useVM : {true, false}) {
        const auto run =
            runSourceFile("클래스 가:\n    정수 a = \"글\"의 길이\n    정수 a\n    정수 b = 1\n    정수 b = 2\n"
                          "출력(가().a, 가().b)\n",
                useVM, TypeCheckMode::Off);
        EXPECT_EQ(run.output, "없음 2\n");
    }
}

TEST(FieldDefaultTest, DefaultKeepsTheDeclaredType) {
    const auto expectError = [](const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            EXPECT_EQ(runSourceFile(source, useVM, TypeCheckMode::Off).output, expected) << (useVM ? "VM" : "트리워킹");
        }
    };
    expectError("클래스 가:\n    문자 b\n    정수 나이 = \"1\"\n출력(2)\n가()\n",
        "2\n[3행] 에러: '나이'는 정수인데 문자 값을 넣었습니다. 정수변환(값)으로 바꾸세요.\n      정수 나이 = \"1\"\n");
    expectError("클래스 가:\n    정수 a = 없음\n가()\n",
        "[2행] 에러: 선택적 타입이 아닌 변수에 '없음'을 대입할 수 없습니다.\n      정수 a = 없음\n");
    expectError("클래스 가:\n    실수 평균 = 5 / 2\n가()\n",
        "[2행] 에러: '평균'은 실수인데 정수 값을 넣었습니다. 정수끼리 나누면 소수점 아래를 버립니다. / 2.0이나 / "
        "실수변환(값)처럼 실수로 나누세요.\n      실수 평균 = 5 / 2\n");
}

TEST(FieldDefaultTest, FailingDefaultCanBeCaught) {
    expectSameOutputOnBoth(R"(클래스 가:
    정수 a = 1 / 0
    생성(정수 x):
        출력("생성")
시도:
    가(3)
실패 오류:
    출력(오류)
출력([1, 2].매핑(함수(정수 x) x + 1))
)",
        "[줄 2] 0으로 나눌 수 없습니다.\n[2, 3]\n");
}

TEST(FieldDefaultTest, EndlessDefaultStopsWithAnError) {
    for (bool useVM : {true, false}) {
        auto run = runSourceFile("클래스 가:\n    가 다음 = 가()\n가()\n", useVM);
        EXPECT_NE(run.output.find("[2행] 에러: 함수 호출이 너무 많이 겹쳤습니다."), std::string::npos) << run.output;
    }
}

TEST(FieldDefaultTest, ImportedDefaultNamesItsFile) {
    const std::string file = "field_default.hik";
    std::ofstream(file) << "정수 시작 = 3\n클래스 가:\n    정수 a = 시작\n    정수 b = 1 / (시작 - 3)\n"
                           "클래스 나:\n    정수 a = 시작\n    생성():\n        자기.a += 1\n";
    const std::string import = "가져오기 \"" + file + "\"\n";
    expectSameOutputOnBoth(import + "클래스 다 < 나:\n    정수 c = 자기.a * 2\n다 x = 다()\n출력(x.a, x.c)\n", "4 6\n");
    for (bool useVM : {true, false}) {
        EXPECT_EQ(
            runSourceFile(import + "가()\n", useVM).output, "Error: [" + file + " 줄 4] 0으로 나눌 수 없습니다.\n");
        EXPECT_EQ(runSourceFile(import + "클래스 다 < 나:\n    정수 c = 1 / 0\n다()\n", useVM).output,
            "[3행] 에러: 0으로 나눌 수 없습니다.\n      정수 c = 1 / 0\n");
    }
    std::remove(file.c_str());
}

TEST(FieldDefaultTest, ParameterDefaultsReadFields) {
    expectSameOutputOnBoth(R"(클래스 가:
    정수 a = 3
    생성(정수 b = 자기.a + 1):
        자기.a = b
    함수 셋() -> 정수:
        리턴 3
클래스 나 < 가:
    함수 더하기(정수 x = 자기.a, 정수 y = 부모.셋()) -> 정수:
        리턴 x + y
나 x = 나()
출력(x.a, x.더하기(), x.더하기(1))
)",
        "4 7 4\n");
}

TEST(ParentAccessTest, ClassWithoutAParentCannotUseIt) {
    const auto expectError = [](const std::string& source, const std::string& expected) {
        for (bool useVM : {true, false}) {
            const auto run = runSourceFile(source, useVM, TypeCheckMode::Off);
            EXPECT_EQ(run.output.substr(0, run.output.find('\n')), expected) << (useVM ? "VM" : "트리워킹");
        }
    };
    const std::string message = "에러: '부모'는 부모 클래스가 있는 클래스 안에서만 쓸 수 있습니다.";
    expectError("클래스 가:\n    정수 a = 1\n    정수 b = 부모.a\n가()\n", "[3행] " + message);
    expectError("클래스 가:\n    함수 말():\n        출력(부모.말())\n가().말()\n", "[3행] " + message);
    expectError("클래스 가:\n    함수 말():\n        출력(부모)\n가().말()\n", "[3행] " + message);
    expectError("출력(부모)\n", "[1행] " + message);
}

TEST(ClassValueTest, ClassWorksWhereAFunctionIsCalledBack) {
    expectSameOutputOnBoth(R"(클래스 점:
    정수 x = 0
    생성(정수 x):
        자기.x = x
클래스 공장:
    생성():
        자기.틀 = 점
배열 점들 = [3, 1].매핑(점)
출력(점들[0].x, 점들.정렬(함수(점 p) p.x)[0].x, 공장().틀(7).x)
)",
        "3 1 7\n");
}
