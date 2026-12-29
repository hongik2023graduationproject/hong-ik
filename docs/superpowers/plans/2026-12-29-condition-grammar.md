# 조건문 문법 정리 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 한국어 조건 문장을 규칙 하나로 읽어, 비슷한 문장이 하나는 되고 하나는 안 되는 일을 없앤다.

**Architecture:** 토큰 단계(`ClauseReader`)는 조건 줄에서 `만약`·`반복`을 채우고 낱말을 떼기만 한다(`힘보다 크고` → `힘` `보다` `크다` `이고`). 파서는 조건 안에서 `이/가` 뒤의 값을 읽고, 이어지는 비교 낱말로 기존 `InfixExpression`·`PrefixExpression`·`CallExpression`을 만든다. 새 AST 노드와 새 `TokenType`은 없다.

**Tech Stack:** C++26, CMake, Google Test

**Spec:** `docs/superpowers/specs/2026-12-29-condition-grammar-design.md`

## Global Constraints

- 지금 실행되는 코드의 뜻을 바꾸지 않는다. 기존 테스트는 고치지 않는다. 오류를 기대하던 문장이 새로 받는 문장이 됐을 때만 고치고, 그 목록을 PR에 적는다.
- 선언한 이름과 함수 이름은 통째로 읽는다.
- VM, 컴파일러, 평가기, 타입 검사기, AST는 고치지 않는다.
- 새 문장은 모두 `expectSameOutputOnBoth`로 두 실행기를 함께 본다.
- 빌드·테스트: `cmake --build build -j8 && ctest --test-dir build --output-on-failure --timeout 120 -j8`
- 커밋 제목은 `feat:`·`fix:`·`docs:` + 한국어, 50자 이내. 파일 경로를 하나씩 적어 커밋한다.

## Review Focus

1. `만약 켜짐 그리고 밝음이 목록에 포함 라면`: 지금처럼 `(켜짐 그리고 밝음)`을 넘긴다. 새 비교로 갈라 읽지 않는다. (Task 2)
2. 변수 `이상`이 있을 때: `체력 >= 이상이라면`은 변수, `체력이 9 이상이라면`은 비교다. (Task 1)
3. `체력이 10 그리고 회원 라면`: `체력 == (10 그리고 회원)`으로 조용히 읽지 않고, `이고`로 이으라는 오류를 낸다. (Task 2)
4. 문자열 속 문장 `이름 == "체력이 5 이상이라면:"`은 그대로다. (Task 1)
5. `이`로 끝나는 이름끼리의 비교 `높이가 깊이보다 크고 높이가 10이라면`: 이름을 자르지 않는다. (Task 2)

## 파일

| 파일 | 하는 일 |
|---|---|
| `src/syntax/particles.cpp` | `ClauseReader`가 조건 줄의 낱말을 뗀다. `readBound`, `QuantityReader::predicate`, `rewrite`의 `동안` 갈래를 지운다 |
| `src/syntax/condition_words.h` (새) | 비교 낱말 표. 토큰 단계와 파서가 함께 본다 |
| `src/syntax/parser_condition.cpp` (새) | `Parser`의 비교 문장 읽기와 안내 오류 |
| `src/syntax/parser_expr.cpp`, `parser.h` | `parseSentence`와 논리 연산자 뒤에서 위 함수를 부른다 |
| `tests/language/condition_test.cpp` (새) | 이 계획의 테스트. `CMakeLists.txt`의 테스트 목록에 더한다 |

---

### Task 1: 비교 낱말 하나로 끝나는 조건

잇는 말 없이 비교 하나인 조건을 파서가 읽게 옮긴다. 이 작업 동안 `이고`·`이거나`는 `readBound`가 계속 맡는다. 한 줄에 `이고`·`이거나`가 없을 때만 새 길로 간다.

**Files:** Create `src/syntax/condition_words.h`, `src/syntax/parser_condition.cpp`, `tests/language/condition_test.cpp`; Modify `src/syntax/particles.cpp`, `src/syntax/parser.h`, `src/syntax/parser_expr.cpp`, `CMakeLists.txt`

**Interfaces:**
- Produces, `condition_words.h`:
  - `namespace condition { struct Comparison { TokenType op; const char* symbol; }; }`
  - `std::optional<Comparison> condition::bound(const std::string& word)`: `이상` `>=`, `이하` `<=`, `초과` `>`, `미만` `<`
  - `std::optional<Comparison> condition::size(const std::string& word)`: `크다` `>`, `작다` `<`
- Produces, `Parser`:
  - `std::shared_ptr<Expression> parseComparison(const std::vector<ParticleArgument>& arguments)`: 조건 안이고 마지막 조사가 `이/가`일 때 부른다. 비교 문장이면 식을, 아니면 `nullptr`을 돌려주고 읽던 위치를 되돌린다.
  - `bool isCallable(const std::string& name) const`: `comparesInWords`의 `isFunction` 판정을 옮긴 것

**토큰 단계가 만드는 꼴** (모두 선언한 이름·함수가 아닐 때만):

| 쓴 글 | 토큰 |
|---|---|
| `힘보다 크다면:` | `힘` `보다` `크다` `라면` `:` |
| `크지 않다면:` | `크다` `않다` `라면` `:` |
| `이상이라면:`, `초과라면:` | `이상` `라면` `:` |
| `이상인 동안:`, `큰 동안:` | `이상` `동안` `:`, `크다` `동안` `:` |
| `있다면:` / `없다면:` | `있다` `라면` / `없다` `라면` |
| `존재한다면:` / `존재하지 않는다면:` | `존재한다` `라면` / `존재한다` `않다` `라면` |
| `아니라면:` | `아니다` `라면` |
| `회원인 동안:` | `회원` `동안` (`회원`이 선언됐을 때) |

`크다`·`작다`는 바로 앞이 `보다`일 때만 뗀다. 낱말은 모두 `IDENTIFIER`이고 원래 줄·열을 지킨다. 줄 첫 낱말이 값의 시작이고 줄이 `라면 :`으로 끝나면 `만약`을, `동안 :`으로 끝나면 `반복`을 채운다. `아니면` 뒤에서도 같다.

**파서 규칙:** `이/가` 뒤 피연산자는 `parseSentenceValue()`로 읽는다. 값 두 개가 나란히 오는 식은 없으므로, 피연산자 바로 뒤 낱말이 표에 있으면 비교다.

| `이/가` 뒤 | 만드는 식 |
|---|---|
| 값 `이상` | `주어 >= 값` |
| 값 `보다` `크다` [`않다`] | `주어 > 값`, 부정이면 `!(주어 > 값)` |
| 값 | `주어 == 값`. 값이 `isCallable`인 이름이면 `nullptr` |
| 값 `이/가` `아니다` | `주어 != 값` |
| `아니다` | `!주어` |
| `있다`/`없다` (앞 조사 `에`) | `포함(명단, 값)` / `!포함(명단, 값)` |
| `존재한다` [`않다`] | `파일존재(주어)`와 부정 |

- [ ] **Step 1: 실패하는 테스트를 쓴다**

```cpp
const std::string kHead = "정수 체력 = 10\n정수 힘 = 2\n논리 회원 = 참\n배열 명단 = [\"영희\"]\n문자 이름 = \"영희\"\n";

void expectConditions(const std::vector<std::pair<std::string, bool>>& cases) {
    for (const auto& [condition, holds] : cases) {
        expectSameOutputOnBoth(kHead + condition + ":\n    출력(\"예\")\n아니면:\n    출력(\"아니오\")\n",
            holds ? "예\n" : "아니오\n");
    }
}

TEST(ConditionTest, SingleComparisons) {
    expectConditions({{"체력이 10 이상이라면", true}, {"체력이 10 초과라면", false}, {"체력이 힘 * 5 이하라면", true},
        {"명단의 길이가 1 이상이라면", true}, {"체력이 힘 * 2보다 크다면", true}, {"체력이 10보다 작지 않다면", true},
        {"체력이 -5보다 작다면", false}, {"체력이 10이라면", true}, {"체력이 10이 아니라면", false},
        {"이름이 \"영희\"라면", true}, {"회원이라면", true}, {"회원이 아니라면", false}, {"명단에 이름이 있다면", true},
        {"명단에 \"철수\"가 없다면", true}, {"체력 > 5 라면", true}, {"만약 체력이 10이라면", true}});
}

TEST(ConditionTest, LoopsReadTheSameWords) {
    expectSameOutputOnBoth(kHead + "체력이 9 이상인 동안:\n    체력 -= 1\n출력(체력)\n"
                                   "체력이 5보다 큰 동안:\n    체력 -= 1\n출력(체력)\n"
                                   "회원인 동안:\n    회원 = 거짓\n출력(회원)\n", "8\n5\n거짓\n");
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
    expectSameOutputOnBoth(kHead + "체력이 5라면:\n    출력(1)\n아니면 회원이 아니라면:\n    출력(2)\n"
                                   "아니면 체력이 10이라면:\n    출력(3)\n", "3\n");
}
```

- [ ] **Step 2: 실패를 확인한다.** `build/HongIkTests --gtest_filter='ConditionTest.*'`. 네 테스트가 `[6행] 에러` 등으로 실패한다.
- [ ] **Step 3: 구현한다.** 위 두 표대로 `ClauseReader`와 `parseComparison`을 만들고 `parseSentence`의 `이/가` 갈래에서 부른다. `QuantityReader::predicate`와 `rewrite`의 `동안` 갈래를 지운다.
- [ ] **Step 4: 전체 테스트를 돌린다.** `ParticleConditionTest.ComparingInWordsShowsTheOperators`의 `나이가 17이`, `나이가 기준이`, `참 그리고 나이가 17이` 가운데 새로 받는 문장이 된 것만 오류 목록에서 빼 `SingleComparisons`로 옮긴다. 나머지는 고치지 않고 통과해야 한다.
- [ ] **Step 5: 커밋한다.** `feat: 비교 문장 하나를 파서가 읽는다`

---

### Task 2: 이고·이거나로 잇기

**Files:** Modify `src/syntax/particles.cpp`, `src/syntax/parser_condition.cpp`, `src/syntax/parser_expr.cpp`, `src/syntax/parser.h`, `tests/language/condition_test.cpp`

**Interfaces:**
- Consumes: Task 1의 낱말 꼴과 `parseComparison`, `isCallable`
- Produces: 잇는 말 토큰은 `LOGICAL_AND`/`LOGICAL_OR` 타입에 `text`가 `이고`/`이거나`다. `크고` → `크다` `이고`, `있거나` → `있다` `이거나`, `아니고` → `아니다` `이고`, `10이고` → `10` `이고`, `회원이고` → `회원` `이고`(`회원`이 선언됐을 때). `parseInfixExpression`은 식에 담는 토큰의 `text`를 `그리고`/`또는`으로 바꿔 오류 문장을 전과 같게 한다.

**규칙:**
1. 비교의 피연산자를 읽는 동안(`readsOperand_`) `parseFollowingOperators`는 `text`가 `이고`/`이거나`인 토큰에서 멈춘다. 기호 `그리고`/`또는`에서는 전처럼 이어 읽는다.
2. `이고`/`이거나` 뒤는 언제나 새 문장이다.
3. 기호 `그리고`/`또는` 뒤는 `startsLogicalSentence()`가 참이거나, 조건 안에서 다음 조사가 `이/가`이고 그 절의 마지막 낱말이 `isCallable`이 아닐 때 새 문장이다. 절은 깊이 0의 논리 연산자·`라면`·`동안` 앞까지다.
4. 같음의 오른쪽 값이 기호 논리 연산자로 이은 식이면 오류: `비교를 이을 때는 '이고'나 '이거나'를 씁니다. (예: 체력이 10이고 회원이라면:)`

- [ ] **Step 1: 실패하는 테스트를 쓴다**

```cpp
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
```

`expectError`는 `particle_test.cpp`의 것과 같은 도우미를 이 파일에 둔다.

- [ ] **Step 2: 실패를 확인한다.** `build/HongIkTests --gtest_filter='ConditionTest.*'`
- [ ] **Step 3: 구현하고 `readBound`를 지운다.** 규칙 1~4를 따른다.
- [ ] **Step 4: 전체 테스트를 돌린다.** `BoundConditionTest`, `PredicateTest`, `QuantitySentenceTest`는 고치지 않고 통과해야 한다.
- [ ] **Step 5: 커밋한다.** `feat: 비교 문장을 이고·이거나로 잇는다`

---

### Task 3: 읽지 못한 조건의 안내

**Files:** Modify `src/syntax/parser_condition.cpp`, `src/syntax/parser_expr.cpp`, `tests/language/condition_test.cpp`

**Interfaces:** Consumes `parseComparison`. Produces 없음.

- [ ] **Step 1: 실패하는 테스트를 쓴다**

```cpp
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
```

예문의 `체력`과 숫자는 고정된 글이다. 쓴 코드에서 만들지 않는다. `초과`는 `이하`, `미만`은 `이상`으로 안내한다.

- [ ] **Step 2: 실패를 확인한다.**
- [ ] **Step 3: 구현한다.** 마지막 경우는 지금 문장 `값을 견줄 때는 ==, >=, < 같은 기호를 씁니다. (예: 만약 나이 >= 18 라면:)` 뒤에 한 칸 띄고 덧붙인다. 오류의 줄·열은 읽지 못한 낱말이다.
- [ ] **Step 4: 전체 테스트를 돌리고 커밋한다.** `feat: 읽지 못한 조건에 고칠 문장을 알린다`

---

### Task 4: 만큼 앞의 계산식

**Files:** Modify `src/syntax/particles.cpp`(`QuantityReader::rewrite`), `tests/language/condition_test.cpp`

- [ ] **Step 1: 실패하는 테스트를 쓴다**

```cpp
TEST(QuantityExpressionTest, AmountsMayBeExpressions) {
    expectSameOutputOnBoth(kHead + "체력을 힘 * 2만큼 줄인다\n출력(체력)\n체력을 (힘 + 1)만큼 늘린다\n출력(체력)\n"
                                   "체력을 명단의 길이만큼 늘린다\n출력(체력)\n체력을 -3만큼 줄인다\n출력(체력)\n",
        "6\n9\n10\n13\n");
    expectError(kHead + "체력을 이름을 출력만큼 줄인다\n", "[6행] 에러");
}
```

- [ ] **Step 2: 실패를 확인한다.**
- [ ] **Step 3: 구현한다.** 조사와 `만큼` 사이의 토큰을 그대로 `+=`/`-=` 오른쪽에 둔다. 그 사이 깊이 0에 `조사` 토큰이나 논리 연산자가 있으면 바꾸지 않는다. `amountEnd`와 `numberAt`은 쓰는 곳이 없으면 지운다.
- [ ] **Step 4: 전체 테스트를 돌리고 커밋한다.** `feat: 만큼 앞에 계산식을 쓴다`

---

### Task 5: 전·후 대조와 문서

**Files:** Modify `docs/language-v1.md`(4절), `docs/predicates-v1.3.md`, `README.md`(「수치 조건을 한국어로 쓰기」, 「서술어로 조건 쓰기」, 「수량을 바꾸고 조건에 따라 반복하기」), `CHANGELOG.md`

- [ ] **Step 1: 고치기 전 실행 파일을 만든다.** `git worktree add ../hong-ik-base origin/main` 뒤 Release로 `HongIk`를 빌드한다.
- [ ] **Step 2: 코드를 모아 대조한다.** 대상은 저장소의 `*.hik`, hongik-new-web main의 `src/content/docs`에 있는 ` ```hik ` 블록, `landing/samples.ts`, `playground/data/examples.ts`, `playground/store/tabs.ts`의 코드 문자열이다. 파일마다 두 실행 파일을 VM과 `--eval`로 돌려(제한 10초, 입력 없음) 출력과 종료 코드를 견준다. 난수·현재 시각을 쓰는 코드는 빼고 이름을 적는다. 기대: 다른 것 0건. 전에 오류였던 코드가 실행되는 경우는 하나씩 보고 PR에 적는다.
- [ ] **Step 3: 문서를 고친다.** 설계의 「받을 문장」 표와 규칙 1~4를 `language-v1.md` 4절에 넣고 EBNF를 맞춘다. 문서의 `text` 코드 블록을 실행해 확인한다. CHANGELOG의 「한국어 문장으로 쓰기」에 같음·부정·잇기·계산식·`만약` 생략을 더한다.
- [ ] **Step 4: 전체 테스트를 돌리고 커밋한다.** `docs: 조건문 규칙과 변경 기록을 맞춘다`
- [ ] **Step 5: PR을 연다.** 고친 기존 테스트의 목록과 대조 결과(파일 수, 다른 것, 뺀 것)를 적는다.
