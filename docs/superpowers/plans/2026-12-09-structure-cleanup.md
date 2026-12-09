# 저장소 구조 정리 계획

설계: `docs/superpowers/specs/2026-12-09-structure-cleanup-design.md`. 각 PR은 앞 PR 위에 쌓고, 끝날 때마다 빌드와 ctest를 돌린다.

## PR 2. `fix/vm-call-timeout` (D1)

1. `tests/vm_test.cpp`에 실패하는 테스트: 시간 제한 0인 리미터로 반복문 없는 재귀 함수를 VM에서 돌리면 `RuntimeException`이 난다.
2. `VM::opCall` 입구에서 `checkLimits()`를 부른다.
3. 비용을 전·후로 재 PR에 적는다. `HongIkBenchmarks`는 리미터 없이 VM을 돌려 이 비용이 안 보이므로, 리미터를 붙인 피보나치(27)로 잰다. 평가기는 노드마다 이미 재므로 테스트를 더하지 않는다.

## PR 3. `refactor/parse-source` (S1)

1. `parser/source.h`(이동 뒤 `syntax/source.h`)에 `ParsedSource parseSource(std::string)`. 대화형 REPL은 그대로 둔다.
2. 테스트: 열린 블록이 닫히는지, 파서 오류가 결과에 담기는지.
3. 호출자 일곱 곳을 바꾼다. 출력이 바뀌지 않는지는 기존 golden·repl·wasm·lsp 테스트가 본다.
4. `util/token_utils.h`를 지운다.

## PR 4. `refactor/common` (S2, S3, S4)

1. wasm 오류 JSON의 지금 글자를 고정하는 테스트(파서 오류, 런타임 오류)를 먼저 둔다.
2. `utf8_converter/`를 `util/utf8_utils.h`로 합치고(`utf8::toCodePoints`), 호출자를 바꾼다. 첫 바이트로 글자 길이를 정하는 코드 네 벌도 하나로. 테스트도 합친다.
3. `util/type.{h,cpp}`·`type_checker_util.h`를 analyzer로, `opToSymbol`을 vm으로, 나머지 `type_utils.h`(한글 타입 이름, 선언 호환)를 object로 옮긴다.
4. `exception/exception.h`를 `util/errors.h`로 옮긴다. `HongIkError`와 그 테스트를 지우고, 닿지 않던 wasm의 `HongIkError` 갈래를 지우고, repl의 `formatError`는 repl 안으로 옮겨 출력을 테스트로 고정한다.

## PR 5. `refactor/layout` (S5, S6, S7)

1. 이동 전 golden·벤치마크 시나리오 출력을 떠 둔다.
2. `git mv`로 설계의 배치대로 옮긴다. include를 루트 기준으로 바꾼다.
3. CMake: `HongIkCore`(src 전부), `HongIk`(cli), `hongik-lsp`, `hongik-wasm`, 테스트·벤치마크. REPL을 코어 소스에서 뺀다.
4. `analyzer.cpp`를 `apps/wasm/highlight`로, `symbol_collector`를 `apps/lsp`로.
5. `tests/`를 같은 폴더 구조로 옮기고 테스트 파일을 시험하는 소스와 짝짓는다.
6. `tests/architecture_test.cpp`(경계 표)를 더한다.
7. 문서(README·ARCHITECTURE·CONTRIBUTING·CLAUDE.md·CI 경로)를 새 경로로 고친다.
8. 이동 후 출력을 이동 전과 비교한다. 로컬 emsdk로 `hongik-wasm`을 빌드한다.

## PR 6. `refactor/keywords` (S8, S9)

1. `tests/editors/vscode_grammar_test.cpp`: 문법 파일의 키워드 낱말 = 키워드 표.
2. `syntax/keywords.h` 표 하나에서 렉서 맵과 `TokenTypeToString`의 키워드 갈래를 만든다.
3. 릴리스 워크플로가 `wasm-latest`에 `hongik.tmLanguage.json`을 올린다.

## PR 7. `refactor/split-large-functions` (F1, F2, F3)

1. `Evaluator::eval`을 문장·식 분기 함수로 나누고 파일을 `evaluator_stmt.cpp`·`evaluator_expr.cpp`로.
2. `parser.cpp`를 `parser_stmt.cpp`·`parser_expr.cpp`로.
3. `Lexer::Tokenize`, `VM::opCall`을 단계 함수로.
4. 각 단계 뒤 ctest. 동작을 바꾸지 않으므로 테스트는 거의 고치지 않는다.
