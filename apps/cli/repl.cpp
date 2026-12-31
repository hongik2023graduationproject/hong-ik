#include "cli/repl.h"

#include "syntax/lexer.h"
#include "syntax/token.h"
#include "common/utf8.h"
#include "runtime/import_reader.h"
#include "runtime/runtime_exception.h"
#include "syntax/source.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>

using namespace std;

namespace {

// 타입 진단 출력 (spec 4). strict일 때만 'type-error' 표기.
void printTypeDiagnostics(const vector<TypeDiagnostic>& diagnostics, bool strict) {
    for (const auto& d : diagnostics) {
        cerr << (strict ? "type-error" : "type-warning") << "[" << d.code << "]"
             << " [줄 " << d.line << "] " << d.message << endl;
    }
}

} // namespace

Repl::Repl(bool useVM, TypeCheckMode typeCheckMode) : useVM(useVM), typeCheckMode(typeCheckMode) {
    lexer     = make_unique<Lexer>();
    parser    = make_unique<Parser>(importReader());
    if (!useVM) {
        evaluator = make_unique<Evaluator>();
    }
    if (typeCheckMode != TypeCheckMode::Off) {
        typeChecker = make_unique<TypeChecker>();
    }
}

void Repl::Run() {
    cout << "한국어 프로그래밍 언어 프로젝트 홍익" << endl;
    cout << "제작: ezeun, jh-lee-kor, tolelom" << endl;
    if (useVM) {
        cout << "[VM 모드]" << endl;
    }
    if (typeCheckMode == TypeCheckMode::Strict) {
        // REPL은 항상 warn으로 동작 (spec D4)
        cout << "[알림] REPL에서는 strict 모드가 warn으로 동작합니다." << endl;
        typeCheckMode = TypeCheckMode::Warn;
    }
    if (typeCheckMode != TypeCheckMode::Off) {
        typeChecker = make_unique<TypeChecker>(TypeChecker::Input::Repl);
    }

    vector<shared_ptr<Token>> tokens;
    int indent = 0;
    bool afterPick = false;
    // 입력이 바뀌어도 전역 변수와 클로저가 이어지도록 VM 하나를 계속 쓴다.
    VM vm;
    Compiler compiler;

    bool reachedEof = false;
    while (!reachedEof) {
        try {
            if (indent == 0 && !afterPick) {
                cout << ">>> ";
            } else {
                cout << "    ";
            }

            string code;
            if (!getline(cin, code)) {
                // EOF(Ctrl+D, 파이프 입력 끝): 쌓인 여러 줄 입력이 있으면 빈 줄처럼 마무리해 실행하고 종료한다.
                reachedEof = true;
                cout << endl;
                if (tokens.empty()) {
                    return;
                }
                code.clear();
            }

            if (code == EXIT_COMMAND) {
                return;
            }
            code += "\n";

            vector<string> utf8_strings        = utf8::toCodePoints(code);
            vector<shared_ptr<Token>> new_tokens = lexer->Tokenize(utf8_strings);
            tokens.insert(tokens.end(), new_tokens.begin(), new_tokens.end());

            // '것만 골라' 뒤의 들여쓰기는 실제로 들어왔을 때만 센다.
            if (afterPick) {
                if (new_tokens.empty() || new_tokens.front()->type != TokenType::START_BLOCK
                    || (new_tokens.size() > 1 && new_tokens[1]->type == TokenType::START_BLOCK)) {
                    throw RuntimeException("'골라' 뒤의 호출은 한 단계 들여씁니다.");
                }
                ++indent;
            }
            const auto endsWithWord = [&](size_t offset, const string& text) {
                return new_tokens.size() >= offset
                    && new_tokens[new_tokens.size() - offset]->type == TokenType::IDENTIFIER
                    && new_tokens[new_tokens.size() - offset]->text == text;
            };
            afterPick = endsWithWord(3, "것만") && endsWithWord(2, "골라");
            if (tokens.size() >= 2 && (tokens[tokens.size() - 2]->type == TokenType::COLON)) {
                indent += 1;
            }
            for (auto& token : new_tokens) {
                if (token->type == TokenType::END_BLOCK) {
                    indent -= 1;
                }
            }

            if (indent != 0 || afterPick) {
                continue;
            }

            auto program = parser->Parsing(tokens);
            if (!parser->getErrors().empty()) {
                throw RuntimeException(parser->getErrors().front());
            }

            if (typeCheckMode != TypeCheckMode::Off) {
                // 단일 인스턴스 누적 check — 이전 입력의 글로벌/클래스 타입이 보임
                auto result = typeChecker->check(program);
                printTypeDiagnostics(result.diagnostics, false);
            }

            if (useVM) {
                auto bytecode = compiler.Compile(program);
                auto object = vm.Execute(bytecode);
                if (object != nullptr && !dynamic_cast<Null*>(object.get())) {
                    cout << object->ToString() << endl;
                }
            } else {
                auto object = evaluator->Evaluate(program);
                if (object != nullptr) {
                    cout << object->ToString() << endl;
                }
            }

            tokens.clear();
        } catch (const exception& e) {
            cout << "Error: " << e.what() << endl;
            tokens.clear();
            lexer  = make_unique<Lexer>(); // 블록 안에서 끊긴 들여쓰기 상태를 버린다
            indent = 0;
            afterPick = false;
        }
    }
}

static string withSourceLine(const string& message, long long line, const string& sourceLine) {
    string formatted = "[" + to_string(line) + "행] 에러: " + message;
    if (!sourceLine.empty()) {
        formatted += "\n  " + sourceLine;
    }
    return formatted;
}

int Repl::FileMode(const string& filename) {
    std::ifstream file(filename);
    if (!file.is_open() || std::filesystem::is_directory(filename)) {
        std::cout << "Error: cannot open file: " << filename << std::endl;
        return 1;
    }

    // 파일 전체를 한 번에 토크나이즈/파싱한다.
    // (Tokenize는 호출마다 line을 리셋하는 REPL 지향 동작이라, 줄 단위 호출은
    //  톱레벨 문장의 줄 번호를 전부 1로 만든다 — 진단/에러 줄 번호 보존 목적)
    string code;
    vector<string> sourceLines;
    string fileLine;
    while (getline(file, fileLine)) {
        sourceLines.push_back(fileLine);
        code += fileLine;
        code += "\n";
    }
    auto parsed = parseSource(code, importReader());
    if (parsed.tokens.empty() && parsed.errors.empty()) {
        return 0;
    }

    try {
        if (!parsed.errors.empty()) {
            throw RuntimeException(parsed.errors.front());
        }
        auto program = parsed.program;
        if (typeCheckMode != TypeCheckMode::Off) {
            auto result = typeChecker->check(program);
            printTypeDiagnostics(result.diagnostics, typeCheckMode == TypeCheckMode::Strict);
            if (typeCheckMode == TypeCheckMode::Strict && !result.diagnostics.empty()) {
                return 1;
            }
        }
        // 실행 단계만 백엔드별로 다르다.
        shared_ptr<Object> object;
        if (useVM) {
            Compiler compiler;
            auto bytecode = compiler.Compile(program);
            VM vm;
            object = vm.Execute(bytecode);
        } else {
            object = evaluator->Evaluate(program);
        }
        // 마지막 문장이 식일 때만 값을 보여 준다. 내장 함수 호출이 남긴 Null은 뺀다.
        const bool endsWithExpression =
            !program->statements.empty() && dynamic_cast<ExpressionStatement*>(program->statements.back().get());
        if (endsWithExpression && object != nullptr && !dynamic_cast<Null*>(object.get())) {
            cout << object->ToString() << endl;
        }
    } catch (const RuntimeException& e) {
        string msg = e.what();
        // 줄 번호 추출 시도: "[줄 N] ..." 형식
        long long errorLine = 0;
        std::regex lineRegex("^\\[줄 ([0-9]+)\\]");
        std::smatch match;
        if (std::regex_search(msg, match, lineRegex)) {
            errorLine = std::stoll(match[1].str());
        }
        if (errorLine > 0 && errorLine <= static_cast<long long>(sourceLines.size())) {
            // 줄 번호는 앞머리에 있으니 본문에서는 뺀다.
            const string body = std::regex_replace(msg, std::regex("^\\[줄 [0-9]+\\] "), "");
            cout << withSourceLine(body, errorLine, sourceLines[errorLine - 1]) << endl;
        } else {
            cout << "Error: " << msg << endl;
        }
        return 1;
    } catch (const exception& e) {
        cout << "Error: " << e.what() << endl;
        return 1;
    }
    return 0;
}
