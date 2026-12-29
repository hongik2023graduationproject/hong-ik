#include "analysis/type_checker.h"
#include "syntax/lexer.h"
#include "runtime/builtin_registry.h"
#include "runtime/builtin_signatures.h"
#include "syntax/source.h"
#include "analysis/type.h"
#include <gtest/gtest.h>
#include <sstream>
#include <string>
#include <unordered_set>

namespace {

// 소스 문자열 → AST → TypeChecker 진단. 파일 모드와 같은 parseSource를 쓴다.
TypeChecker::Result checkSource(TypeChecker& tc, const std::string& source) {
    auto parsed = parseSource(source);
    if (!parsed.errors.empty()) {
        ADD_FAILURE() << "parse error: " << parsed.errors.front();
    }
    return tc.check(parsed.program);
}

// 단일 진단 검증 헬퍼
void expectSingleDiagnostic(const TypeChecker::Result& result, const std::string& code) {
    ASSERT_EQ(result.diagnostics.size(), 1u);
    EXPECT_EQ(result.diagnostics[0].code, code);
}

} // namespace

// Phase A 정적 타입 시스템 — Type 계층 단위 테스트
// spec: docs/superpowers/specs/2026-05-19-static-type-system-design.md (1.1)

TEST(TypeTest, AssignabilityRules) {
    auto integer = makePrim(ObjectType::INTEGER);
    auto floating = makePrim(ObjectType::FLOAT);
    auto str = makePrim(ObjectType::STRING);
    auto nullObj = makePrim(ObjectType::NULL_OBJ);
    auto optInteger = makeOptional(makePrim(ObjectType::INTEGER));
    auto any = makeAny();
    auto never = makeNever();

    // T <- T 동일 OK
    EXPECT_TRUE(integer->isAssignableFrom(*integer));

    // T <- U (다른 Prim) 거부
    EXPECT_FALSE(integer->isAssignableFrom(*str));

    // 실수 <- 정수 자동 승격 거부 (spec 1.1, Task 0 결과 박제)
    EXPECT_FALSE(floating->isAssignableFrom(*integer));

    // T? <- T 좁히기 OK
    EXPECT_TRUE(optInteger->isAssignableFrom(*integer));

    // T? <- 없음 OK
    EXPECT_TRUE(optInteger->isAssignableFrom(*nullObj));

    // T <- 없음 거부
    EXPECT_FALSE(integer->isAssignableFrom(*nullObj));

    // any <- * / * <- any 항상 OK
    EXPECT_TRUE(any->isAssignableFrom(*integer));
    EXPECT_TRUE(any->isAssignableFrom(*optInteger));
    EXPECT_TRUE(integer->isAssignableFrom(*any));
    EXPECT_TRUE(optInteger->isAssignableFrom(*any));

    // never 양방향 통과 (cascade 차단)
    EXPECT_TRUE(never->isAssignableFrom(*integer));
    EXPECT_TRUE(integer->isAssignableFrom(*never));
    EXPECT_TRUE(optInteger->isAssignableFrom(*never));
}

// plan B-2 Task 1: InstanceType 서브타이핑 (spec D5)
TEST(TypeTest, InstanceSubtyping) {
    auto animal = makeInstance("동물", {});
    auto dog = makeInstance("강아지", {"동물"});
    auto cat = makeInstance("고양이", {"동물"});

    EXPECT_TRUE(animal->isAssignableFrom(*dog));   // 부모 <- 자식
    EXPECT_FALSE(dog->isAssignableFrom(*animal));  // 자식 <- 부모 거부
    EXPECT_FALSE(dog->isAssignableFrom(*cat));     // 형제 거부
    EXPECT_TRUE(dog->isAssignableFrom(*dog));      // 동일
    EXPECT_TRUE(makeAny()->isAssignableFrom(*dog));
    EXPECT_TRUE(dog->isAssignableFrom(*makeNever()));
    EXPECT_FALSE(dog->isAssignableFrom(*makePrim(ObjectType::INTEGER)));
    // Optional 래핑: 동물? <- 강아지
    EXPECT_TRUE(makeOptional(makeInstance("동물", {}))->isAssignableFrom(*dog));
}

// plan Task 3 게이트: 시그니처 테이블 ↔ BuiltinRegistry 1:1 매칭.
// 시그니처 표와 레지스트리는 같은 이름을 담는다.
TEST(BuiltinSignaturesTest, MatchesRegistry) {
    const auto& registryNames = BuiltinRegistry::names();

    std::unordered_set<std::string> tableNames;
    for (const auto& sig : kBuiltinSignatures) {
        EXPECT_TRUE(tableNames.insert(sig.name).second) << "시그니처 중복: " << sig.name;
        EXPECT_TRUE(registryNames.count(sig.name)) << "레지스트리에 없는 시그니처: " << sig.name;
        EXPECT_LE(sig.minArity, sig.maxArity) << sig.name;
        EXPECT_GE(sig.minArity, 0) << sig.name;
    }

    for (const auto& name : registryNames) {
        EXPECT_TRUE(tableNames.count(name)) << "시그니처 누락: " << name;
    }

    EXPECT_EQ(tableNames.size(), registryNames.size());
}

// plan Task 4 게이트
TEST(TypeCheckerTest, EmptyProgram) {
    TypeChecker tc;
    auto result = tc.check(std::make_shared<Program>());
    EXPECT_TRUE(result.diagnostics.empty());
    EXPECT_FALSE(result.hasErrors());
}

TEST(TypeCheckerTest, BuiltinResolved) {
    TypeChecker tc;
    auto result = checkSource(tc, "출력(\"안녕\")\n");
    EXPECT_TRUE(result.diagnostics.empty());  // 빌트인 prepopulate로 TC006 미발화
}

// ---- plan Task 6: TC001/TC002 + Z2 AST 노드 6종 ----

TEST(TypeCheckerTest, TC001_DeclTypeMismatch) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 x = \"hello\"\n"), "TC001");
}

TEST(TypeCheckerTest, TC001_DeclTypeMatch) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수 x = 10\n").diagnostics.empty());
}

TEST(TypeCheckerTest, TC001_OptionalAcceptsNull) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수? z = 없음\n").diagnostics.empty());
}

TEST(TypeCheckerTest, TC001_NonNullRejectsNull) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 y = 없음\n"), "TC001");
}

TEST(TypeCheckerTest, TC001_EmptyArray) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "배열 a = []\n").diagnostics.empty());
}

TEST(TypeCheckerTest, TC001_MixedArrayFlat) {
    TypeChecker tc;
    // Phase A: 원소 타입 무시, 평면 ARRAY 처리 (spec D2.2)
    EXPECT_TRUE(checkSource(tc, "배열 a = [1, \"x\"]\n").diagnostics.empty());
}

TEST(TypeCheckerTest, TC002_ReassignMismatch) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 x = 1\nx = \"a\"\n"), "TC002");
}

TEST(TypeCheckerTest, TC002_ReassignMatch) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수 x = 1\nx = 2\n").diagnostics.empty());
}

TEST(TypeCheckerTest, Z2_ForEachNoFalsePositive) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "각각 정수 원소 [1, 2, 3] 에서:\n"
        "    출력(원소)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, Z2_ForRangeNoFalsePositive) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "반복 정수 i = 0 부터 10 전까지:\n"
        "    출력(i)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, Z2_TryCatchNoFalsePositive) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "시도:\n"
        "    정수 x = 1 / 0\n"
        "실패 오류:\n"
        "    출력(오류)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, Z2_MatchNoFalsePositive) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "정수 x = 1\n"
        "비교 x:\n"
        "    경우 1:\n"
        "        출력(\"일\")\n"
        "    기본:\n"
        "        출력(\"기타\")\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, Z2_IndexAssignmentNoCheck) {
    TypeChecker tc;
    // IndexAssignment는 타입 일치 검사 안 함 (spec D6.5)
    auto result = checkSource(tc,
        "배열 a = [1, 2, 3]\n"
        "a[0] = \"x\"\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

// ---- plan Task 7: TC006 미선언 식별자 + 식별자 추론 ----

TEST(TypeCheckerTest, TC006_UndeclaredIdentifier) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 x = foo\n"), "TC006");
}

TEST(TypeCheckerTest, TC006_UndeclaredInBinaryNoCascade) {
    TypeChecker tc;
    // NeverType 전파로 이항 연산·대입에서 추가 진단 없음 (spec 1.1.2)
    expectSingleDiagnostic(checkSource(tc, "정수 x = 미선언 + 1\n"), "TC006");
}

TEST(TypeCheckerTest, IdentifierInfersDeclaredType) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 x = 1\n문자 s = x\n"), "TC001");
}

TEST(TypeCheckerTest, IdentifierMatchingTypeOk) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수 x = 1\n정수 y = x\n").diagnostics.empty());
}

// ---- plan Task 8: TC101/TC102/TC103 함수 호출/리턴 (top-down) ----

TEST(TypeCheckerTest, TC102_ArgTypeMismatch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 f(정수 a) -> 정수:\n"
        "    리턴 a\n"
        "f(\"x\")\n");
    expectSingleDiagnostic(result, "TC102");
}

TEST(TypeCheckerTest, TC101_ArgCountMismatch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 f(정수 a) -> 정수:\n"
        "    리턴 a\n"
        "f()\n");
    expectSingleDiagnostic(result, "TC101");
}

TEST(TypeCheckerTest, TC103_ReturnTypeMismatch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 f() -> 정수:\n"
        "    리턴 \"a\"\n");
    expectSingleDiagnostic(result, "TC103");
}

TEST(TypeCheckerTest, FunctionCallOk) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 f() -> 정수:\n"
        "    리턴 1\n"
        "정수 x = f()\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, RecursionOk) {
    TypeChecker tc;
    // 본문 진입 직전 declare → 재귀 호출 가능 (spec 2.3)
    auto result = checkSource(tc,
        "함수 사실() -> 정수:\n"
        "    리턴 사실()\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, ForwardReferenceIsTC006) {
    TypeChecker tc;
    // hoisting 미지원 (spec D3.1) — evaluator도 런타임 실패하는 케이스
    auto result = checkSource(tc,
        "정수 x = 나중에()\n"
        "함수 나중에() -> 정수:\n"
        "    리턴 1\n");
    expectSingleDiagnostic(result, "TC006");
}

TEST(TypeCheckerTest, UndeclaredFunctionCallSingleTC006) {
    TypeChecker tc;
    // NeverType 차단으로 TC101/TC102 추가 발화 없음
    expectSingleDiagnostic(checkSource(tc, "없는함수(1)\n"), "TC006");
}

TEST(TypeCheckerTest, TC101_BuiltinArity) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "길이()\n"), "TC101");
}

TEST(TypeCheckerTest, HigherOrderSpecialOpsResolved) {
    TypeChecker tc;
    // 매핑/걸러내기/줄이기는 빌트인 맵에 없는 특수 연산자 — TC006 미발화
    auto result = checkSource(tc,
        "함수 두배(정수 x) -> 정수:\n"
        "    리턴 x * 2\n"
        "배열 a = [1, 2, 3]\n"
        "배열 b = 매핑(a, 두배)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

// ---- plan Task 9: TC501 Nullable 미해제 ----

TEST(TypeCheckerTest, TC501_BinaryOnOptional) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수? x = 없음\nx + 1\n"), "TC501");
}

TEST(TypeCheckerTest, TC501_EqualityExempt) {
    TypeChecker tc;
    // null 체크 패턴 `x == 없음`은 예외 (spec 3 TC501)
    auto result = checkSource(tc, "정수? x = 10\n논리 b = x == 없음\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC501_IndexOnOptional) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "배열? a = 없음\na[0]\n"), "TC501");
}

TEST(TypeCheckerTest, TC501_OptionalToNonNullIsTC001) {
    TypeChecker tc;
    // 대입 검사가 먼저 — TC501 아님 (plan Task 9)
    expectSingleDiagnostic(checkSource(tc, "정수? x = 없음\n정수 y = x\n"), "TC001");
}

TEST(TypeCheckerTest, NarrowingInThenBranch) {
    TypeChecker tc;
    // Phase B-1: x != 없음 분기 안에서 inner 타입으로 좁힘 (spec D3)
    auto result = checkSource(tc,
        "정수? x = 10\n"
        "만약 x != 없음 라면:\n"
        "    정수 y = x + 1\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, NarrowingEqNullInElseBranch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "정수? x = 10\n"
        "만약 x == 없음 라면:\n"
        "    출력(\"널\")\n"
        "아니면:\n"
        "    정수 y = x + 1\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, NarrowingAndCombination) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "정수? a = 1\n"
        "정수? b = 2\n"
        "만약 a != 없음 && b != 없음 라면:\n"
        "    정수 c = a + b\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, NarrowingCanceledByReassign) {
    TypeChecker tc;
    // 분기 내 재대입은 원(Optional) 타입 기준 + 좁힘 해제 (spec D3)
    auto result = checkSource(tc,
        "정수? x = 10\n"
        "만약 x != 없음 라면:\n"
        "    x = 없음\n"
        "    x + 1\n");
    expectSingleDiagnostic(result, "TC501");  // 재대입 자체는 TC002 아님 (원타입 Optional)
}

TEST(TypeCheckerTest, NoNarrowingOutsideBranch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "정수? x = 없음\n"
        "만약 x != 없음 라면:\n"
        "    출력(\"ok\")\n"
        "x + 1\n");
    expectSingleDiagnostic(result, "TC501");
}

TEST(TypeCheckerTest, NoNarrowingInElseOfNeq) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "정수? x = 없음\n"
        "만약 x != 없음 라면:\n"
        "    출력(\"ok\")\n"
        "아니면:\n"
        "    x + 1\n");
    expectSingleDiagnostic(result, "TC501");
}

// ---- plan Task 10: 클래스 처리 (spec D6) ----

namespace {
const char* kPointClass =
    "클래스 점:\n"
    "    정수 x\n"
    "    정수 y\n"
    "    생성(정수 a, 정수 b):\n"
    "        자기.x = a\n"
    "        자기.y = b\n"
    "    함수 합() -> 정수:\n"
    "        리턴 자기.x + 자기.y\n";
} // namespace

TEST(TypeCheckerTest, ClassConstructorOk) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점 p = 점(3, 4)\n출력(p.x)\n출력(p.합())\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC101_ConstructorArity) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, std::string(kPointClass) + "점 p = 점(3)\n"), "TC101");
}

TEST(TypeCheckerTest, MethodBodyNowTraversed) {
    TypeChecker tc;
    // Phase B-2: 본문 진입 — `자기.이름 + 1`(문자+정수)은 TC601 (Phase A의 미진입 의도 반전)
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "    생성(문자 이름):\n"
        "        자기.이름 = 이름\n"
        "    함수 인사() -> 정수:\n"
        "        리턴 자기.이름 + 1\n");
    ASSERT_FALSE(result.diagnostics.empty());
    EXPECT_EQ(result.diagnostics[0].code, "TC601");
}

TEST(TypeCheckerTest, AddingArraysGivesAnArray) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "배열 a = [1] + [2]\na += [3]\n").diagnostics.empty());
    expectSingleDiagnostic(checkSource(tc, "정수 x = [1] + [2]\n"), "TC001");
    expectSingleDiagnostic(checkSource(tc, "배열 x = [1] * 2\n"), "TC601");
}

TEST(TypeCheckerTest, FieldDefaultKeepsTheDeclaredType) {
    TypeChecker tc;
    auto wrong = checkSource(tc, "클래스 가:\n    문자 b\n    정수 a = \"1\"\n");
    expectSingleDiagnostic(wrong, "TC001");
    EXPECT_EQ(wrong.diagnostics[0].line, 3);
    EXPECT_EQ(wrong.diagnostics[0].message, "'정수' 타입 변수 'a'에 '문자' 값을 대입할 수 없습니다.");
    expectSingleDiagnostic(checkSource(tc, "클래스 가:\n    정수 a = 없음\n"), "TC001");
    expectSingleDiagnostic(checkSource(tc, "클래스 가:\n    정수 a = 1\n    정수 b = a2\n"), "TC006");
    EXPECT_TRUE(checkSource(tc, "클래스 가:\n    가? 앞 = 없음\n    정수 a = 나중()\n    정수 b = 자기.a + 1\n"
                                "함수 나중() -> 정수:\n    리턴 1\n")
                    .diagnostics.empty());
}

TEST(TypeCheckerTest, TC002_SelfFieldTypeMismatch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 점:\n"
        "    정수 x\n"
        "    생성(정수 a):\n"
        "        자기.x = \"문자\"\n");
    expectSingleDiagnostic(result, "TC002");
}

TEST(TypeCheckerTest, TC103_MethodReturnMismatch) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 점:\n"
        "    정수 x\n"
        "    생성(정수 a):\n"
        "        자기.x = a\n"
        "    함수 이름() -> 문자:\n"
        "        리턴 자기.x\n");
    expectSingleDiagnostic(result, "TC103");
}

TEST(TypeCheckerTest, DynamicFieldRegistered) {
    TypeChecker tc;
    // 부록 C: 동적 필드는 양 런타임 허용 — 진단 없이 등록되고 메서드에서 보임
    auto result = checkSource(tc,
        "클래스 동적:\n"
        "    정수 x\n"
        "    생성(정수 a):\n"
        "        자기.x = a\n"
        "        자기.y = a + 1\n"
        "    함수 와이() -> 정수:\n"
        "        리턴 자기.y\n"
        "동적 d = 동적(5)\n"
        "출력(d.와이())\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC006_DirectMethodCallInBody) {
    TypeChecker tc;
    // 자기 없는 메서드 직접 호출은 양 런타임 거부 (부록 C) — TC006 정당
    auto result = checkSource(tc,
        "클래스 직접:\n"
        "    정수 x\n"
        "    생성(정수 a):\n"
        "        자기.x = a\n"
        "    함수 첫째() -> 정수:\n"
        "        리턴 둘째()\n"
        "    함수 둘째() -> 정수:\n"
        "        리턴 9\n");
    expectSingleDiagnostic(result, "TC006");
}

TEST(TypeCheckerTest, MethodMutualReferenceViaSelf) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 상호:\n"
        "    정수 x\n"
        "    생성(정수 a):\n"
        "        자기.x = a\n"
        "    함수 첫째() -> 정수:\n"
        "        리턴 자기.둘째()\n"
        "    함수 둘째() -> 정수:\n"
        "        리턴 7\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC006_UndeclaredParentClass) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 강아지 < 모름:\n"
        "    정수 나이\n");
    expectSingleDiagnostic(result, "TC006");
}

TEST(TypeCheckerTest, InheritanceDeclaredParentOk) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "클래스 강아지 < 동물:\n"
        "    정수 나이\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, InheritedConstructorArity) {
    TypeChecker tc;
    // 자식이 생성자를 정의하지 않으면 부모 생성자를 상속 (런타임 실측 2026-06-11)
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "    생성(문자 이름):\n"
        "        자기.이름 = 이름\n"
        "클래스 강아지 < 동물:\n"
        "    함수 소리() -> 문자:\n"
        "        리턴 \"멍멍\"\n"
        "강아지 뽀삐 = 강아지(\"뽀삐\")\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, OwnConstructorOverridesInherited) {
    TypeChecker tc;
    // 자식이 자체 생성자를 정의하면 그 arity 사용
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "    생성(문자 이름):\n"
        "        자기.이름 = 이름\n"
        "클래스 로봇개 < 동물:\n"
        "    정수 버전\n"
        "    생성(문자 이름, 정수 버전):\n"
        "        자기.이름 = 이름\n"
        "        자기.버전 = 버전\n"
        "로봇개 r = 로봇개(\"알파\")\n");
    expectSingleDiagnostic(result, "TC101");
}

// ---- plan B-2 Task 2: InstanceType 적용 + 서브타이핑 ----

TEST(TypeCheckerTest, SubtypeAssignmentOk) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "    생성(문자 이름):\n"
        "        자기.이름 = 이름\n"
        "클래스 강아지 < 동물:\n"
        "    함수 소리() -> 문자:\n"
        "        리턴 \"멍멍\"\n"
        "동물 a = 강아지(\"뽀삐\")\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, SiblingAssignmentRejected) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "클래스 강아지 < 동물:\n"
        "    정수 나이\n"
        "클래스 고양이 < 동물:\n"
        "    정수 나이\n"
        "강아지 d = 고양이()\n");
    expectSingleDiagnostic(result, "TC001");
}

// ---- plan B-2 Task 3: TC201 미지 멤버 + 멤버 타입 추론 ----

TEST(TypeCheckerTest, TC201_UnknownField) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점 p = 점(1, 2)\n출력(p.없는것)\n");
    expectSingleDiagnostic(result, "TC201");
}

TEST(TypeCheckerTest, TC201_UnknownMethod) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점 p = 점(1, 2)\np.없는것()\n");
    expectSingleDiagnostic(result, "TC201");
}

TEST(TypeCheckerTest, FieldTypeInferred) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점 p = 점(1, 2)\n문자 s = p.x\n");
    expectSingleDiagnostic(result, "TC001");  // x는 정수 필드
}

TEST(TypeCheckerTest, MethodReturnTypeInferred) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점 p = 점(1, 2)\n문자 s = p.합()\n");
    expectSingleDiagnostic(result, "TC001");  // 합() -> 정수
}

TEST(TypeCheckerTest, TC101_MethodArity) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점 p = 점(1, 2)\np.합(1)\n");
    expectSingleDiagnostic(result, "TC101");
}

TEST(TypeCheckerTest, InheritedMemberOk) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "클래스 동물:\n"
        "    문자 이름\n"
        "    생성(문자 이름):\n"
        "        자기.이름 = 이름\n"
        "    함수 소개() -> 문자:\n"
        "        리턴 자기.이름\n"
        "클래스 강아지 < 동물:\n"
        "    함수 소리() -> 문자:\n"
        "        리턴 \"멍멍\"\n"
        "강아지 d = 강아지(\"뽀삐\")\n"
        "문자 n = d.이름\n"
        "문자 s = d.소개()\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, BuiltinMethodChainingSilent) {
    TypeChecker tc;
    // 내장 타입 메서드 체이닝 (evaluator methodMap) — 좌항이 InstanceType이 아니므로 침묵
    auto result = checkSource(tc, "문자 s = \"가나\"\n출력(s.길이())\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC501_MemberAccessOnOptionalClass) {
    TypeChecker tc;
    auto result = checkSource(tc, std::string(kPointClass) + "점? p = 없음\np.x\n");
    expectSingleDiagnostic(result, "TC501");
}

// ---- plan Task 12: 종합 보강 ----

TEST(TypeCheckerTest, TC102_ArgTypeMatchOk) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 f(정수 a) -> 정수:\n"
        "    리턴 a\n"
        "정수 x = f(10)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC002_OptionalReassignNullOk) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수? x = 10\nx = 없음\n").diagnostics.empty());
}

TEST(TypeCheckerTest, TC002_NonNullReassignNullRejected) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 x = 10\nx = 없음\n"), "TC002");
}

TEST(TypeCheckerTest, Z2_YieldNoFalsePositive) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 숫자들() -> 정수:\n"
        "    생산 1\n"
        "    생산 2\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC103_ReturnOkSecondCase) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "함수 g(실수 v) -> 실수:\n"
        "    리턴 v\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, ReplAccumulatesGlobalsAcrossChecks) {
    TypeChecker tc;
    // REPL 시나리오: 같은 인스턴스로 두 번 check — 첫 입력의 선언이 둘째에 보임
    EXPECT_TRUE(checkSource(tc, "정수 x = 1\n").diagnostics.empty());
    expectSingleDiagnostic(checkSource(tc, "x = \"a\"\n"), "TC002");
}

// ---- plan B-1 Task 1: AST 줄 번호 (spec D1) ----

TEST(TypeCheckerTest, DiagnosticLineNumberIdentifier) {
    TypeChecker tc;
    auto result = checkSource(tc, "출력(1)\n출력(미선언변수)\n");
    ASSERT_EQ(result.diagnostics.size(), 1u);
    EXPECT_EQ(result.diagnostics[0].code, "TC006");
    EXPECT_EQ(result.diagnostics[0].line, 2);
}

TEST(TypeCheckerTest, DiagnosticLineNumberAssignment) {
    TypeChecker tc;
    auto result = checkSource(tc, "정수 x = 1\n출력(x)\nx = \"a\"\n");
    ASSERT_EQ(result.diagnostics.size(), 1u);
    EXPECT_EQ(result.diagnostics[0].code, "TC002");
    EXPECT_EQ(result.diagnostics[0].line, 3);
}

// ---- plan B-1 Task 2: 이항 연산자 결과 추론 (spec 부록 A.2) ----

TEST(TypeCheckerTest, BinaryResultIntInt) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수 x = 1 + 2\n").diagnostics.empty());
}

TEST(TypeCheckerTest, BinaryResultIntIntRejectedAsString) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "문자 s = 1 + 2\n"), "TC001");  // 결과 정수
}

TEST(TypeCheckerTest, BinaryResultMixedNumericIsFloat) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 x = 1 + 1.5\n"), "TC001");  // 결과 실수
}

TEST(TypeCheckerTest, BinaryResultFloatOk) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "실수 x = 1 + 1.5\n").diagnostics.empty());
}

TEST(TypeCheckerTest, BinaryResultStringConcat) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "문자 s = \"a\" + \"b\"\n").diagnostics.empty());
}

TEST(TypeCheckerTest, BinaryResultComparisonIsBool) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "논리 b = 1 < 2\n").diagnostics.empty());
}

TEST(TypeCheckerTest, BinaryResultLogicalAndIsBool) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "논리 b = true && false\n").diagnostics.empty());
}

// ---- plan B-1 Task 3: TC601 (spec 부록 A.1) ----

TEST(TypeCheckerTest, TC601_IntPlusString) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "1 + \"a\"\n"), "TC601");
}

TEST(TypeCheckerTest, TC601_StringMinusString) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "\"a\" - \"b\"\n"), "TC601");
}

TEST(TypeCheckerTest, TC601_EqualityIntString) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "출력(1 == \"a\")\n"), "TC601");
}

TEST(TypeCheckerTest, TC601_EqualityNullAlwaysOk) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "출력([1] == 없음)\n").diagnostics.empty());
}

TEST(TypeCheckerTest, TC601_LogicalLeftNonBool) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "출력(1 && true)\n"), "TC601");
}

TEST(TypeCheckerTest, TC601_LogicalRightNowChecked) {
    TypeChecker tc;
    // 런타임 통일(D4)로 평가되는 우항도 논리 강제 — 면제 해제 (런타임 일관성 D7)
    expectSingleDiagnostic(checkSource(tc, "출력(true && 1)\n"), "TC601");
}

TEST(TypeCheckerTest, StringComparisonAllowedAndBool) {
    TypeChecker tc;
    // 문자쌍 비교는 정식 허용 (양 런타임 지원) — 결과는 논리로 정밀 추론
    EXPECT_TRUE(checkSource(tc, "논리 b = \"a\" < \"b\"\n").diagnostics.empty());
    TypeChecker tc2;
    expectSingleDiagnostic(checkSource(tc2, "정수 n = \"a\" < \"b\"\n"), "TC001");
}

TEST(TypeCheckerTest, TC302_NonIterableForeach) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "각각 정수 n 5 에서:\n"
        "    출력(n)\n");
    expectSingleDiagnostic(result, "TC302");
}

TEST(TypeCheckerTest, HashMapForeachWalksKeys) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "사전 d = {\"k\": 1}\n"
        "각각 문자 k d 에서:\n"
        "    출력(k)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TC601_BoolComparisonRejected) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "출력(true < false)\n"), "TC601");
}

// ---- plan B-1 Task 4: TC301 (spec D4) ----

TEST(TypeCheckerTest, TC301_StringBound) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "반복 정수 i = \"a\" 부터 3 전까지:\n"
        "    출력(i)\n");
    expectSingleDiagnostic(result, "TC301");
}

TEST(TypeCheckerTest, TC006_IfBlockScopedDeclaration) {
    TypeChecker tc;
    // 런타임 블록 스코프 통일(D2)로 체커도 블록 스코프 모델 — 블록 밖 사용은 TC006
    auto result = checkSource(tc,
        "만약 true 라면:\n"
        "    정수 안쪽 = 1\n"
        "출력(안쪽)\n");
    expectSingleDiagnostic(result, "TC006");
}

TEST(TypeCheckerTest, TC006_TryBlockScopedDeclaration) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "시도:\n"
        "    정수 티 = 1\n"
        "실패 오류:\n"
        "    출력(오류)\n"
        "출력(티)\n");
    expectSingleDiagnostic(result, "TC006");
}

TEST(TypeCheckerTest, TC301_FloatBoundNowChecked) {
    TypeChecker tc;
    // 런타임 통일(2026-06-12, range_strict 골든)로 실수 경계도 양 백엔드 거부 — 면제 해제
    auto result = checkSource(tc,
        "반복 정수 i = 0.5 부터 3 전까지:\n"
        "    출력(i)\n");
    expectSingleDiagnostic(result, "TC301");
}

TEST(TypeCheckerTest, TC301_IntBoundsOk) {
    TypeChecker tc;
    auto result = checkSource(tc,
        "반복 정수 i = 0 부터 10 전까지:\n"
        "    출력(i)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, ScopePopAfterForEach) {
    TypeChecker tc;
    // 루프 변수는 루프 스코프에만 존재 — 바깥 재선언과 충돌하지 않아야 함
    auto result = checkSource(tc,
        "각각 정수 원소 [1, 2, 3] 에서:\n"
        "    출력(원소)\n"
        "문자 원소 = \"바깥\"\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, NamesThatMayComeFromAnImportAreNotReported) {
    TypeChecker tc;
    auto result = checkSource(tc, "가져오기 \"수학.hik\"\n"
                                  "정수 x = 제곱(5)\n"
                                  "클래스 개 < 동물:\n"
                                  "    정수 나이\n"
                                  "출력(개().이름)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, UnpackedValuesKeepTheirTypes) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수 a, 문자 b = 1, 2\n"), "TC001");
    expectSingleDiagnostic(checkSource(tc, "a, b = \"가\", \"나\"\n"), "TC002");
    expectSingleDiagnostic(checkSource(tc, "정수 c, 정수 d = 없는이름, 1\n"), "TC006");
    EXPECT_TRUE(checkSource(tc, "정수 e, 문자 f = [1, \"가\"]\n출력(e, f)\n").diagnostics.empty());
}

TEST(TypeCheckerTest, RaisingGivesNoValueToCheck) {
    TypeChecker tc;
    auto result = checkSource(tc, "함수 f() -> 정수:\n    리턴 오류내기(\"가\")\n정수 x = 오류내기(\"나\")\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

// 거짓 경고를 막는 좁히기: 여기까지 왔다면 '없음'이 아닌 자리에서는 경고하지 않는다.
TEST(TypeCheckerTest, NarrowingLastsAfterABranchThatLeaves) {
    const std::string leavers[] = {
        "        리턴 0\n",
        "        오류내기(\"없다\")\n",
        "        출력(\"없다\")\n        \"없다\"를 오류내기\n",
        "        만약 참 라면:\n            리턴 0\n        아니면:\n            리턴 1\n",
        "        비교 1:\n            경우 1:\n                리턴 0\n            기본:\n                리턴 1\n",
        "        시도:\n            리턴 0\n        실패 오류:\n            리턴 1\n",
    };
    for (const auto& leaver : leavers) {
        TypeChecker tc;
        auto result = checkSource(tc, "함수 f(정수? x) -> 정수:\n"
                                      "    만약 x == 없음 라면:\n"
                + leaver + "    정수 y = x + 1\n    리턴 x\n");
        EXPECT_TRUE(result.diagnostics.empty()) << leaver;
    }
}

TEST(TypeCheckerTest, NarrowingLastsAfterContinueAndBreak) {
    for (const std::string leaver : {"계속", "중단"}) {
        TypeChecker tc;
        auto result = checkSource(tc, "각각 정수? 점수 [90, 없음] 에서:\n"
                                      "    만약 점수 == 없음 라면:\n"
                                      "        " + leaver + "\n"
                                      "    출력(점수 + 1)\n");
        EXPECT_TRUE(result.diagnostics.empty()) << leaver;
    }
}

TEST(TypeCheckerTest, NarrowingLastsWhenOnlyTheOtherBranchFallsThrough) {
    TypeChecker tc;
    auto result = checkSource(tc, "함수 f(정수? a, 정수? b) -> 정수:\n"
                                  "    만약 a != 없음 라면:\n"
                                  "        출력(a)\n"
                                  "    아니면:\n"
                                  "        리턴 0\n"
                                  "    만약 a > 100 라면:\n"
                                  "        리턴 1\n"
                                  "    아니면 만약 b == 없음 라면:\n"
                                  "        리턴 2\n"
                                  "    리턴 a + b\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, NarrowingAppliesToTheRightOfAndAndOr) {
    TypeChecker tc;
    auto result = checkSource(tc, "함수 f(정수? a, 정수? b) -> 정수:\n"
                                  "    만약 a != 없음 && a > 3 라면:\n"
                                  "        출력(a + 1)\n"
                                  "    만약 a == 없음 || a > 3 || b == 없음 라면:\n"
                                  "        리턴 0\n"
                                  "    만약 !(b == 없음) && b > 3 라면:\n"
                                  "        리턴 1\n"
                                  "    리턴 a + b\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, NarrowingOnTheRightUsesTheMatchingSide) {
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, "정수? a = 없음\n출력(a == 없음 && a > 3)\n"), "TC501");
    TypeChecker tc2;
    expectSingleDiagnostic(checkSource(tc2, "정수? a = 없음\n출력(a != 없음 || a > 3)\n"), "TC501");
    TypeChecker tc3;
    expectSingleDiagnostic(checkSource(tc3, "정수? a = 없음\n출력(a != 없음 && a > 3)\n출력(a + 1)\n"), "TC501");
}

TEST(TypeCheckerTest, NarrowingAfterABranchIsCanceledByReassign) {
    const std::string changes[] = {
        "    x = 없음\n",
        "    만약 참 라면:\n        x = 없음\n",
        "    정수 y = 0\n    x, y = 없음, 1\n",
    };
    for (const auto& change : changes) {
        TypeChecker tc;
        auto result = checkSource(tc, "함수 f(정수? x) -> 정수:\n"
                                      "    만약 x == 없음 라면:\n"
                                      "        리턴 0\n"
                + change + "    리턴 x\n");
        SCOPED_TRACE(change);
        expectSingleDiagnostic(result, "TC103");
    }
}

TEST(TypeCheckerTest, NarrowingIsNotKeptWhenTheNameChangedInTheBranchThatFallsThrough) {
    TypeChecker tc;
    auto result = checkSource(tc, "함수 f(정수? x) -> 정수:\n"
                                  "    만약 x != 없음 라면:\n"
                                  "        x = 없음\n"
                                  "    아니면:\n"
                                  "        리턴 0\n"
                                  "    리턴 x\n");
    expectSingleDiagnostic(result, "TC103");
}

// 값을 바꾸고 빠져나간 가지는 아래 문장에 닿지 않으므로, 아래의 좁힘은 그대로다.
TEST(TypeCheckerTest, NarrowingSurvivesAReassignInABranchThatLeaves) {
    const std::string sources[] = {
        "함수 f(정수? x, 논리 c) -> 정수:\n"
        "    만약 x == 없음 라면:\n"
        "        리턴 0\n"
        "    만약 c 라면:\n"
        "        x = 없음\n"
        "        리턴 1\n"
        "    비교 1:\n"
        "        경우 1:\n"
        "            x = 없음\n"
        "            리턴 1\n"
        "    리턴 x\n",
        "정수? x = 3\n"
        "반복 x != 없음 동안:\n"
        "    만약 x == 3 라면:\n"
        "        x = 없음\n"
        "        계속\n"
        "    출력(x + 1)\n"
        "    x = 없음\n",
        "정수? x = 3\n"
        "만약 x == 없음 라면:\n"
        "    오류내기(\"없다\")\n"
        "만약 참 라면:\n"
        "    x = 없음\n"
        "    오류내기(\"끝\")\n"
        "출력(x + 1)\n",
    };
    for (const auto& source : sources) {
        TypeChecker tc;
        EXPECT_TRUE(checkSource(tc, source).diagnostics.empty()) << source;
    }
}

// 반복문이나 시도의 가지는 빠져나가도 그 바깥 문장으로 이어진다.
TEST(TypeCheckerTest, NarrowingOutsideALoopOrTryIsCanceledByABranchThatLeavesIt) {
    const std::string blocks[] = {
        "    반복 참 동안:\n        만약 참 라면:\n            x = 없음\n            중단\n",
        "    반복 참 동안:\n        x = 없음\n        중단\n",
        "    각각 정수 i [1] 에서:\n        만약 참 라면:\n            x = 없음\n            중단\n",
        "    반복 정수 i = 0 부터 3 전까지:\n        만약 참 라면:\n            x = 없음\n            중단\n",
        "    시도:\n        만약 참 라면:\n            x = 없음\n            오류내기(\"가\")\n"
        "    실패 오류:\n        출력(오류)\n",
    };
    for (const auto& block : blocks) {
        TypeChecker tc;
        auto result = checkSource(tc, "함수 f(정수? x) -> 정수:\n"
                                      "    만약 x == 없음 라면:\n"
                                      "        리턴 0\n"
                + block + "    리턴 x\n");
        SCOPED_TRACE(block);
        expectSingleDiagnostic(result, "TC103");
    }
    TypeChecker tc;
    auto result = checkSource(tc, "정수? x = 1\n"
                                  "만약 x == 없음 라면:\n"
                                  "    오류내기(\"없다\")\n"
                                  "함수 비우기():\n"
                                  "    만약 참 라면:\n"
                                  "        x = 없음\n"
                                  "        리턴\n"
                                  "비우기()\n"
                                  "출력(x + 1)\n");
    expectSingleDiagnostic(result, "TC501");
}

TEST(TypeCheckerTest, NarrowingIsNotKeptWhenTheBranchMayFallThrough) {
    const std::string bodies[] = {
        "        만약 참 라면:\n            리턴 0\n",
        "        반복 참 동안:\n            중단\n",
        "        시도:\n            리턴 0\n        실패 오류:\n            출력(오류)\n",
        "        비교 1:\n            경우 1:\n                리턴 0\n",
    };
    for (const auto& body : bodies) {
        TypeChecker tc;
        auto result = checkSource(tc, "함수 f(정수? x) -> 정수:\n"
                                      "    만약 x == 없음 라면:\n"
                + body + "    리턴 x\n");
        SCOPED_TRACE(body);
        expectSingleDiagnostic(result, "TC103");
    }
}

TEST(TypeCheckerTest, NarrowingEndsWithTheBlockItWasFoundIn) {
    const std::string blocks[] = {
        "    반복 참 동안:\n        만약 x == 없음 라면:\n            중단\n        출력(x + 1)\n",
        "    비교 1:\n        경우 1:\n            만약 x == 없음 라면:\n                리턴 0\n            출력(x + 1)\n",
        "    시도:\n        만약 x == 없음 라면:\n            오류내기(\"없다\")\n        출력(x + 1)\n"
        "    실패 오류:\n        출력(오류)\n",
    };
    for (const auto& block : blocks) {
        TypeChecker tc;
        auto result = checkSource(tc, "함수 f(정수? x) -> 정수:\n" + block + "    리턴 x\n");
        SCOPED_TRACE(block);
        expectSingleDiagnostic(result, "TC103");
    }
}

TEST(TypeCheckerTest, NarrowingIsNotLostToAnotherVariableOfTheSameName) {
    TypeChecker tc;
    auto result = checkSource(tc, "정수? x = 1\n"
                                  "만약 x == 없음 라면:\n"
                                  "    오류내기(\"없다\")\n"
                                  "함수 f(문자 x) -> 문자:\n"
                                  "    x = \"가\"\n"
                                  "    리턴 x\n"
                                  "출력(x + 1)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

namespace {

    const std::string kPeople = "클래스 사람:\n"
                                "    문자 이름\n"
                                "    사람? 짝\n"
                                "    생성(문자 이름):\n"
                                "        자기.이름 = 이름\n"
                                "    함수 찾은짝() -> 사람?:\n"
                                "        리턴 자기.짝\n";

    void expectPeopleDiagnostics(const std::string& body, const std::vector<std::string>& codes) {
        TypeChecker tc;
        std::vector<std::string> found;
        for (const auto& diagnostic : checkSource(tc, kPeople + body).diagnostics) {
            found.push_back(diagnostic.code);
        }
        EXPECT_EQ(found, codes) << body;
    }

} // namespace

TEST(TypeCheckerTest, EveryPathThatFillsTheVariableEndsTheWarning) {
    const std::string bodies[] = {
        "사람? q = 없음\n만약 q == 없음 라면:\n    q = 사람(\"b\")\n출력(q.이름)\n",
        "사람? q = 없음\nq = 사람(\"b\")\n출력(q.이름)\n",
        "사람? q = 사람(\"b\")\n출력(q.이름)\n",
        "정수? n = -3\n출력(n + 1)\n",
        "실수? n = -1.5\n출력(n + 1)\n",
        "사람? q, 정수 n = 없음, 1\nq, n = 사람(\"b\"), 2\n출력(q.이름)\n",
        "함수 f(사람? q, 정수 n) -> 사람:\n"
        "    만약 n == 1 라면:\n        q = 사람(\"b\")\n"
        "    아니면 만약 n == 2 라면:\n        오류내기(\"둘\")\n"
        "    아니면 만약 q == 없음 라면:\n        q = 사람(\"c\")\n"
        "    리턴 q\n",
        "함수 f(사람? q, 정수 n) -> 사람:\n"
        "    비교 n:\n        경우 1:\n            q = 사람(\"b\")\n        경우 2:\n            리턴 사람(\"c\")\n"
        "        기본:\n            q = 사람(\"d\")\n"
        "    리턴 q\n",
        "함수 f(사람? q) -> 사람:\n"
        "    시도:\n        q = 사람(입력())\n    실패 오류:\n        q = 사람(\"없는 사람\")\n"
        "    리턴 q\n",
        "함수 f(사람? q) -> 사람:\n"
        "    만약 q == 없음 라면:\n        q = 사람(\"b\")\n"
        "    각각 정수 i [1, 2] 에서:\n        출력(q.이름)\n        q = 사람(\"c\")\n"
        "    리턴 q\n",
    };
    for (const auto& body : bodies) {
        expectPeopleDiagnostics(body, {});
    }
}

TEST(TypeCheckerTest, ACheckedVariableStaysCheckedAfterAKnownValue) {
    const std::string checked = "함수 f(사람? q, 논리 c) -> 사람:\n    만약 q == 없음 라면:\n        리턴 사람(\"a\")\n";
    expectPeopleDiagnostics(checked + "    만약 c 라면:\n        q = 사람(\"b\")\n    리턴 q\n", {});
    expectPeopleDiagnostics(
        checked + "    반복 c 동안:\n        q = 사람(\"b\")\n        c = 거짓\n    리턴 q\n", {});
    expectPeopleDiagnostics(checked
                                + "    만약 c 라면:\n        q = 없음\n    아니면:\n        출력(q.이름)\n"
                                  "    리턴 사람(\"b\")\n",
        {});
    expectPeopleDiagnostics("사람? q = 사람(\"a\")\n"
                            "만약 q == 없음 라면:\n    오류내기(\"없다\")\n"
                            "함수 f():\n    출력(q.이름)\n"
                            "f()\n",
        {});
}

TEST(TypeCheckerTest, APathThatMayLeaveNothingKeepsTheWarning) {
    const std::string nothing = "사람 p = 사람(\"a\")\n사람? q = 없음\n";
    for (const std::string value : {"없음", "p.짝", "p의 짝", "p.찾은짝()", "[p, 없음][1]", "q"}) {
        expectPeopleDiagnostics(nothing + "만약 q == 없음 라면:\n    q = " + value + "\n출력(q.이름)\n", {"TC501"});
        expectPeopleDiagnostics(nothing + "정수 n = 0\nq, n = " + value + ", 1\n출력(q.이름)\n", {"TC501"});
    }
    expectPeopleDiagnostics(nothing + "만약 p.이름 == \"a\" 라면:\n    q = p\n출력(q.이름)\n", {"TC501"});
    expectPeopleDiagnostics(nothing + "비교 p.이름:\n    경우 \"a\":\n        q = p\n출력(q.이름)\n", {"TC501"});
    expectPeopleDiagnostics(
        nothing + "시도:\n    q = 사람(입력())\n실패 오류:\n    출력(오류)\n출력(q.이름)\n", {"TC501"});
    expectPeopleDiagnostics(nothing
                                + "q = p\n시도:\n    q = 없음\n    q = 사람(입력())\n실패 오류:\n    출력(q.이름)\n"
                                  "출력(q.이름)\n",
        {"TC501", "TC501"});
    expectPeopleDiagnostics(
        nothing + "각각 정수 i [1] 에서:\n    q = 사람(\"b\")\n출력(q.이름)\n", {"TC501"});
}

TEST(TypeCheckerTest, ALaterRoundOfTheLoopMayStartWithNothing) {
    const std::string filled = "사람? q = 사람(\"a\")\n";
    expectPeopleDiagnostics(filled + "각각 정수 i [1, 2] 에서:\n    출력(q.이름)\n    q = 없음\n", {"TC501"});
    expectPeopleDiagnostics("함수 f(사람? q):\n    만약 q == 없음 라면:\n        리턴\n    q = 사람(\"b\")\n"
                            "    각각 정수 i [1, 2] 에서:\n        출력(q.이름)\n        q = 없음\n",
        {"TC501"});
    expectPeopleDiagnostics(filled + "반복 q.이름 == \"a\" 동안:\n    q = 없음\n", {"TC501"});
    expectPeopleDiagnostics(filled
                                + "반복 정수 i = 0 부터 2 전까지:\n    각각 정수 k [1, 2] 에서:\n        출력(q.이름)\n"
                                  "    만약 i == 0 라면:\n        q = 없음\n",
        {"TC501"});
    expectPeopleDiagnostics(
        filled + "반복 참 동안:\n    만약 참 라면:\n        q = 없음\n        중단\n    출력(1)\n출력(q.이름)\n",
        {"TC501"});
}

TEST(TypeCheckerTest, ACallMayRunAFunctionThatEmptiesTheVariable) {
    const std::string emptied = "사람? q = 없음\n함수 비우기():\n    q = 없음\n";
    expectPeopleDiagnostics("사람? q = 없음\n"
                            "함수 가():\n    q = 사람(\"b\")\n    나()\n    출력(q.이름)\n"
                            "함수 나():\n    q = 없음\n",
        {"TC501"});
    expectPeopleDiagnostics("사람? q = 없음\n"
                            "함수 가(정수 n):\n    q = 사람(\"b\")\n    만약 n > 0 라면:\n        가(n - 1)\n"
                            "    출력(q.이름)\n    q = 없음\n",
        {"TC501"});
    expectPeopleDiagnostics("함수 가():\n    사람? q = 없음\n    함수 나():\n        q = 없음\n"
                            "    q = 사람(\"b\")\n    나()\n    출력(q.이름)\n",
        {"TC501"});
    expectPeopleDiagnostics(emptied
                                + "클래스 통:\n    함수 비우기():\n        q = 없음\n통 t = 통()\n"
                                  "q = 사람(\"b\")\nt.비우기()\n출력(q.이름)\n"
                                  "q = 사람(\"b\")\nt의 비우기\n출력(q.이름)\n",
        {"TC501", "TC501"});
    expectPeopleDiagnostics(
        emptied + "함수 안():\n    비우기()\n안()\nq = 사람(\"b\")\n안()\n출력(q.이름)\n", {"TC501"});
    expectPeopleDiagnostics(emptied
                                + "함수 하나씩(정수 a) -> 정수:\n    q = 없음\n    리턴 a\n"
                                  "q = 사람(\"b\")\n배열 b = 매핑([1], 하나씩)\n출력(q.이름)\n",
        {"TC501"});
    expectPeopleDiagnostics(emptied
                                + "q = 사람(\"b\")\n시도:\n    비우기()\n    q = 사람(\"c\")\n실패 오류:\n"
                                  "    출력(오류)\n출력(q.이름)\n",
        {"TC501"});
    expectPeopleDiagnostics(emptied + "q = 사람(\"b\")\n출력(q.이름)\n비우기()\n", {});
    expectPeopleDiagnostics(emptied + "함수 얻기() -> 사람:\n    q = 사람(\"b\")\n    리턴 q\n", {});
}

TEST(TypeCheckerTest, AFieldThatNobodyFillsMayBeNothing) {
    const auto readsOwner = [](const std::string& cls) {
        return cls + "함수 f(통 t):\n    사람? q = t.주인\n    출력(q.이름)\n    q = t의 주인\n    출력(q.이름)\n";
    };
    const std::vector<std::string> twice = {"TC501", "TC501"};
    const std::string filling            = "    생성(사람 p):\n        자기.주인 = p\n";
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인\n"), twice);
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인\n    생성(사람 p):\n        출력(p.이름)\n"), twice);
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인\n    생성(논리 c):\n        만약 c 라면:\n"
                                       "            리턴\n        자기.주인 = 사람(\"a\")\n"),
        twice);
    expectPeopleDiagnostics(
        readsOwner("클래스 통:\n    사람? 뒤\n    함수 채우기():\n        자기.주인 = 자기.뒤\n"), twice);
    expectPeopleDiagnostics(
        readsOwner("클래스 통:\n    사람 주인\n" + filling + "클래스 새통 < 통:\n    생성():\n        출력(1)\n"),
        twice);

    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인\n" + filling), {});
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인 = 사람(\"a\")\n"), {});
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인 = 사람(\"a\")\n"
                                       "클래스 새통 < 통:\n    생성():\n        출력(1)\n"),
        {});
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인\n    정수 수\n    생성(사람 p):\n"
                                       "        자기.주인, 자기.수 = p, 1\n"),
        {});
    expectPeopleDiagnostics(readsOwner("클래스 통:\n    사람 주인\n" + filling
                                       + "클래스 새통 < 통:\n    생성():\n        부모.생성(사람(\"a\"))\n"
                                         "클래스 헌통 < 통:\n    생성():\n        자기.주인 = 사람(\"a\")\n"),
        {});
}

TEST(TypeCheckerTest, AnOverridingMethodMayReturnNothing) {
    const std::string box = "클래스 통:\n    함수 얻기() -> 사람:\n        리턴 사람(\"a\")\n";
    const std::string use =
        "함수 f(통 t):\n    사람? q = t.얻기()\n    출력(q.이름)\n    q = t의 얻기\n    출력(q.이름)\n";
    const std::string nothing = "클래스 빈통 < 통:\n    함수 얻기() -> 사람?:\n        리턴 없음\n";
    expectPeopleDiagnostics(box + use, {});
    expectPeopleDiagnostics(box + nothing + use, {"TC501", "TC501"});
    expectPeopleDiagnostics(box + use + nothing, {"TC501", "TC501"});
    expectPeopleDiagnostics(
        box + nothing.substr(0, nothing.find(" -> ")) + ":\n        출력(1)\n" + use, {"TC501", "TC501"});
}

TEST(TypeCheckerTest, AFunctionMayRunWhenTheVariableIsEmpty) {
    const std::string filled = "사람? q = 사람(\"a\")\n";
    expectPeopleDiagnostics(filled + "함수 f():\n    출력(q.이름)\nq = 없음\nf()\n", {"TC501"});
    expectPeopleDiagnostics(filled + "함수 비우기():\n    q = 없음\n비우기()\n출력(q.이름)\n", {"TC501"});
    expectPeopleDiagnostics(
        filled + "함수 비우기():\n    q = 없음\nq = 사람(\"b\")\n비우기()\n출력(q.이름)\n", {"TC501"});
    expectPeopleDiagnostics("사람? q = 없음\n"
                            "함수 얻기() -> 사람:\n"
                            "    만약 q == 없음 라면:\n        q = 사람(\"b\")\n"
                            "    리턴 q\n"
                            "출력(얻기().이름)\n",
        {});
}

TEST(TypeCheckerTest, NarrowingDoesNotLastIntoTheNextReplInput) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "정수? x = 1\n만약 x == 없음 라면:\n    리턴\n").diagnostics.empty());
    expectSingleDiagnostic(checkSource(tc, "x + 1\n"), "TC501");
}

TEST(TypeCheckerTest, CaseBodiesHaveTheirOwnScope) {
    TypeChecker tc;
    auto result = checkSource(tc, "비교 1:\n"
                                  "    경우 1:\n"
                                  "        정수 안쪽 = 1\n"
                                  "출력(안쪽)\n");
    expectSingleDiagnostic(result, "TC006");
}

TEST(TypeCheckerTest, NarrowingFromACaseGuardAppliesToItsBody) {
    TypeChecker tc;
    auto result = checkSource(tc, "정수? x = 없음\n"
                                  "비교 1:\n"
                                  "    경우 1 만약 x != 없음:\n"
                                  "        출력(x + 1)\n"
                                  "    경우 2:\n"
                                  "        출력(x + 2)\n");
    expectSingleDiagnostic(result, "TC501");
}

namespace {

    const std::string kAnimals = "클래스 동물:\n"
                                 "    정수 다리 = 4\n"
                                 "클래스 고양이 < 동물:\n"
                                 "    문자 털 = \"검정\"\n";
}

TEST(TypeCheckerTest, ClassCaseNarrowsTheSubject) {
    TypeChecker tc;
    auto result = checkSource(tc, kAnimals + "함수 보기(동물? 대상):\n"
                                             "    비교 대상:\n"
                                             "        경우 고양이 만약 대상.털 == \"검정\":\n"
                                             "            출력(대상.털)\n"
                                             "        경우 동물:\n"
                                             "            출력(대상.다리)\n"
                                             "        기본:\n"
                                             "            출력(대상.다리)\n");
    expectSingleDiagnostic(result, "TC501");
    EXPECT_EQ(result.diagnostics.at(0).line, 12);
}

TEST(TypeCheckerTest, ClassCaseKeepsAMoreExactType) {
    TypeChecker tc;
    auto result = checkSource(tc, kAnimals + "고양이 나비 = 고양이()\n"
                                             "비교 나비:\n"
                                             "    경우 동물:\n"
                                             "        출력(나비.털)\n"
                                             "        출력(나비.꼬리)\n");
    expectSingleDiagnostic(result, "TC201");
}

TEST(TypeCheckerTest, ClassCaseNarrowingEndsWithReassignmentAndBody) {
    TypeChecker tc;
    auto result = checkSource(tc, kAnimals + "동물 대상 = 고양이()\n"
                                             "비교 대상:\n"
                                             "    경우 고양이:\n"
                                             "        대상 = 동물()\n"
                                             "        출력(대상.털)\n");
    expectSingleDiagnostic(result, "TC201");
    TypeChecker after;
    result = checkSource(after, kAnimals + "동물 대상 = 고양이()\n"
                                           "비교 대상:\n"
                                           "    경우 고양이:\n"
                                           "        출력(대상.털)\n"
                                           "출력(대상.털)\n");
    expectSingleDiagnostic(result, "TC201");
}

TEST(TypeCheckerTest, CaseOfAnImportedClassAcceptsItsMembers) {
    TypeChecker tc;
    auto result = checkSource(tc, "가져오기 \"개.hik\"\n" + kAnimals + "동물 대상 = 고양이()\n"
                                                                      "비교 대상:\n"
                                                                      "    경우 개:\n"
                                                                      "        출력(대상.꼬리)\n");
    EXPECT_TRUE(result.diagnostics.empty());
}

TEST(TypeCheckerTest, TypeCaseNarrowsAnOptionalSubject) {
    TypeChecker tc;
    auto result = checkSource(tc, "정수? x = 없음\n"
                                  "비교 x:\n"
                                  "    경우 정수:\n"
                                  "        출력(x + 1)\n"
                                  "    기본:\n"
                                  "        출력(x + 2)\n");
    expectSingleDiagnostic(result, "TC501");
}

// 아무 일도 하지 않는 문장. 아래 소스는 모두 `출력(0)`으로 끝나 마지막 식의 예외에 걸리지 않는다.
namespace {

    void expectMessage(const std::string& source, const std::string& code, const std::string& message) {
        TypeChecker tc;
        auto result = checkSource(tc, source + "출력(0)\n");
        SCOPED_TRACE(source);
        expectSingleDiagnostic(result, code);
        if (!result.diagnostics.empty()) {
            EXPECT_EQ(result.diagnostics[0].message, message);
        }
    }

    void expectNoWarning(const std::string& source) {
        TypeChecker tc;
        auto result = checkSource(tc, source + "출력(0)\n");
        for (const auto& diagnostic : result.diagnostics) {
            ADD_FAILURE() << source << diagnostic.message;
        }
    }

} // namespace

TEST(ParticleMethodCheckTest, UnknownFunctionThatIsAMethodShowsTheCall) {
    const std::string piggyBank = "클래스 통장:\n    정수 잔액 = 7\n    함수 비우기():\n        자기.잔액 = 0\n"
                                  "    함수 입금(정수 금액):\n        자기.잔액 += 금액\n통장 철수 = 통장()\n정수 수 = 3\n";
    expectNoWarning(piggyBank + "철수를 비우기\n");
    expectMessage(piggyBank + "철수를 입금\n", "TC006", "'입금'은 메서드라서 점과 괄호로 부릅니다. (예: 철수.입금(…))");
    expectMessage(piggyBank + "수를 입금\n", "TC006", "'입금'을 찾을 수 없습니다.");
    expectNoWarning(piggyBank + "함수 비우기(통장 것):\n    출력(것.잔액)\n철수를 비우기\n");
}

// 깨지면: 메서드인지 살펴보느라 앞말의 경고가 두 번 나온다.
TEST(ParticleMethodCheckTest, WarningsAboutTheOwnerAppearOnce) {
    TypeChecker tc;
    const auto result = checkSource(tc, "클래스 통장:\n    정수 잔액 = 7\n    함수 입금(정수 금액):\n        자기.잔액 += 금액\n"
                                        "통장 철수 = 통장()\n철수.짝을 입금\n");
    ASSERT_EQ(result.diagnostics.size(), 2u);
    EXPECT_EQ(result.diagnostics[0].code, "TC006");
    EXPECT_EQ(result.diagnostics[1].code, "TC201");
}

TEST(DiscardedResultTest, ShowsHowToKeepTheNewValue) {
    const std::string scores = "배열 점수 = [3, 1, 2]\n";
    expectMessage(scores + "점수를 정렬\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. 점수 = 점수를 정렬 처럼 담으세요.");
    expectMessage(scores + "정렬(점수)\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. 점수 = 정렬(점수) 처럼 담으세요.");
    expectMessage(scores + "점수.정렬()\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. 점수 = 점수.정렬() 처럼 담으세요.");
    expectMessage("배열 arr = [3, 1]\narr을 정렬\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. arr = arr를 정렬 처럼 담으세요.");
    expectMessage(scores + "점수의 뒤집기\n", "TC701",
        "뒤집기는 새 배열을 돌려줍니다. 점수 = 점수의 뒤집기 처럼 담으세요.");
    expectMessage(scores + "점수를 절대값으로 정렬\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. 점수 = 정렬(점수, …) 처럼 담으세요.");
    expectMessage("문자 글 = \"가나\"\n글.치환(\"가\", \"나\")\n", "TC701",
        "치환은 새 문자를 돌려줍니다. 글 = 글.치환(…) 처럼 담으세요.");
    expectMessage("클래스 반:\n"
                  "    배열 점수\n"
                  "    생성():\n"
                  "        자기.점수 = [2, 1]\n"
                  "    함수 정리():\n"
                  "        자기.점수를 정렬\n",
        "TC701", "정렬은 새 배열을 돌려줍니다. 자기.점수 = 자기.점수를 정렬 처럼 담으세요.");
}

TEST(DiscardedResultTest, AsksToKeepOrPrintTheAnswer) {
    expectMessage("정렬([3, 1])\n", "TC701", "정렬은 새 배열을 돌려줍니다. 변수에 담거나 출력하세요.");
    expectMessage("배열 점수 = [3, 1]\n점수의 길이\n", "TC701",
        "길이는 값을 돌려줄 뿐입니다. 변수에 담거나 출력하세요.");
    expectMessage("문자 나이 = \"3\"\n정수변환(나이)\n", "TC701",
        "정수변환은 값을 돌려줄 뿐입니다. 변수에 담거나 출력하세요.");
}

TEST(DiscardedResultTest, IsFoundInsideBlocksAndFunctions) {
    expectMessage("배열 점수 = [3, 1]\n만약 참 라면:\n    점수를 정렬\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. 점수 = 점수를 정렬 처럼 담으세요.");
    expectMessage("함수 f(배열 점수):\n    점수를 정렬\n", "TC701",
        "정렬은 새 배열을 돌려줍니다. 점수 = 점수를 정렬 처럼 담으세요.");
}

TEST(DiscardedResultTest, LeavesCallsThatDoSomethingAlone) {
    expectNoWarning("배열 a = [1, 2]\n"
                    "사전 d = {\"가\": 1}\n"
                    "a에 3을 추가\n"
                    "삭제(a, 0)\n"
                    "d에 \"나\"를 2로 설정\n"
                    "입력(\"엔터를 누르세요\")\n"
                    "난수(1, 6)\n"
                    "매핑(a, 출력)\n"
                    "걸러내기(a, 함수(정수 x) x > 1)\n"
                    "줄이기(a, 함수(정수 x, 정수 y) x + y, 0)\n");
}

TEST(DiscardedResultTest, LeavesRedefinedNamesAlone) {
    expectNoWarning("함수 정렬(배열 a):\n    추가(a, 1)\n배열 b = [1]\nb를 정렬\n정렬(b)\n");
    expectNoWarning("함수 하기(배열 a):\n    a를 정렬\n함수 정렬(배열 a):\n    추가(a, 1)\n하기([1])\n");
    expectNoWarning("가져오기 \"도구.hik\"\n배열 b = [1]\nb를 정렬\n");
    expectNoWarning("클래스 상자:\n"
                    "    함수 정렬():\n"
                    "        출력(1)\n"
                    "상자 b = 상자()\n"
                    "b.정렬()\n"
                    "b의 정렬\n");
}

// 점 호출은 배열, 문자, 사전, 튜플에만 된다. 실행 오류가 바른 호출을 알려 준다.
TEST(DiscardedResultTest, LeavesDotCallsThatDoNotWorkAlone) {
    expectNoWarning("정수 n = -3\nn.절대값()\n");
    expectNoWarning("참.문자변환()\n");
}

TEST(DiscardedResultTest, LeavesAValueCheckedByTryAlone) {
    expectNoWarning("시도:\n    정수변환(\"가\")\n실패 오류:\n    출력(\"숫자를 적으세요\")\n");
}

TEST(DiscardedResultTest, LeavesTheShownLastExpressionAlone) {
    TypeChecker tc;
    EXPECT_TRUE(checkSource(tc, "배열 점수 = [3, 1]\n점수를 정렬\n").diagnostics.empty());
    TypeChecker tc2;
    EXPECT_TRUE(checkSource(tc2, "함수 인사():\n    출력(1)\n인사\n").diagnostics.empty());
}

TEST(DiscardedResultTest, LeavesReplInputAlone) {
    TypeChecker tc(TypeChecker::Input::Repl);
    EXPECT_TRUE(checkSource(tc, "함수 인사():\n    출력(1)\n배열 점수 = [3, 1]\n").diagnostics.empty());
    EXPECT_TRUE(checkSource(tc, "만약 참 라면:\n    점수를 정렬\n    인사\n").diagnostics.empty());
}

TEST(BareFunctionNameTest, ShowsHowToCallIt) {
    expectMessage("함수 인사():\n    출력(1)\n인사\n", "TC702",
        "함수 이름만 적으면 아무 일도 하지 않습니다. 부르려면 '인사()'처럼 적으세요.");
    expectMessage("함수 인사(문자 누구 = \"나\"):\n    출력(누구)\n인사\n", "TC702",
        "함수 이름만 적으면 아무 일도 하지 않습니다. 부르려면 '인사()'처럼 적으세요.");
    expectMessage("함수 인사(문자 누구):\n    출력(누구)\n인사\n", "TC702",
        "함수 이름만 적으면 아무 일도 하지 않습니다. 부르려면 '인사(…)'처럼 적으세요.");
    expectMessage("출력\n", "TC702",
        "함수 이름만 적으면 아무 일도 하지 않습니다. 부르려면 '출력()'처럼 적으세요.");
}

TEST(BareFunctionNameTest, LeavesOtherNamesAlone) {
    expectNoWarning("함수 인사():\n    출력(1)\n배열 a = [인사]\n정수 길이 = 1\n길이\na\n");
    expectNoWarning("함수 하기():\n    정렬\n정수 정렬 = 1\n하기()\n");
}

// 버린 결과를 경고할 내장 함수의 표시가 실제 동작과 맞는지 본다.
TEST(BuiltinSignaturesTest, FunctionsThatChangeThingsAreNotMarkedPure) {
    for (const std::string name :
        {"출력", "입력", "파일읽기", "파일쓰기", "난수", "추가", "설정", "삭제", "현재시각"}) {
        const auto* signature = findBuiltinSignature(name);
        ASSERT_NE(signature, nullptr) << name;
        EXPECT_EQ(signature->use, BuiltinUse::Acts) << name;
    }
    EXPECT_EQ(findBuiltinSignature("없는이름"), nullptr);
}

// 필드에 담으려다 매개변수에 다시 담는 실수
TEST(SelfAssignmentTest, PointsToTheField) {
    const std::string message =
        "'이름 = 이름'은 아무 일도 하지 않습니다. 필드에 담으려면 '자기.이름 = 이름'처럼 적으세요.";
    expectMessage("클래스 사람:\n    문자 이름\n    생성(문자 이름):\n        이름 = 이름\n", "TC703", message);
    expectMessage("클래스 사람:\n    문자 이름\n    함수 바꾸기(문자 이름):\n        이름 = 이름\n", "TC703", message);
    expectMessage("클래스 사람:\n    문자 이름\n    함수 바꾸기():\n        이름 = 이름\n", "TC703", message);
    expectMessage("클래스 사람:\n"
                  "    문자 이름\n"
                  "클래스 학생 < 사람:\n"
                  "    생성(문자 이름):\n"
                  "        이름 = 이름\n",
        "TC703", message);
}

TEST(SelfAssignmentTest, IsFoundInUnpacking) {
    TypeChecker tc;
    auto result = checkSource(tc, "클래스 사람:\n"
                                  "    문자 이름\n"
                                  "    정수 나이\n"
                                  "    생성(문자 이름, 정수 나이):\n"
                                  "        이름, 나이 = 이름, 나이\n");
    ASSERT_EQ(result.diagnostics.size(), 2u);
    EXPECT_EQ(result.diagnostics[0].code, "TC703");
    EXPECT_EQ(result.diagnostics[1].message,
        "'나이 = 나이'는 아무 일도 하지 않습니다. 필드에 담으려면 '자기.나이 = 나이'처럼 적으세요.");
}

TEST(SelfAssignmentTest, IsReportedInTheReplToo) {
    TypeChecker tc(TypeChecker::Input::Repl);
    expectSingleDiagnostic(
        checkSource(tc, "클래스 사람:\n    문자 이름\n    생성(문자 이름):\n        이름 = 이름\n"), "TC703");
}

TEST(SelfAssignmentTest, LeavesOtherAssignmentsAlone) {
    expectNoWarning("정수 x = 1\nx = x\n");
    expectNoWarning("클래스 사람:\n"
                    "    문자 이름\n"
                    "    생성(문자 이름, 문자 별명):\n"
                    "        자기.이름 = 이름\n"
                    "        이름 = 별명\n"
                    "        별명 = 별명\n");
}

// 깨지면: 반복문을 겹칠 때마다 검사 시간이 두 배로 늘어 실행이 시작되지 않는다.
TEST(NarrowingTest, DeeplyNestedLoopsAreCheckedQuickly) {
    constexpr int kDepth = 30;
    std::string source   = "클래스 칸:\n    정수 값 = 1\n";
    std::string emptying;
    std::string indent;
    for (int i = 0; i < kDepth; i++) {
        const auto number = std::to_string(i);
        source += indent + "칸? q" + number + " = 칸()\n";
        source += indent + "반복 정수 i" + number + " = 0 부터 1 전까지:\n";
        indent += "    ";
        emptying.insert(0, indent + "q" + number + " = 없음\n");
    }
    source += indent + "출력(q0.값)\n" + emptying;
    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc, source), "TC501");
}

namespace {

    const std::string kNode = "클래스 노드:\n"
                              "    정수 값\n"
                              "    노드? 다음\n"
                              "    생성(정수 값):\n"
                              "        자기.값 = 값\n";

    const std::string kList = R"(클래스 목록:
    노드? 처음
    정수 수 = 0
    함수 뒤에넣기(정수 값):
        자기.수 += 1
        만약 자기.처음 == 없음 라면:
            자기.처음 = 노드(값)
            리턴
        노드? 지금 = 자기.처음
        반복 지금.다음 != 없음 동안:
            지금 = 지금.다음
        지금.다음 = 노드(값)
    함수 찾기(정수 값) -> 정수:
        노드? 지금 = 자기.처음
        정수 자리 = 0
        반복 지금 != 없음 동안:
            만약 지금.값 == 값 라면:
                리턴 자리
            지금 = 지금.다음
            자리 += 1
        리턴 -1
    함수 지우기(정수 값) -> 논리:
        만약 자기.처음 == 없음 라면:
            리턴 거짓
        노드? 지금 = 자기.처음
        만약 지금.값 == 값 라면:
            자기.처음 = 지금.다음
            리턴 참
        반복 지금.다음 != 없음 동안:
            노드? 뒤 = 지금.다음
            만약 뒤.값 == 값 라면:
                지금.다음 = 뒤.다음
                리턴 참
            지금 = 지금.다음
        리턴 거짓
    함수 뒤집기():
        노드? 이전 = 없음
        노드? 지금 = 자기.처음
        반복 지금 != 없음 동안:
            노드? 뒤 = 지금.다음
            지금.다음 = 이전
            이전 = 지금
            지금 = 뒤
        자기.처음 = 이전
    함수 마지막() -> 정수:
        만약 자기.처음 == 없음 라면:
            리턴 0
        노드? 지금 = 자기.처음
        반복 지금.다음 != 없음 동안:
            지금 = 지금.다음
        리턴 지금.값
)";

    std::vector<std::string> codesOf(const std::string& source) {
        TypeChecker tc;
        std::vector<std::string> codes;
        for (const auto& diagnostic : checkSource(tc, source).diagnostics) {
            codes.push_back(diagnostic.code);
        }
        return codes;
    }

    using Codes = std::vector<std::string>;

} // namespace

TEST(FieldNarrowingTest, LinkedListHasNoWarnings) {
    EXPECT_EQ(codesOf(kNode + kList), Codes{});
    EXPECT_EQ(codesOf(kList + kNode), Codes{});
}

TEST(FieldNarrowingTest, ACheckedFieldFillsAVariable) {
    const std::string bodies[] = {
        "    만약 a.다음 == 없음 라면:\n        리턴\n    노드? q = a.다음\n    출력(q.값)\n",
        "    만약 a.다음 != 없음 라면:\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 a의 다음 != 없음 라면:\n        노드? q = a.다음\n        출력(q.값)\n        q = a의 다음\n"
        "        출력(q.값)\n",
        "    만약 없음 != a.다음 && a.값 > 0 라면:\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 a.다음 == 없음 || a.값 > 0 라면:\n        리턴\n    노드? q, 정수 n = a.다음, 1\n    출력(q.값, n)\n",
        "    만약 a.다음 != 없음 라면:\n        출력(a.다음.값)\n        배열 b = [1]\n        b.추가(2)\n"
        "        a.값 = 3\n        a.값 += 3\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 a.다음 == 없음 라면:\n        리턴\n    만약 a.값 > 3 라면:\n        a.다음 = 없음\n        리턴\n"
        "    노드? q = a.다음\n    출력(q.값)\n",
    };
    for (const auto& body : bodies) {
        EXPECT_EQ(codesOf(kNode + "함수 f(노드 a):\n" + body), Codes{}) << body;
    }
}

TEST(FieldNarrowingTest, AFieldThatMayHaveChangedKeepsTheWarning) {
    const std::string use       = "q = a.다음\n    출력(q.값)\n";
    const std::string changes[] = {
        "a.다음 = 없음",
        "b.다음 = 없음",
        "a = b",
        "a, b = b, a",
        "a.다음, a.값 = 없음, 1",
        "비우기(a)",
        "a.비우기()",
        "a의 비우기",
        "정수 n = 비우기(a)",
        "배열 c = [a].매핑(비우기)",
        "배열 c = 매핑([a], 비우기)",
        "노드 c = 노드(1)",
        "만약 b.값 == 1 라면:\n        a.다음 = 없음",
        "각각 정수 i [1, 2] 에서:\n        a.다음 = 없음",
        "시도:\n        a.다음 = 없음\n    실패 오류:\n        출력(오류)",
    };
    const std::string classes = kNode + "    함수 비우기() -> 정수:\n        자기.다음 = 없음\n        리턴 1\n"
                              + "함수 비우기(노드 a) -> 정수:\n    a.다음 = 없음\n    리턴 1\n";
    const std::string checked =
        "함수 f(노드 a, 노드 b):\n    노드? q = 없음\n    만약 a.다음 == 없음 라면:\n        리턴\n";
    EXPECT_EQ(codesOf(classes + checked + "    " + use), Codes{});
    for (const auto& change : changes) {
        EXPECT_EQ(codesOf(classes + checked + "    " + change + "\n    " + use), Codes{"TC501"}) << change;
    }
}

TEST(FieldNarrowingTest, OnlyTheCheckedPathIsNarrowed) {
    const std::string bodies[] = {
        "    만약 a.다음 != 없음 라면:\n        출력(1)\n    노드? q = a.다음\n    출력(q.값)\n",
        "    만약 a.다음 == 없음 라면:\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 b.다음 != 없음 라면:\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 a.다음.다음 != 없음 라면:\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 a.다음 != 없음 && 비우기(a) == 1 라면:\n        노드? q = a.다음\n        출력(q.값)\n",
        "    만약 a.다음 == 없음 라면:\n        리턴\n    각각 정수 i [1, 2] 에서:\n        노드? q = a.다음\n"
        "        출력(q.값)\n        a.다음 = 없음\n",
        "    만약 a.다음 == 없음 라면:\n        리턴\n    함수 나중():\n        노드? q = a.다음\n        출력(q.값)\n"
        "    나중()\n",
    };
    const std::string emptying = "함수 비우기(노드 a) -> 정수:\n    a.다음 = 없음\n    리턴 1\n";
    for (const auto& body : bodies) {
        EXPECT_EQ(codesOf(kNode + emptying + "함수 f(노드 a, 노드 b):\n" + body), Codes{"TC501"}) << body;
    }
}

TEST(FieldNarrowingTest, HiddenCallsCancelTheCheck) {
    const std::string node    = kNode + "    함수 비우기() -> 정수:\n        자기.다음 = 없음\n        리턴 1\n";
    const std::string larger  = "클래스 큰노드 < 노드:\n    함수 길이() -> 정수:\n        자기.다음 = 없음\n        리턴 1\n";
    const std::string remove  = "함수 반올림(노드 a) -> 정수:\n    a.다음 = 없음\n    리턴 1\n";
    const std::string checked = "함수 f(노드 a):\n    만약 a.다음 == 없음 라면:\n        리턴\n";
    const std::string use     = "    노드? q = a.다음\n    출력(q.값)\n";
    const std::string sources[] = {
        checked + "    a의 비우기\n" + use + node,
        "함수 f(노드 a):\n    만약 a.다음 == 없음 || a의 비우기 == 2 라면:\n        리턴\n" + use + node,
        node + checked + "    배열 b = [a]\n    b[0]의 비우기\n" + use,
        node + remove + checked + "    배열 b = [a]\n    b[0]의 반올림\n" + use,
        node + checked + "    배열 b = [a]\n    b[0]의 반올림\n" + use + remove,
        node + larger + checked + "    출력(a의 길이)\n" + use,
        node + checked + "    출력(a의 길이)\n" + use + larger,
        node + checked + "    출력(반올림(a))\n" + use + remove,
    };
    for (const auto& source : sources) {
        EXPECT_EQ(codesOf(source), Codes{"TC501"}) << source;
    }
    EXPECT_EQ(codesOf(node + checked + "    배열 b = [a]\n    출력(b[0]의 값, b의 길이)\n" + use), Codes{});
}

TEST(TypeCheckerCallTest, AFunctionBelowReplacesTheBuiltinOfTheSameName) {
    const std::string find = "함수 찾기(정수 값) -> 문자?:\n    만약 값 == 1 라면:\n        리턴 \"하나\"\n    리턴 없음\n";
    EXPECT_EQ(codesOf("함수 f():\n    문자? 답 = 찾기(1)\n    만약 답 != 없음 라면:\n        출력(답 + \"!\")\n" + find),
        Codes{});
    EXPECT_EQ(codesOf("함수 f():\n    문자? 답 = 찾기(1)\n    출력(답 + \"!\")\n" + find), Codes{"TC501"});
    EXPECT_EQ(codesOf("함수 f(배열 칸):\n    정수 길이 = 길이(칸, 1)\n    출력(길이)\n"), Codes{"TC101"});
}

TEST(NarrowingTest, ACaseGuardMayChangeTheNextCases) {
    const std::string classes = kNode + "함수 비우기(노드 a) -> 정수:\n    a.다음 = 없음\n    리턴 1\n";
    const std::string checked = "함수 f(노드 a):\n    만약 a.다음 == 없음 라면:\n        리턴\n"
                                "    비교 a.값:\n        경우 1 만약 비우기(a) == 2:\n            출력(1)\n";
    const std::string use = "            노드? q = a.다음\n            출력(q.값)\n";
    EXPECT_EQ(codesOf(classes + checked + "        경우 1:\n" + use), Codes{"TC501"});
    EXPECT_EQ(codesOf(classes + checked + "        기본:\n" + use), Codes{"TC501"});

    TypeChecker tc;
    expectSingleDiagnostic(checkSource(tc,
                               "정수? 값 = 1\n함수 비우기() -> 정수:\n    값 = 없음\n    리턴 1\n값 = 2\n"
                               "비교 1:\n    경우 1 만약 비우기() == 2:\n        출력(1)\n    기본:\n        출력(값 + 1)\n"),
        "TC501");
}

// 깨지면: 필드를 확인하는 반복문을 겹칠 때마다 검사 시간이 몇 배로 늘어 실행이 시작되지 않는다.
TEST(FieldNarrowingTest, DeeplyNestedChecksAreFast) {
    constexpr int kDepth = 30;
    std::string source   = kNode + "함수 f(노드 a):\n";
    std::string emptying;
    std::string indent = "    ";
    for (int i = 0; i < kDepth; i++) {
        const auto name = "q" + std::to_string(i);
        source += indent + "만약 a.다음 == 없음 라면:\n" + indent + "    리턴\n";
        source += indent + "노드? " + name + " = a.다음\n";
        source += indent + "출력(" + name + ".값)\n";
        source += indent + "반복 a.값 > " + std::to_string(i) + " 동안:\n";
        indent += "    ";
        emptying.insert(0, indent + name + ".다음 = 없음\n");
    }
    EXPECT_EQ(codesOf(source + indent + "출력(a.값)\n" + emptying), Codes{});
}

TEST(RepeatedNameTest, PointsToTheEarlierDeclaration) {
    const auto expectRepeated = [](const std::string& source, long long line, const std::string& message) {
        TypeChecker tc;
        const auto result = checkSource(tc, source);
        ASSERT_EQ(result.diagnostics.size(), 1u) << source;
        EXPECT_EQ(result.diagnostics[0].code, "TC705");
        EXPECT_EQ(result.diagnostics[0].line, line) << source;
        EXPECT_EQ(result.diagnostics[0].message, message);
    };
    expectRepeated("함수 인사():\n    출력(1)\n함수 인사(정수 번):\n    출력(번)\n", 3,
        "1행에 이미 '인사' 선언이 있습니다. 이 선언이 앞의 것을 대신합니다.");
    expectRepeated("클래스 책:\n    정수 값\n클래스 책:\n    정수 값\n", 3,
        "1행에 이미 '책' 선언이 있습니다. 이 선언이 앞의 것을 대신합니다.");
    expectRepeated("클래스 책:\n    정수 값\n    문자 이름\n    정수 값\n", 4,
        "2행에 이미 '값' 선언이 있습니다. 이 선언이 앞의 것을 대신합니다.");
    expectRepeated("클래스 책:\n    함수 f():\n        출력(1)\n    함수 f():\n        출력(2)\n", 4,
        "2행에 이미 'f' 선언이 있습니다. 이 선언이 앞의 것을 대신합니다.");
    for (const std::string source : {"함수 f(정수 a, 정수 b, 정수 a):\n    출력(a, b)\n",
             "함수 f = 함수(정수 a, 정수 a) a + 1\n",
             "클래스 책:\n    생성(정수 a, 정수 a):\n        출력(a)\n",
             "클래스 책:\n    함수 f(정수 a, 정수 a):\n        출력(a)\n"}) {
        const long long line = source.starts_with("클래스") ? 2 : 1;
        expectRepeated(source, line, std::to_string(line) + "행에 이미 'a' 선언이 있습니다. 이 선언이 앞의 것을 대신합니다.");
    }
}

TEST(RepeatedNameTest, LeavesNamesInDifferentPlacesAlone) {
    EXPECT_EQ(codesOf("클래스 가:\n    정수 값 = 1\n    함수 f(정수 a):\n        출력(a)\n"
                      "클래스 나 < 가:\n    정수 값 = 2\n    함수 f(정수 a):\n        출력(a)\n"
                      "함수 f(정수 a):\n    출력(a)\n"),
        Codes{});
    EXPECT_EQ(codesOf("만약 참 라면:\n    함수 f():\n        출력(1)\n아니면:\n    함수 f():\n        출력(2)\n"),
        Codes{});
    TypeChecker repl(TypeChecker::Input::Repl);
    EXPECT_TRUE(checkSource(repl, "함수 f():\n    출력(1)\n함수 f():\n    출력(2)\n").diagnostics.empty());
}
