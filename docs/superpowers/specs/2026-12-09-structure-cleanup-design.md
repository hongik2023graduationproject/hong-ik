# 저장소 구조 정리 설계

## 목표

구조만 보고 "다음 기능이 어디에 들어가나"가 보이게 한다. 폴더 경계를 역할 경계와 맞추고, 같은 사실은 한 곳에 둔다. 언어 동작과 WASM 바인딩의 JSON 형식은 바꾸지 않는다. VM이 재귀에서 시간 제한을 넘기던 결함은 함께 고친다.

## 점검 결과

| # | 지금 | 바꾼 뒤 |
|---|---|---|
| D1 | VM은 반복문 되돌이(`opLoop`, for-each)에서만 시간을 잰다. 재귀 피보나치 36이 5초 제한을 넘겨 42초 돌았다 | 함수 호출(`opCall`)에서도 시간을 잰다 |
| S1 | 소스 → `Program`(UTF-8 쪼개기 → 토큰화 → 빠진 블록 닫기 → 파싱)이 일곱 곳(repl 둘, wasm, lsp, benchmarks, evaluator·vm의 가져오기)에 있다 | `syntax/source.h`의 함수 하나 |
| S2 | UTF-8 코드포인트 쪼개기가 `Utf8Converter::Convert`와 `utf8::toCodePoints` 두 벌이다 | `common/utf8.h` 하나 |
| S3 | `util/`에 주인이 다른 것이 섞였다. 정적 타입 모델(`type.h`)은 analyzer만 쓰고, `type_utils.h`는 `vm/opcode.h`를 include해 공용 층이 VM에 기댄다. 블록 닫기(`token_utils.h`)는 문법의 일이다 | 각자 주인 폴더로. `common/`에는 모두가 쓰는 것만 |
| S4 | 오류가 `exception/`(던지는 예외)과 `error/`(`HongIkError`)로 갈렸다. `HongIkError`는 던지는 곳이 없어 wasm의 `catch`는 닿지 않고, repl은 정적 함수 `formatError` 하나만 쓴다 | 예외는 던지는 층에: 파스 오류는 `syntax/parse_error.h`, 런타임 예외는 `runtime/runtime_exception.h`. `HongIkError`는 지우고, 소스 줄을 붙인 출력은 cli가 만든다 |
| S5 | 콘솔 REPL(`cin`·`cout`)이 코어 소스에 들어 있어 WASM에도 실린다. `Repl::FileMode`가 파일 실행도 맡는다 | 진입점(cli·lsp·wasm)을 `apps/`로. 코어 라이브러리는 입출력을 모른다 |
| S6 | `analyzer/`에 독자가 다른 셋이 있다: 하이라이트 토큰(wasm만), 타입 검사(cli·lsp), 심볼 수집(lsp만) | 하이라이트는 `apps/wasm`, 심볼 수집은 `apps/lsp`, 타입 검사는 `src/analysis` |
| S7 | 코어 폴더 20개가 문서·도구와 함께 루트에 평평하다 | 아래 배치 |
| S8 | 키워드 표가 렉서의 맵과 `TokenTypeToString`의 switch에 두 벌, VSCode 문법 정규식에 한 벌 있다 | 표 하나. 문법 파일과의 일치는 테스트가 지킨다 |
| S9 | tmLanguage가 hong-ik과 hongik-new-web에 두 벌이다 | hong-ik이 기준. WASM처럼 릴리스 자산으로 내고 new-web이 받아 간다 |
| F1 | `Evaluator::eval`이 658줄이고 `dynamic_cast` 분기가 191번이다 | 문장·식 종류별 함수로 나누고 파일을 `evaluator_stmt.cpp`·`evaluator_expr.cpp`로(compiler·type_checker와 같은 꼴) |
| F2 | `parser.cpp`가 1,316줄이다. 함수는 적당하다(최장 141줄) | `parser_stmt.cpp`·`parser_expr.cpp`로 파일만 가른다 |
| F3 | `Lexer::Tokenize` 184줄, `VM::opCall` 135줄 | 단계 이름 붙은 함수로 나눈다. `VM::run`의 opcode switch는 VM의 정석이라 둔다 |

## 앞선 설계와의 관계

`2026-05-10-hong-ik-structure-refactor-design.md`는 0단계(안전망)까지 진행되고 멈췄다. `util/` 해체, 오류 통합, 진입점 분리, 루트 기준 include는 그 설계와 같은 방향이고, 진입점 폴더 이름 `apps/`도 그 설계(그리고 hongik-new-web의 `apps/site`)를 따른다. 다른 점은 셋이다.

- `src/hongik/<축>/<모듈>` 두 단 대신 `src/<컴포넌트>` 한 단. 설치되는 헤더가 없어 `hongik/` 접두는 하는 일이 없다.
- `hongik::` 네임스페이스로 옮기지 않는다. 이름 충돌이 없고 모든 파일을 고치는 값에 견줄 이득이 없다.
- 모듈마다 정적 라이브러리를 두지 않고 경계 테스트로 방향을 막는다(아래 「배치」).

그 설계 뒤에 생긴 LSP와 정적 타입 검사는 `apps/lsp`와 `src/analysis`로 들어간다.

## 배치

```
src/                      언어 라이브러리(HongIkCore). 입출력 장치를 모른다
├── common/               모든 층이 쓰는 것: utf8, json_util
├── syntax/               token, keywords, lexer, ast/, parser, parse_error, source(소스 → Program)
├── analysis/             정적 타입 모델과 타입 검사
├── runtime/              객체, 내장 함수(builtins/), 환경, IOContext, 실행 제한, 런타임 예외, checked_int, slice_utils, path_utils
├── vm/                   바이트코드 컴파일러, 피홀, VM(기본 백엔드)
└── evaluator/            AST 순회 실행(--eval)
apps/                    라이브러리를 쓰는 프로그램
├── cli/                  main, REPL, 파일 실행(HongIk)
├── lsp/                  Language Server(hongik-lsp), 심볼 수집
└── wasm/                 Emscripten 바인딩, 인메모리 파일시스템, 하이라이트 토큰(hongik-wasm)
editors/vscode/           VSCode 확장. 문법 파일의 기준
tests/                    src·apps와 같은 폴더 구조
benchmarks/  docs/  scripts/
```

- `src/`와 `apps/`의 경계는 "누가 누구를 쓰나"다. 앱은 코어를 쓰고 코어는 앱을 모른다. Luau(`Ast/`·`Compiler/`·`VM/`·`Analysis/`·`CLI/`)와 Wren(`src/vm`·`src/optional`)도 언어 코어와 그 위의 프로그램을 가른다.
- include는 루트 기준으로 쓴다(`"syntax/lexer.h"`, `"cli/repl.h"`). 포함 경로는 코어가 `src/`, 앱과 테스트가 `apps/`를 더한다. 지금의 `"../token/token.h"`는 파일을 옮길 때마다 깨지고, 어느 층을 부르는지가 안 보인다.
- 컴포넌트마다 CMake 타깃을 두는 안(Luau)은 고르지 않았다. 헤더가 한 포함 경로를 쓰면 타깃을 나눠도 include 방향을 못 막는다. Luau가 막는 것은 컴포넌트마다 `include/`를 따로 두기 때문인데, 이 저장소 크기(코어 약 12,000줄)에 그 이중 폴더는 무겁다. 대신 방향은 아래 경계 테스트가 막는다. CMake 타깃은 독자가 갈리는 곳에만 둔다: 코어(`HongIkCore`), 앱 셋, 테스트, 벤치마크.

## 경계

`tests/architecture_test.cpp`가 `src/`·`apps/`의 `#include "..."`를 읽어 아래 표를 어기면 실패한다. 표는 테스트 파일 맨 위에 둔다.

| 폴더 | include해도 되는 곳 |
|---|---|
| `src/common` | 없음 |
| `src/syntax` | common |
| `src/runtime` | common, syntax |
| `src/analysis` | common, syntax, runtime |
| `src/vm`, `src/evaluator` | common, syntax, runtime |
| `apps/*` | src 전부, 자기 폴더 |

- runtime이 syntax를 아는 것은 함수 객체가 AST 본문을 쥐기 때문이다(`object.h`).
- analysis가 runtime을 아는 것은 정적 타입이 런타임 타입 종류(`ObjectType`)와 내장 함수 시그니처를 재사용하기 때문이다(정적 타입 설계 D2.3).
- vm과 evaluator는 서로 모른다. 같은 일(가져오기)은 syntax의 `source`를 함께 쓴다.

## 결정

- **D1**: 시간 확인을 `opCall` 입구에 더한다. 호출마다 `steady_clock`을 읽는 비용은 벤치마크(`HongIkBenchmarks`의 재귀 시나리오)로 전·후를 재고, 눈에 띄면 호출 N번마다 재는 방식으로 바꾼다. 평가기는 노드마다 이미 잰다.
- **S1**: `parseSource(text)`가 토큰과 `Program`, 파서 오류·진단을 돌려준다. 렉서 오류는 지금처럼 던진다. 호출자의 오류 처리(wasm·cli는 첫 파서 오류를 던짐, lsp는 진단으로 모음, 가져오기는 문구를 붙임)는 호출자에 남는다. 대화형 REPL은 줄마다 토큰을 이어 붙이다 블록이 닫히면 파싱하는 다른 흐름이라 그대로 둔다. 렉서는 들여쓰기 깊이를 호출 사이에 이어 쓰므로 `parseSource`는 부를 때마다 새 렉서를 만든다.
- **S4**: 처음에는 예외를 `common/errors.h` 한 곳에 두려 했으나, 파스 오류가 토큰을 받아 common이 syntax를 include하게 되어 경계 테스트가 막았다. 그래서 예외는 던지는 층에 둔다(`syntax/parse_error.h`, `runtime/runtime_exception.h`). `HongIkError`와 그 테스트는 지운다. wasm의 오류 JSON은 지금 실제로 나가는 글자(`type` `RuntimeError`, `typeCode` 1, 위치 0)를 그대로 내는 함수 하나가 된다. hongik-new-web이 이 형식을 읽으므로 글자를 고정하는 테스트를 먼저 둔다.
- **S8**: `syntax/keywords.h`의 표 하나(`{글자, TokenType}`)에서 렉서 맵과 `TokenTypeToString`의 키워드 갈래를 만든다. `tests/editors/vscode_grammar_test.cpp`가 tmLanguage의 키워드 정규식에 든 낱말과 표가 같은지 본다.
- **S9**: 릴리스 워크플로가 `wasm-latest`에 `hongik.tmLanguage.json`을 같이 올린다. new-web은 `sync-wasm.sh`처럼 받아 간다(new-web 쪽 변경은 그 저장소에서 한다).
- **주석**: 이번 범위에서 운영 코드 주석을 일괄로 지우지 않는다. 옮기거나 고치는 함수에서만 이름과 구조로 대신할 수 있는 주석을 정리한다.
- **이름**: 옮기면서 역할과 어긋난 이름만 바꾼다. `Utf8Converter::Convert`는 지우고 이미 있던 `utf8::toCodePoints`를 쓴다(`split`은 구분자로 쪼개는 관례와 겹친다). 끝이 잘린 바이트는 두 구현이 달리 다뤘는데(남김·버림), 입력을 조용히 버리지 않도록 남기는 쪽으로 맞춘다. 그 밖에 `analyzer` → `apps/wasm/highlight`(클래스 `Highlighter`), `sandbox/execution_limiter` → `runtime/execution_limiter`. `common/`의 파일 이름은 네임스페이스와 같게 둔다(`utf8.h`의 `utf8::`, `json_util.h`의 `json_util::`). `checked_int`·`slice_utils`·`path_utils`는 런타임(VM·평가기·내장 함수)만 써서 runtime으로 간다. `Parser::Parsing` 같은 공개 메서드 이름은 이번에 두고 따로 정한다.

## PR 나누기

| 순서 | 브랜치 | 내용 |
|---|---|---|
| 1 | `refactor/structure-design` | 이 설계와 계획 |
| 2 | `fix/vm-call-timeout` | D1 |
| 3 | `refactor/parse-source` | S1 |
| 4 | `refactor/common` | S2, S3, S4 |
| 5 | `refactor/layout` | S5, S6, S7, 루트 기준 include, 경계 테스트 |
| 6 | `refactor/keywords` | S8, S9 |
| 7 | `refactor/split-large-functions` | F1, F2, F3 |

내용을 합치는 PR(3·4)을 폴더 이동(5)보다 먼저 둬 옮길 파일 수를 줄인다. 이동 뒤의 PR은 새 경로에서 작업한다. 각 PR은 앞 PR 위에 쌓는다.

## 검증

- PR마다 `cmake --build build`와 `ctest --test-dir build --output-on-failure --timeout 120`(macOS, Linux CI, Windows CI).
- 폴더 이동 PR은 이동 전후 `HongIk`로 `tests/fixtures/golden`과 `benchmarks/scenarios`를 돌린 출력이 같은지 비교한다.
- WASM 빌드는 릴리스 워크플로가 main push 때만 돌아 PR에서는 확인되지 않는다. 소스 목록이나 포함 경로를 바꾸는 PR(3·4·5)은 로컬 emsdk로 `hongik-wasm`을 빌드해 확인한다. JSON 형식은 S4의 고정 테스트가 지킨다.
