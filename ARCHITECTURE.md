# 구조

## 실행 파이프라인

```
소스코드(한글) -> Lexer -> Parser -> Compiler -> VM -> 결과        (기본)
                  |         |          |          |
               Tokens     AST     Bytecode     Stack

             또는 (--eval)

소스코드(한글) -> Lexer -> Parser -> Evaluator -> 결과
                  |         |          |
               Tokens     AST    Environment
```

VM은 소스코드를 바이트코드로 컴파일한 뒤 스택 기반 가상 머신에서 실행합니다. 소스를 `Program`으로 바꾸는 단계(UTF-8 나누기, 토큰화, 빠진 블록 닫기, 파싱)는 `src/syntax/source.h`의 `parseSource` 하나가 맡고, CLI·LSP·WASM과 두 백엔드의 가져오기가 모두 이것을 씁니다.

## 디렉터리

`src/`는 언어 라이브러리(`HongIkCore`)이고 입출력 장치를 모릅니다. `apps/`는 그 위에서 도는 프로그램입니다.

| 경로 | 내용 |
|---|---|
| `src/common/` | 모든 층이 쓰는 것: UTF-8 글자 단위(`utf8.h`), JSON 문자열 이스케이프(`json_util.h`) |
| `src/syntax/` | 토큰, 키워드 표(`keywords.h`), 렉서, 조사 떼기(`particles.h`), 보간 자리 찾기(`interpolation.h`), AST(`ast/`), 파서, 파스 오류, 소스 → `Program`(`source.h`) |
| `src/analysis/` | 정적 타입 모델과 타입 검사기 |
| `src/runtime/` | 런타임 객체, 내장 함수(`builtins/`), 환경, I/O 콜백(`IOContext`), 실행 제한(`ExecutionLimiter`), 런타임 예외, 넘침 검사 정수 연산, 슬라이스 경계, 사용자 파일 경로 검사 |
| `src/vm/` | 바이트코드 컴파일러, 피홀 최적화, 가상 머신(기본 백엔드) |
| `src/evaluator/` | AST 순회 실행(`--eval`) |
| `apps/cli/` | 실행 파일 `HongIk`: 명령행, REPL, 파일 실행, 종료 코드 |
| `apps/lsp/` | Language Server(`hongik-lsp`)와 심볼 수집 |
| `apps/wasm/` | WASM(Emscripten) 바인딩, 인메모리 파일시스템, 신택스 하이라이트 토큰(`hongik-wasm`) |
| `editors/vscode/` | VSCode 확장(문법 하이라이팅, 스니펫, LSP 클라이언트) |
| `tests/` | Google Test(`HongIkTests`). `src/`·`apps/`와 같은 폴더 구조이고, 두 백엔드를 함께 거치는 언어 테스트는 `language/`, VSCode 문법 파일 검사는 `editors/` |
| `benchmarks/` | Google Benchmark 스위트(`HongIkBenchmarks` 타깃) |
| `scripts/` | 빌드 스크립트(`build-wasm.sh`) |
| `docs/` | 설계 스펙·계획, 벤치마크 결과 |

include는 `"syntax/lexer.h"`, `"cli/repl.h"`처럼 `src/`·`apps/` 기준으로 씁니다.

## 경계

폴더 사이의 include 방향은 `tests/architecture_test.cpp`의 표가 지킵니다. 새 폴더를 만들면 그 표에 규칙을 더해야 테스트가 통과합니다.

| 폴더 | include해도 되는 곳 |
|---|---|
| `src/common` | 없음 |
| `src/syntax` | common |
| `src/runtime` | common, syntax |
| `src/analysis` | common, syntax, runtime |
| `src/vm`, `src/evaluator` | common, syntax, runtime |
| `apps/*` | `src/` 전부 |

## 조사

렉서는 `명단에`를 이름 하나로 읽습니다. 파서는 시작할 때 `KnownNames`로 선언된 이름과 함수가 받는 조사를 모으고, `particles::separate`로 이름에 붙은 문법 낱말과 조사를 떼어 냅니다. `parseSource`는 떼어 낸 토큰을 `ParsedSource::tokens`로 돌려주고, LSP의 호버와 정의로 이동이 이것을 씁니다. 조사로 부른 문장은 파서가 `CallExpression`으로 바꿉니다. 타입 검사기는 조사를 모릅니다. 두 백엔드는 조사로 불렀다는 표시(`withParticles`)만 보고, `Builtin::particleCallError`가 배열의 `삭제`처럼 다른 뜻으로 읽히는 호출을 거절합니다. `의`는 다릅니다. 앞말이 객체인지는 실행해야 알 수 있어 `PossessiveExpression`으로 남기고, 두 백엔드가 필드, 메서드, 함수 순서로 찾습니다. 가져오는 파일의 함수가 받는 조사는 `parseSource`에 넘긴 `SourceReader`로 그 파일을 읽어 알아냅니다. 실행할 때 읽는 파일과 같도록 `src/runtime/import_reader.h`의 `importReader`를 넘깁니다. 떼는 자리는 그대로 두면 파스 오류가 나는 곳뿐입니다. 규칙을 늘릴 때도 이 조건을 지킵니다.

논리를 돌려주는 내장 함수(`KnownNames::logicalSentences`)로 끝나는 문장만 `그리고`와 `또는`에서 끊어 읽습니다. 다른 함수까지 넓히면 `x 그리고 y를 출력`의 뜻이 바뀝니다. 메서드를 조사로 부른 문장에는 파서가 고칠 방법을 `CallExpression::methodAdvice`에 적고, 두 백엔드와 타입 검사기는 앞말이 그 메서드를 가진 객체일 때 그것을 알립니다.

## 지켜야 할 규칙

- 실행 오류 문장을 두 백엔드에서 낼 때는 `src/runtime/error_message.h`에 적고 함께 씁니다.
- 내장 함수는 `src/runtime/builtin_registry.cpp`에 등록합니다. 인자가 둘 이상이고 조사로 부를 함수는 `src/syntax/particles.cpp`의 `KnownNames`에, 나머지 내장 함수는 같은 파일의 `exampleCalls`에 적습니다. 한 곳에라도 있어야 그 이름 뒤의 조사를 읽습니다. 정적 검사용 시그니처는 `src/runtime/builtin_signatures.h`에 있습니다. 결과를 버리면 경고할 함수인지도 거기에 적습니다(`BuiltinUse`).
- 네이티브 빌드(C++26)와 WASM 빌드(C++20)는 같은 코어 소스(`HONGIK_CORE_SOURCES`)를 컴파일합니다.
- 키워드는 `src/syntax/keywords.cpp`에만 적습니다. 키워드나 내장 함수를 더하면 `editors/vscode/syntaxes/hongik.tmLanguage.json`도 함께 고칩니다. `tests/editors/vscode_grammar_test.cpp`가 둘이 같은지 봅니다. 이 문법 파일은 릴리스 `wasm-latest`에 함께 올라가 hongik-new-web이 받아 씁니다.
