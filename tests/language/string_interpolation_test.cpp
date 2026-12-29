// 문자열 보간 "{식}" — 파서 분해(InterpolatedStringLiteral), 중괄호 이스케이프 규칙, 오류 메시지,
// VM·트리워킹 출력 일치(출력()과 같은 값 → 문자열 형식), 타입 검사기·LSP 진단.
#include "lsp/jsonrpc.h"
#include "lsp/server.h"
#include "analysis/type_checker.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/literals.h"
#include "syntax/ast/statements.h"
#include "syntax/lexer.h"
#include "syntax/source.h"
#include "run_source_helper.h"
#include <gtest/gtest.h>
#include <sstream>
#include <string>

using test_helper::expectSameOutputOnBoth;
using test_helper::runSourceFile;

namespace {

    // 소스 한 줄짜리 식 문장의 식 노드
    std::shared_ptr<Expression> parseSingleExpression(const std::string& src) {
        auto parsed  = parseSource(src + "\n");
        auto program = parsed.program;
        EXPECT_TRUE(parsed.errors.empty()) << parsed.errors.front();
        if (program->statements.size() != 1) {
            ADD_FAILURE() << "문장 수가 1이 아님: " << program->statements.size();
            return nullptr;
        }
        auto stmt = std::dynamic_pointer_cast<ExpressionStatement>(program->statements[0]);
        return stmt ? stmt->expression : nullptr;
    }

    std::string plainValue(const std::string& src) {
        auto expr = parseSingleExpression(src);
        auto* lit = dynamic_cast<StringLiteral*>(expr.get());
        if (!lit) {
            ADD_FAILURE() << "StringLiteral이 아님: " << src;
            return "<not plain>";
        }
        return lit->value;
    }

    std::string firstParseError(const std::string& src) {
        auto parsed = parseSource(src);
        return parsed.errors.empty() ? std::string() : parsed.errors.front();
    }

    TypeChecker::Result typeCheck(const std::string& src) {
        auto parsed  = parseSource(src);
        auto program = parsed.program;
        EXPECT_TRUE(parsed.errors.empty()) << parsed.errors.front();
        TypeChecker tc;
        return tc.check(program);
    }

} // namespace

// ───────────────────────────── 파서 ─────────────────────────────

TEST(InterpolationParserTest, SplitsLiteralsAndExpressions) {
    auto expr  = parseSingleExpression("\"안녕 {이름}님, {나이 + 1}살\"");
    auto* node = dynamic_cast<InterpolatedStringLiteral*>(expr.get());
    ASSERT_NE(node, nullptr);
    ASSERT_EQ(node->literals.size(), 3u);
    ASSERT_EQ(node->expressions.size(), 2u);
    EXPECT_EQ(node->literals[0], "안녕 ");
    EXPECT_EQ(node->literals[1], "님, ");
    EXPECT_EQ(node->literals[2], "살");
    auto* id = dynamic_cast<IdentifierExpression*>(node->expressions[0].get());
    ASSERT_NE(id, nullptr);
    EXPECT_EQ(id->name, "이름");
    EXPECT_NE(dynamic_cast<InfixExpression*>(node->expressions[1].get()), nullptr);
    EXPECT_EQ(node->String(), "\"안녕 {이름}님, {(나이 + 1)}살\"");
}

TEST(InterpolationParserTest, AnyExpressionKind) {
    for (const std::string src : {"\"{숫자들[0]}\"", "\"{단 * i}\"", "\"{자기.이름}\"", "\"{학생[\\\"이름\\\"]}\"",
             "\"{함수호출()}\"", "\"{p.소개(1, 2)}\"", "\"{-x}\"", "\"{(a, b)}\"", "\"{[1, 2][0]}\"",
             "\"{f({\\\"a\\\": {\\\"b\\\": 1}})}\"", "\"{  공백  }\"",
             // 사전 리터럴로 시작하는 식은 {{ 이스케이프와 겹치지 않게 한 칸 띄운다
             "\"{ {\\\"k\\\": 1}[\\\"k\\\"] }\""}) {
        auto expr  = parseSingleExpression(src);
        auto* node = dynamic_cast<InterpolatedStringLiteral*>(expr.get());
        ASSERT_NE(node, nullptr) << src;
        EXPECT_EQ(node->expressions.size(), 1u) << src;
        EXPECT_EQ(node->literals.size(), 2u) << src;
    }
}

TEST(InterpolationParserTest, StringWithoutInterpolationStaysPlain) {
    EXPECT_EQ(plainValue("\"그냥 문자열\""), "그냥 문자열");
    EXPECT_EQ(plainValue("\"\""), "");
}

TEST(InterpolationParserTest, DoubledBracesAreLiteralBraces) {
    EXPECT_EQ(plainValue("\"{{x}}\""), "{x}");
    EXPECT_EQ(plainValue("\"{{\\\"이름\\\": 1}}\""), "{\"이름\": 1}");
    EXPECT_EQ(plainValue("\"a{{b\""), "a{b");
    EXPECT_EQ(plainValue("\"a}}b\""), "a}b");
}

TEST(InterpolationParserTest, BackslashBracesAreLiteralBraces) {
    // 렉서가 \{ \} 를 {{ }} 로 바꿔 넘긴다
    EXPECT_EQ(plainValue("\"\\{\\\"이름\\\": 1\\}\""), "{\"이름\": 1}");
    EXPECT_EQ(plainValue("\"\\{x\\}\""), "{x}");
}

TEST(InterpolationParserTest, EscapedBackslashBeforeBraceStillInterpolates) {
    // "\\{x}" = 백슬래시 글자 + {x} 보간 — \{ 이스케이프와 구별된다
    auto expr  = parseSingleExpression("\"\\\\{x}\"");
    auto* node = dynamic_cast<InterpolatedStringLiteral*>(expr.get());
    ASSERT_NE(node, nullptr);
    EXPECT_EQ(node->literals[0], "\\");
}

TEST(InterpolationParserTest, BackwardCompatibleLiteralBraces) {
    EXPECT_EQ(plainValue("\"{\""), "{"); // 짝 없는 {
    EXPECT_EQ(plainValue("\"\\\"a\\\": 1}\""), "\"a\": 1}"); // 짝 없는 }
    EXPECT_EQ(plainValue("\"빈 {} 사전\""), "빈 {} 사전"); // 빈 {}
    EXPECT_EQ(plainValue("\"{  }\""), "{  }");
    EXPECT_EQ(plainValue("\"a { b\""), "a { b");
}

TEST(InterpolationParserTest, BracesInsideNestedStringDoNotCloseInterpolation) {
    auto expr  = parseSingleExpression("\"<{\\\"}\\\" + x}>\"");
    auto* node = dynamic_cast<InterpolatedStringLiteral*>(expr.get());
    ASSERT_NE(node, nullptr);
    ASSERT_EQ(node->expressions.size(), 1u);
    EXPECT_EQ(node->literals[0], "<");
    EXPECT_EQ(node->literals[1], ">");
    auto* infix = dynamic_cast<InfixExpression*>(node->expressions[0].get());
    ASSERT_NE(infix, nullptr);
    auto* left = dynamic_cast<StringLiteral*>(infix->left.get());
    ASSERT_NE(left, nullptr);
    EXPECT_EQ(left->value, "}");
}

TEST(InterpolationParserTest, NestedInterpolationInsideInnerString) {
    auto expr  = parseSingleExpression("\"바깥 {\\\"안쪽 {x}\\\"}\"");
    auto* node = dynamic_cast<InterpolatedStringLiteral*>(expr.get());
    ASSERT_NE(node, nullptr);
    ASSERT_EQ(node->expressions.size(), 1u);
    EXPECT_NE(dynamic_cast<InterpolatedStringLiteral*>(node->expressions[0].get()), nullptr);
}

TEST(InterpolationParserTest, InnerNodesCarryStringLine) {
    auto parsed  = parseSource("정수 a = 1\n\n출력(\"{a + 1}\")\n");
    auto program = parsed.program;
    ASSERT_TRUE(parsed.errors.empty());
    auto stmt = std::dynamic_pointer_cast<ExpressionStatement>(program->statements.back());
    ASSERT_NE(stmt, nullptr);
    auto* call = dynamic_cast<CallExpression*>(stmt->expression.get());
    ASSERT_NE(call, nullptr);
    auto* node = dynamic_cast<InterpolatedStringLiteral*>(call->arguments[0].get());
    ASSERT_NE(node, nullptr);
    EXPECT_EQ(node->line, 3);
    EXPECT_EQ(node->expressions[0]->line, 3);
}

TEST(InterpolationParserTest, MalformedExpressionIsKoreanParseErrorWithLine) {
    auto err = firstParseError("정수 a = 1\n\n출력(\"값: {a +}\")\n");
    EXPECT_NE(err.find("[줄 3] 문자열 보간 {a +} 안의 식을 해석할 수 없습니다"), std::string::npos) << err;
    EXPECT_NE(err.find("{{ 와 }}"), std::string::npos) << err;
}

TEST(InterpolationParserTest, TrailingTokensAreRejected) {
    auto err = firstParseError("출력(\"{a b}\")\n");
    EXPECT_NE(
        err.find("문자열 보간 {a b} 안의 식을 해석할 수 없습니다: 식 뒤에 'b'이(가) 더 있습니다."), std::string::npos)
        << err;
}

TEST(InterpolationParserTest, TextOnNextLineIsNotDropped) {
    for (const std::string gap : {"\n", "\n  ", "\n    "}) {
        auto err = firstParseError("출력(\"{a" + gap + "b}\")\n");
        EXPECT_NE(err.find("식 뒤에 'b'이(가) 더 있습니다."), std::string::npos) << err;
    }
}

TEST(InterpolationParserTest, JsonLikeTextWithoutEscapeExplainsBraceRule) {
    auto err = firstParseError("출력(\"{\\\"이름\\\": 1}\")\n");
    EXPECT_NE(err.find("문자열 보간 {\"이름\": 1} 안의 식을 해석할 수 없습니다"), std::string::npos) << err;
    EXPECT_NE(err.find("\\{ 와 \\}"), std::string::npos) << err;
}

TEST(InterpolationParserTest, LexerErrorInsideInterpolationIsWrapped) {
    auto err = firstParseError("출력(\"{a @ b}\")\n");
    EXPECT_NE(err.find("문자열 보간 {a @ b} 안의 식을 해석할 수 없습니다: 알 수 없는 문자 '@'"), std::string::npos)
        << err;
}

TEST(InterpolationParserTest, NestedErrorHintAppearsOnce) {
    auto err      = firstParseError("출력(\"{\\\"{1 +}\\\"}\")\n");
    const auto at = err.find("{{ 와 }}");
    ASSERT_NE(at, std::string::npos) << err;
    EXPECT_EQ(err.find("{{ 와 }}", at + 1), std::string::npos) << err;
}

TEST(InterpolationParserTest, DiagnosticPointsAtStringToken) {
    auto parsed = parseSource("출력(\"{1 +}\")\n");
    ASSERT_EQ(parsed.diagnostics.size(), 1u);
    const auto& d = parsed.diagnostics[0];
    EXPECT_EQ(d.line, 1);
    EXPECT_EQ(d.column, 3); // 출(0)력(1)((2)"(3)
    EXPECT_GT(d.endColumn, d.column);
}

TEST(InterpolationParserTest, ExpressionDepthLimitCountsInterpolatedPart) {
    // 바깥 괄호 2000 + 보간 안 괄호 2000 → 합쳐 한도(3000) 초과
    const std::string inner = std::string(2000, '(') + "1" + std::string(2000, ')');
    const std::string src   = std::string(2000, '(') + "\"{" + inner + "}\"" + std::string(2000, ')') + "\n";
    auto err                = firstParseError(src);
    EXPECT_NE(err.find("식이 너무 깊게 중첩되었습니다"), std::string::npos) << err.substr(0, 200);
}

// ───────────────────────────── 실행 (VM·트리워킹 일치) ─────────────────────────────

TEST(InterpolationRunTest, BareIdentifierBackwardCompatible) {
    expectSameOutputOnBoth(
        "문자 이름 = \"홍길동\"\n정수 나이 = 25\n출력(\"{이름}님은 {나이}살입니다\")\n", "홍길동님은 25살입니다\n");
}

TEST(InterpolationRunTest, IndexingArithmeticMemberAndCalls) {
    const std::string program = "정수 단 = 3\n"
                                "배열 숫자들 = [10, 20, 30]\n"
                                "사전 학생 = {\"이름\": \"철수\", \"점수\": 90}\n"
                                "클래스 사람:\n"
                                "    문자 이름\n"
                                "    생성(문자 n):\n"
                                "        자기.이름 = n\n"
                                "    함수 소개() -> 문자:\n"
                                "        리턴 \"저는 {자기.이름}입니다\"\n"
                                "함수 두배(정수 x) -> 정수:\n"
                                "    리턴 x * 2\n"
                                "사람 p = 사람(\"영희\")\n"
                                "각각 정수 i [1, 2, 3] 에서:\n"
                                "    출력(\"{단} x {i} = {단 * i}\")\n"
                                "출력(\"첫째 {숫자들[0]}, 마지막 {숫자들[길이(숫자들) - 1]}\")\n"
                                "출력(\"{학생[\\\"이름\\\"]}: {학생[\\\"점수\\\"] + 5}점\")\n"
                                "출력(\"{p.이름} / {p.소개()} / {두배(21)} / {두배(두배(1))}\")\n";
    expectSameOutputOnBoth(program, "3 x 1 = 3\n3 x 2 = 6\n3 x 3 = 9\n"
                                    "첫째 10, 마지막 30\n"
                                    "철수: 95점\n"
                                    "영희 / 저는 영희입니다 / 42 / 4\n");
}

TEST(InterpolationRunTest, ExpressionMaySpanLinesWithAnyIndent) {
    expectSameOutputOnBoth("정수 x = 3\n"
                           "출력(\"{x\n+ 2}\")\n"
                           "출력(\"{x\n  + 2 // 설명\n    + 1}\")\n"
                           "출력(\"{\n  x +\n   1\n}\")\n",
        "5\n6\n4\n");
}

TEST(InterpolationRunTest, FormattingMatchesPrint) {
    // 값 → 문자열 변환은 출력()과 같다
    const std::string values[] = {"1.0", "-0.0", "0.1 + 0.2", "[\\\"a\\\", 1.5, 없음, true]",
        "({\\\"k\\\": \\\"v\\\"})", "(\\\"a\\\", 1)", "없음", "1 > 2", "\\\"글자\\\"", "7 / 2", "7.0 / 2"};
    for (const auto& v : values) {
        std::string unescaped;
        for (size_t i = 0; i < v.size(); i++) {
            if (v[i] == '\\' && i + 1 < v.size()) {
                unescaped += v[++i];
            } else {
                unescaped += v[i];
            }
        }
        const std::string program = "출력(" + unescaped + ")\n출력(\"{" + v + "}\")\n";
        for (bool vm : {true, false}) {
            auto r     = runSourceFile(program, vm);
            auto split = r.output.find('\n');
            ASSERT_NE(split, std::string::npos) << r.output;
            EXPECT_EQ(r.output.substr(0, split + 1), r.output.substr(split + 1))
                << (vm ? "VM: " : "트리워킹: ") << program;
        }
    }
}

TEST(InterpolationRunTest, LiteralBraceEscapes) {
    const std::string program = "정수 n = 3\n"
                                "출력(\"{{\\\"이름\\\": {n}}}\")\n"
                                "출력(\"\\{\\\"이름\\\": {n}\\}\")\n"
                                "출력(\"{{n}} = {n}\")\n"
                                "출력(\"\\\\{n}\")\n"
                                "출력(\"빈 {} / 짝 없는 {\")\n"
                                "출력(\"닫기 } 하나\")\n"
                                "출력(\"{\" + \"\\\"a\\\": 1}\")\n";
    expectSameOutputOnBoth(program, "{\"이름\": 3}\n"
                                    "{\"이름\": 3}\n"
                                    "{n} = 3\n"
                                    "\\3\n"
                                    "빈 {} / 짝 없는 {\n"
                                    "닫기 } 하나\n"
                                    "{\"a\": 1}\n");
}

TEST(InterpolationRunTest, JsonParseOfEscapedLiteral) {
    expectSameOutputOnBoth("사전 d = JSON_파싱(\"\\{\\\"이름\\\": \\\"철수\\\"\\}\")\n출력(d[\"이름\"])\n", "철수\n");
}

TEST(InterpolationRunTest, NestedStringsAndNestedInterpolation) {
    const std::string program = "정수 x = 7\n"
                                "출력(\"바깥 {\\\"안쪽 {x}\\\" + \\\"!\\\"}\")\n"
                                "출력(\"<{\\\"}\\\" + \\\"{{\\\"}>\")\n"
                                "출력(\"{길이(\\\"가나다\\\")}글자\")\n";
    expectSameOutputOnBoth(program, "바깥 안쪽 7!\n<}{>\n3글자\n");
}

TEST(InterpolationRunTest, EvaluatedLeftToRightEveryTime) {
    const std::string program = "정수 횟수 = 0\n"
                                "함수 다음() -> 정수:\n"
                                "    횟수 += 1\n"
                                "    리턴 횟수\n"
                                "반복 정수 i = 1 부터 3 전까지:\n"
                                "    출력(\"{다음()}-{다음()}\")\n";
    expectSameOutputOnBoth(program, "1-2\n3-4\n");
}

TEST(InterpolationRunTest, LocalsAndUpvaluesInsideFunctions) {
    const std::string program = "문자 접두 = \"전역\"\n"
                                "함수 꾸미기(문자 s, 정수 n) -> 문자:\n"
                                "    정수 두배 = n * 2\n"
                                "    만약 n > 0 라면:\n"
                                "        문자 표시 = \"+\"\n"
                                "        리턴 \"{접두}:{표시}{s}{두배}\"\n"
                                "    리턴 \"{접두}:{s}{두배}\"\n"
                                "출력(꾸미기(\"a\", 2))\n"
                                "출력(꾸미기(\"b\", 0))\n";
    expectSameOutputOnBoth(program, "전역:+a4\n전역:b0\n");
}

TEST(InterpolationRunTest, ConstantFoldedConcatOfBraceFragments) {
    expectSameOutputOnBoth("출력(\"a{\" + \"}b\")\n출력(\"{{\" + \"x\" + \"}}\")\n", "a{}b\n{x}\n");
}

TEST(InterpolationRunTest, UnknownIdentifierIsRuntimeErrorOnBoth) {
    for (bool vm : {true, false}) {
        auto r = runSourceFile("정수 a = 1\n출력(\"값: {없는것}\")\n", vm, TypeCheckMode::Off);
        EXPECT_NE(
            r.output.find("'없는것'을 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요."), std::string::npos)
            << (vm ? "VM: " : "트리워킹: ") << r.output;
    }
}

TEST(InterpolationRunTest, RuntimeErrorInsideInterpolationIsCatchable) {
    const std::string program = "배열 a = [1]\n"
                                "시도:\n"
                                "    출력(\"{a[5]}\")\n"
                                "실패 오류:\n"
                                "    출력(\"잡힘\")\n";
    expectSameOutputOnBoth(program, "잡힘\n");
}

TEST(InterpolationRunTest, QuotesAndLineBreaksTogether) {
    expectSameOutputOnBoth("사전 d = {\"이름\": \"a\"}\n출력(\"{\n  d[\"이름\"]\n}\")\n"
                           "출력(\"{대문자(\"a\")\n}\", \"{합치기([\"a\", \"b\"],\n  \"-\")}\")\n출력(\"끝\")\n",
        "a\nA a-b\n끝\n");
}

// 깨지면: 짝 없는 '{'가 든 문자열이 아래 줄의 코드까지 삼킨다.
TEST(InterpolationRunTest, UnpairedBraceDoesNotReachTheNextString) {
    expectSameOutputOnBoth("문자 값 = \"ㄱ\"\n출력(\"{(\")\n출력(\"가\")\n출력(\")}\")\n"
                           "출력(\"{[\" + 값 + \"]}\")\n출력(\"{[\",\n  \"나\", \"]}\")\n"
                           "출력(\"처음 {(\n둘째\", 값)\n출력(\"){}}\")\n",
        "{(\n가\n)}\n{[ㄱ]}\n{[ 나 ]}\n처음 {(\n둘째 ㄱ\n){}}\n");
}

// 깨지면: 여러 줄로 쓴 글을 중괄호 안에서 이어 붙인 코드가 말없이 다른 글을 찍는다.
TEST(InterpolationRunTest, TextJoinedInsideUnpairedBracesOverSeveralLinesStaysJoined) {
    const std::string head = "문자 값 = \"7\"\n배열 글들 = [\"1\", \"2\"]\n";
    expectSameOutputOnBoth(head + "출력(\"{\n  [\n    \" + 값 + \"\n  ]\n}\")\n", "{\n  [\n    7\n  ]\n}\n");
    expectSameOutputOnBoth(
        head + "출력(\"{\n  [\" + 합치기(글들, \", \") + \"]\n}\")\n", "{\n  [1, 2]\n}\n");
    expectSameOutputOnBoth(head + "사전 표 = {\"가\": \"1\"}\n출력(\"{(\n\" + 표[\"가\"] + \"\n)}\")\n", "{(\n1\n)}\n");
    expectSameOutputOnBoth(head + "출력(\"{[\n\", 값, \"]}\")\n", "{[\n 7 ]}\n");
    expectSameOutputOnBoth(head + "출력(\"{[\n\", 값 + \"]}\")\n", "{[\n 7]}\n");
    expectSameOutputOnBoth(head + "출력(\"{f( \" + 값 + \"\n)}\")\n", "{f( 7\n)}\n");
    expectSameOutputOnBoth(head + "출력(\"{(\n\" + \"가\" + \"\n)}\")\n", "{(\n가\n)}\n");
}

TEST(InterpolationRunTest, SignsInQuotesOverSeveralLinesAreArguments) {
    expectSameOutputOnBoth("배열 글들 = [\"1\", \"2\"]\n출력(\"{\n합치기(글들, \", \")}\", \"{합치기(\n  글들, \" + \"\n)}\")\n"
                           "출력(\"{치환(\"1-2\",\n \"-\", \"+ 0 +\")}\")\n",
        "1, 2 1 + 2\n1+ 0 +2\n");
    expectSameOutputOnBoth("출력(\"{(\n \"+82\" + 되풀이(\"0\",\n 2))}\")\n", "+8200\n");
}

// 깨지면: 조사로 부른 문장의 구분자를 이어 붙인 글로 보고 중괄호를 말없이 그대로 찍는다.
TEST(InterpolationRunTest, SeparatorWithAParticleOverSeveralLinesIsAnArgument) {
    const std::string head = "배열 글들 = [\"1\", \"2\"]\n";
    for (const std::string separator : {", ", ",", " + "}) {
        expectSameOutputOnBoth(head + "출력(\"{\n    (글들을 \"" + separator + "\"로 합치기)\n}\")\n", "1" + separator + "2\n");
    }
    expectSameOutputOnBoth(head + "출력(\"{(\", \"로\n    글들을 합치기)}\")\n", "1, 2\n");
    expectSameOutputOnBoth("출력(\"{(\n\" + \"가\" + \"\n)}\")\n", "{(\n가\n)}\n");
}

namespace {
    const std::string kQuoteAdvice =
        "보간 안에서 따옴표를 쓰려면 식을 괄호로 묶습니다. (예: \"{(명단에 \"영희\"가 포함)}\")";
}

TEST(InterpolationQuoteTest, SyntaxErrorsExplainTheParentheses) {
    const std::string head = "배열 명단 = [\"영희\"]\n문자 이름 = \"홍\"\n";
    for (const std::string line :
        {"출력(\"{명단에 \"영희\"가 포함}\")", "\"{이름 == \"홍\"}\"을 출력", "\"오래: {명단을 \", \"로 합치기}\"를 출력",
            "출력(\"{명단을 \" \"로 합치기}\")", "출력(\"{명단을 \"\"로 합치기}\")"}) {
        for (const bool vm : {true, false}) {
            const auto run = runSourceFile(head + line + "\n", vm, TypeCheckMode::Off);
            EXPECT_NE(run.output.find(kQuoteAdvice), std::string::npos) << line << "\n" << run.output;
        }
    }
    expectSameOutputOnBoth(head + "출력(\"{(명단에 \"영희\"가 포함)}\")\n", "참\n");
}

TEST(InterpolationQuoteTest, OtherSyntaxErrorsStayAsTheyAre) {
    for (const std::string line : {"만약 이름 == \"{\":", "출력(\"{이름}\"가)", "출력(\"{{이름\"가)", "출력(\"{이름: \" 3)",
             "문자 글 = \"가\"나", "문자 글 = 3 + \"{이름: \" +"}) {
        const auto run = runSourceFile("문자 이름 = \"홍\"\n" + line + "\n", true, TypeCheckMode::Off);
        EXPECT_NE(run.output.find("에러"), std::string::npos) << line << "\n" << run.output;
        EXPECT_EQ(run.output.find("괄호로 묶"), std::string::npos) << line << "\n" << run.output;
    }
}

// ───────────────────────────── 타입 검사기 ─────────────────────────────

TEST(InterpolationTypeCheckTest, NoFalseWarningsForTypicalUse) {
    auto result = typeCheck("정수 단 = 3\n"
                            "배열 숫자들 = [1, 2]\n"
                            "사전 학생 = {\"이름\": \"철수\"}\n"
                            "문자 a = \"{단 * 2}단 {숫자들[0]} {학생[\\\"이름\\\"]} {길이(숫자들)} {{리터럴}}\"\n"
                            "문자 b = \"{a}\" + \"!\"\n");
    EXPECT_TRUE(result.diagnostics.empty()) << result.diagnostics[0].message;
}

TEST(InterpolationTypeCheckTest, InterpolatedStringIsString) {
    auto result = typeCheck("정수 n = \"{1 + 2}\"\n");
    ASSERT_FALSE(result.diagnostics.empty());
}

TEST(InterpolationTypeCheckTest, UnknownIdentifierInsideInterpolationIsReported) {
    auto result = typeCheck("정수 a = 1\n문자 s = \"{a} {없는것}\"\n");
    ASSERT_EQ(result.diagnostics.size(), 1u);
    EXPECT_EQ(result.diagnostics[0].code, "TC006");
    EXPECT_EQ(result.diagnostics[0].line, 2);
}

// 깨지면: 오류 없이 '목록: {a를  로 합치기}'라는 글이 나온다.
TEST(InterpolationTypeCheckTest, SentenceCutByQuotesIsReported) {
    const std::string head = "배열 a = [\"x\"]\n문자 이름 = \"홍\"\n함수 꾸미기(배열 것 을, 문자 틀 로) -> 문자:\n    리턴 틀\n";
    for (const std::string line : {"출력(\"목록: {a를 \", \"로 합치기}\")", "출력(\"목록: {a를 \" + \"로 합치기}\")",
             "출력(1, \"{이름} {a를 \", \"로 합치기} {이름}\")", "출력(\"{a를 \" + \"로 꾸미기}\" + \"!\")",
             "출력(\"목록: \" + \"{a를 \" + \"로 합치기}\")", "문자 글 = \"{이름이 \" + \"로 시작확인}\""}) {
        const auto result = typeCheck(head + line + "\n");
        ASSERT_EQ(result.diagnostics.size(), 1u) << line;
        EXPECT_EQ(result.diagnostics[0].code, "TC704");
        EXPECT_EQ(result.diagnostics[0].line, 5);
        EXPECT_EQ(result.diagnostics[0].message, kQuoteAdvice);
    }
}

TEST(InterpolationTypeCheckTest, JoiningBracesByHandIsNotReported) {
    expectSameOutputOnBoth("문자 이름 = \"홍\"\n출력(\"{\\\"이름\\\": \\\"\" + 이름 + \"\\\"}\")\n출력(\"{ \" + 이름 + \" }\")\n"
                           "출력(\"{이름: \" + 이름 + \"}\")\n출력(\"{이름: \", \"}\")\n출력(\"{이름을 \", \"로 바꿈}\")\n"
                           "출력(\"{나는 \" + \"로 합치기}\")\n출력(\"{이름을 \", 이름, \"로 합치기}\")\n",
        "{\"이름\": \"홍\"}\n{ 홍 }\n{이름: 홍}\n{이름:  }\n{이름을  로 바꿈}\n{나는 로 합치기}\n{이름을  홍 로 합치기}\n");
}

// ───────────────────────────── LSP ─────────────────────────────

TEST(InterpolationLspTest, ParseErrorInsideInterpolationIsPublishedAtString) {
    std::ostringstream out;
    lsp::Dispatcher d;
    lsp::Server server{out};
    server.bind(d);
    d.handle({{"jsonrpc", "2.0"}, {"method", "textDocument/didOpen"},
                 {"params", {{"textDocument", {{"uri", "file:///s.hik"}, {"languageId", "hongik"}, {"version", 1},
                                                  {"text", "정수 a = 1\n출력(\"{a +}\")\n"}}}}}},
        out);
    std::istringstream in(out.str());
    auto body = lsp::readMessage(in);
    ASSERT_TRUE(body.has_value());
    auto msg   = nlohmann::json::parse(*body);
    auto diags = msg["params"]["diagnostics"];
    ASSERT_FALSE(diags.empty());
    EXPECT_EQ(diags[0]["severity"], 1);
    EXPECT_EQ(diags[0]["range"]["start"]["line"], 1);
    EXPECT_EQ(diags[0]["range"]["start"]["character"], 3);
    EXPECT_NE(diags[0]["message"].get<std::string>().find("문자열 보간"), std::string::npos);
}
