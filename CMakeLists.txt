cmake_minimum_required(VERSION 3.28)
project(HongIk)

# set(CMAKE_EXE_LINKER_FLAGS "-static")

# ----------------------------------------------------------------------------
# Sanitizer support
#
# Enable with: cmake -B build -DHONGIK_ENABLE_SANITIZERS=ON
# Pick a subset via HONGIK_SANITIZERS (default: "address;undefined").
# TSan and MSan are mutually exclusive with ASan, so don't combine them.
# Skipped automatically for Emscripten/WASM builds (no sanitizer runtime).
# ----------------------------------------------------------------------------
option(HONGIK_ENABLE_SANITIZERS "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
set(HONGIK_SANITIZERS "address;undefined" CACHE STRING "Semicolon-separated sanitizer list (e.g. address;undefined or thread)")

function(hongik_apply_sanitizers target)
    if(NOT HONGIK_ENABLE_SANITIZERS OR EMSCRIPTEN)
        return()
    endif()

    set(_flags "")
    if(MSVC)
        # MSVC supports ASan only; UBSan/TSan/MSan are unavailable.
        # /fsanitize=address는 네이티브 빌드 시작부에서 전역으로 건다 (FetchContent 의존성과 LNK2038 방지).
        return()
    else()
        foreach(_san IN LISTS HONGIK_SANITIZERS)
            list(APPEND _flags -fsanitize=${_san})
        endforeach()
        list(APPEND _flags -fno-omit-frame-pointer -fno-sanitize-recover=all)
    endif()

    if(_flags)
        target_compile_options(${target} PRIVATE ${_flags})
        if(NOT MSVC)
            target_link_options(${target} PRIVATE ${_flags})
        endif()
    endif()
endfunction()

# ----------------------------------------------------------------------------
# Windows 실행 파일 스택 크기
#
# 재귀 하강 파서·컴파일러·트리워킹 평가기는 AST 깊이만큼 C++ 스택을 쓴다. Windows 기본 스택
# (MSVC 1MB, MinGW 2MB)으로는 평가기 재귀 한도(1000)에 닿기 전에 스택이 넘쳐 프로세스가 죽는다.
# 16MB에서 MSVC Release·MSVC ASan·MinGW 모두 평가기 한도가 먼저 걸리고, VM은 식 깊이 5000 이상을 처리한다.
# 예약 크기라 실제 메모리는 쓰는 만큼만 잡힌다. Linux/macOS는 ulimit(기본 8MB)을 따른다.
# ----------------------------------------------------------------------------
set(HONGIK_STACK_BYTES 16777216 CACHE STRING "Windows 실행 파일의 스택 예약 크기(바이트)")

function(hongik_apply_stack_size target)
    if(MSVC)
        target_link_options(${target} PRIVATE "/STACK:${HONGIK_STACK_BYTES}")
    elseif(WIN32)
        target_link_options(${target} PRIVATE "-Wl,--stack,${HONGIK_STACK_BYTES}")
    endif()
endfunction()

# 언어 라이브러리. 입출력 장치를 모르고, apps/의 프로그램이 이 위에 선다.
set(HONGIK_CORE_SOURCES
        src/syntax/token.cpp
        src/syntax/keywords.cpp
        src/syntax/lexer.cpp
        src/syntax/interpolation.cpp
        src/syntax/particles.cpp
        src/syntax/word_order.cpp
        src/syntax/parser.cpp
        src/syntax/parser_stmt.cpp
        src/syntax/parser_expr.cpp
        src/syntax/parser_condition.cpp
        src/syntax/source.cpp
        src/analysis/type.cpp
        src/analysis/type_checker.cpp
        src/analysis/type_checker_discard.cpp
        src/analysis/type_checker_expr.cpp
        src/analysis/type_checker_flow.cpp
        src/analysis/type_checker_class.cpp
        src/runtime/environment.cpp
        src/runtime/io_interface.cpp
        src/runtime/builtin_registry.cpp
        src/runtime/builtins/math.cpp
        src/runtime/builtins/time.cpp
        src/runtime/builtins/string.cpp
        src/runtime/builtins/array.cpp
        src/runtime/builtins/collection.cpp
        src/runtime/builtins/io.cpp
        src/runtime/builtins/conversion.cpp
        src/runtime/builtins/json.cpp
        src/runtime/builtins/error.cpp
        src/vm/compiler.cpp
        src/vm/compiler_stmt.cpp
        src/vm/compiler_expr.cpp
        src/vm/peephole.cpp
        src/vm/vm.cpp
        src/vm/vm_calls.cpp
        src/vm/vm_classes.cpp
        src/vm/vm_collections.cpp
        src/vm/vm_control.cpp
        src/vm/vm_operators.cpp
        src/vm/vm_variables.cpp
        src/evaluator/evaluator.cpp
        src/evaluator/evaluator_stmt.cpp
        src/evaluator/evaluator_expr.cpp
)

set(HONGIK_WASM_SOURCES
        apps/wasm/wasm_interface.cpp
        apps/wasm/highlight.cpp
)

if(EMSCRIPTEN)
    set(CMAKE_CXX_STANDARD 20)
    # 브라우저의 WASM 예외를 쓴다. -fexceptions는 호출마다 JS를 거쳐 느리고 워커의 호출 스택을 먼저 채운다.
    add_compile_options(-fwasm-exceptions)

    add_library(HongIkCore STATIC ${HONGIK_CORE_SOURCES})
    target_include_directories(HongIkCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    # 정적 라이브러리 컴파일에도 링크와 같은 최적화를 줘 LTO·devirtualization 기회를 늘린다.
    target_compile_options(HongIkCore PRIVATE -O3 -flto)

    add_executable(hongik-wasm ${HONGIK_WASM_SOURCES} apps/wasm/bindings.cpp)
    target_include_directories(hongik-wasm PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/apps)
    target_link_libraries(hongik-wasm HongIkCore)

    set(WASM_LINK_FLAGS
        "--bind"
        "-sWASM=1"
        "-sALLOW_MEMORY_GROWTH=1"
        # 기본 64KB로는 고차 함수 콜백과 깊은 식이 자체 한도에 닿기 전에 스택이 넘친다.
        "-sSTACK_SIZE=4MB"
        "-sMODULARIZE=1"
        "-sEXPORT_NAME=HongIkModule"
        "-sENVIRONMENT=web,worker"
        "-sNO_EXIT_RUNTIME=1"
        "-fwasm-exceptions"
        "-O3"
        "-flto"
    )
    target_link_options(hongik-wasm PRIVATE ${WASM_LINK_FLAGS})
    set_target_properties(hongik-wasm PROPERTIES SUFFIX ".js")

else()
    set(CMAKE_CXX_STANDARD 26)

    # For visual studio — 모든 타깃 정의보다 앞에 있어야 적용된다
    add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

    # MSVC ASan은 같은 링크 단위의 모든 오브젝트가 STL 주석(annotate_vector/annotate_string) 설정이 같아야 한다.
    # 타깃별로만 걸면 FetchContent로 받은 gtest·benchmark와 LNK2038이 나므로 MSVC에서는 전역으로 건다.
    # 실행 시 clang_rt.asan_dynamic-x86_64.dll(MSVC bin\Hostx64\x64)이 PATH에 있어야 한다.
    if(MSVC AND HONGIK_ENABLE_SANITIZERS AND "address" IN_LIST HONGIK_SANITIZERS)
        add_compile_options(/fsanitize=address)
    endif()

    include(FetchContent)
    FetchContent_Declare(
            googletest
            URL https://github.com/google/googletest/archive/03597a01ee50ed33e9dfd640b249b4be3799d395.zip
    )
    # For Windows: Prevent overriding the parent project's compiler/linker settings
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    FetchContent_Declare(
            nlohmann_json
            URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    )
    FetchContent_MakeAvailable(nlohmann_json)

    FetchContent_Declare(
            googlebenchmark
            URL https://github.com/google/benchmark/archive/refs/tags/v1.9.1.zip
    )
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googlebenchmark)

    add_library(HongIkCore STATIC ${HONGIK_CORE_SOURCES})
    target_include_directories(HongIkCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    hongik_apply_sanitizers(HongIkCore)

    # ---- apps/cli ----
    add_library(HongIkCli STATIC apps/cli/command_line.cpp apps/cli/repl.cpp)
    target_include_directories(HongIkCli PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/apps)
    target_link_libraries(HongIkCli PUBLIC HongIkCore)
    hongik_apply_sanitizers(HongIkCli)

    add_executable(HongIk apps/cli/main.cpp)
    target_link_libraries(HongIk HongIkCli)
    hongik_apply_sanitizers(HongIk)
    hongik_apply_stack_size(HongIk)

    # ---- apps/lsp ----
    add_library(HongIkLsp STATIC
            apps/lsp/position.cpp
            apps/lsp/jsonrpc.cpp
            apps/lsp/document_store.cpp
            apps/lsp/symbol_collector.cpp
            apps/lsp/server.cpp
            apps/lsp/features/diagnostics.cpp
            apps/lsp/features/hover.cpp
            apps/lsp/features/completion.cpp
            apps/lsp/features/definition.cpp
            apps/lsp/features/symbols.cpp
    )
    target_include_directories(HongIkLsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/apps)
    target_link_libraries(HongIkLsp PUBLIC HongIkCore nlohmann_json::nlohmann_json)
    hongik_apply_sanitizers(HongIkLsp)

    add_executable(hongik-lsp apps/lsp/main.cpp)
    target_link_libraries(hongik-lsp HongIkLsp)
    hongik_apply_sanitizers(hongik-lsp)
    hongik_apply_stack_size(hongik-lsp)

    # ---- apps/wasm ----
    # WasmInterface는 plain C++이라 네이티브에서도 빌드해 테스트한다. 바인딩(bindings.cpp)만 Emscripten 전용이다.
    add_library(HongIkWasm STATIC ${HONGIK_WASM_SOURCES})
    target_include_directories(HongIkWasm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/apps)
    target_link_libraries(HongIkWasm PUBLIC HongIkCore)
    hongik_apply_sanitizers(HongIkWasm)

    # ---- benchmarks ----
    add_executable(HongIkBenchmarks benchmarks/main.cpp benchmarks/runner.cpp)
    target_include_directories(HongIkBenchmarks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(HongIkBenchmarks HongIkCore benchmark::benchmark)
    target_compile_definitions(HongIkBenchmarks PRIVATE
            "HONGIK_BENCH_SCENARIO_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/scenarios\"")
    hongik_apply_sanitizers(HongIkBenchmarks)
    hongik_apply_stack_size(HongIkBenchmarks)

    # ---- tests ----
    enable_testing()

    add_executable(HongIkTests
            tests/architecture_test.cpp
            tests/common/utf8_test.cpp
            tests/syntax/token_test.cpp
            tests/syntax/lexer_test.cpp
            tests/syntax/parser_test.cpp
            tests/syntax/parser_diagnostics_test.cpp
            tests/syntax/source_test.cpp
            tests/analysis/type_checker_test.cpp
            tests/runtime/checked_int_test.cpp
            tests/runtime/execution_limiter_test.cpp
            tests/runtime/io_interface_test.cpp
            tests/vm/vm_test.cpp
            tests/vm/peephole_test.cpp
            tests/evaluator/evaluator_test.cpp
            tests/language/golden_test.cpp
            tests/language/boundary_test.cpp
            tests/language/expression_depth_test.cpp
            tests/language/else_if_test.cpp
            tests/language/ending_test.cpp
            tests/language/word_order_test.cpp
            tests/language/pick_test.cpp
            tests/language/truth_test.cpp
            tests/language/control_flow_test.cpp
            tests/language/class_test.cpp
            tests/language/function_test.cpp
            tests/language/error_message_test.cpp
            tests/language/assignment_test.cpp
            tests/language/value_test.cpp
            tests/language/syntax_test.cpp
            tests/language/review_regression_test.cpp
            tests/language/robustness_test.cpp
            tests/language/suggestion_test.cpp
            tests/language/unpack_test.cpp
            tests/language/condition_test.cpp
            tests/language/particle_test.cpp
            tests/language/closure_test.cpp
            tests/language/equality_test.cpp
            tests/language/parse_message_test.cpp
            tests/language/builtin_function_test.cpp
            tests/language/raise_error_test.cpp
            tests/common/josa_test.cpp
            tests/language/string_interpolation_test.cpp
            tests/cli/command_line_test.cpp
            tests/cli/repl_test.cpp
            tests/lsp/position_test.cpp
            tests/lsp/jsonrpc_test.cpp
            tests/lsp/document_store_test.cpp
            tests/lsp/server_test.cpp
            tests/lsp/symbol_collector_test.cpp
            tests/wasm/wasm_interface_test.cpp
            tests/wasm/highlight_test.cpp
            tests/editors/vscode_grammar_test.cpp
            tests/benchmarks/scenarios_test.cpp
            benchmarks/runner.cpp
    )
    target_include_directories(HongIkTests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/tests
            ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_compile_definitions(HongIkTests PRIVATE
            "HONGIK_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\""
            "HONGIK_GOLDEN_FIXTURES_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/golden\""
            "HONGIK_BENCH_SCENARIO_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/scenarios\""
    )
    target_link_libraries(HongIkTests HongIkCli HongIkLsp HongIkWasm GTest::gtest_main)
    hongik_apply_sanitizers(HongIkTests)
    hongik_apply_stack_size(HongIkTests)

    include(GoogleTest)
    gtest_discover_tests(HongIkTests)
endif()
