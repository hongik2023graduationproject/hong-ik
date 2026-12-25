#include "syntax/particles.h"

#include "common/josa.h"
#include "common/similar_name.h"
#include "common/utf8.h"
#include "syntax/keywords.h"
#include "syntax/lexer.h"
#include "syntax/parse_error.h"
#include <algorithm>
#include <array>
#include <optional>

using namespace std;

namespace {

    // 붙은 조사는 긴 것부터 맞춰 본다: '철수에게'는 '철수에 + 게'가 아니다.
    constexpr array<const char*, 12> kParticles = {
        "에게", "에서", "으로", "을", "를", "로", "와", "과", "에", "의", "이", "가"};

    bool isBracketOrSign(TokenType type) {
        return type == TokenType::LPAREN || type == TokenType::LBRACKET || type == TokenType::MINUS;
    }

    bool startsValue(TokenType type) {
        switch (type) {
        case TokenType::IDENTIFIER:
        case TokenType::INTEGER:
        case TokenType::FLOAT:
        case TokenType::STRING:
        case TokenType::TRUE:
        case TokenType::FALSE:
        case TokenType::없음:
        case TokenType::자기:
        case TokenType::함수:
        case TokenType::LBRACE:
            return true;
        default:
            return false;
        }
    }

    bool endsValue(TokenType type) {
        return type == TokenType::RPAREN || type == TokenType::RBRACKET || type == TokenType::RBRACE
            || (startsValue(type) && type != TokenType::함수 && type != TokenType::LBRACE);
    }

    bool isLayout(TokenType type) {
        return type == TokenType::NEW_LINE || type == TokenType::START_BLOCK || type == TokenType::END_BLOCK;
    }

    bool isType(TokenType type) {
        return type == TokenType::정수 || type == TokenType::실수 || type == TokenType::문자 || type == TokenType::논리
            || type == TokenType::배열 || type == TokenType::사전 || type == TokenType::함수;
    }

    bool isParticleText(const string& text) {
        return ranges::find(kParticles, text) != kParticles.end();
    }

    // '높이', '평가'처럼 이 글자로 끝나는 이름이 많아 앞말이 선언된 이름일 때만 뗀다.
    bool needsDeclaredStem(const string& particle) {
        return particle == "이" || particle == "가";
    }

    // 앞말의 받침에 맞는 꼴인지. 한글로 끝나지 않는 앞말(x, 3)은 어느 꼴이든 받는다.
    bool fits(const string& stem, const string& particle) {
        const auto agrees = [&](const char* withFinal, const char* withoutFinal) {
            const string expected = josa(stem, withFinal, withoutFinal);
            return expected == particle || expected.ends_with(")");
        };
        if (particle == "을" || particle == "를") {
            return agrees("을", "를");
        }
        if (particle == "과" || particle == "와") {
            return agrees("과", "와");
        }
        if (particle == "이라면") {
            return agrees("이라면", "라면");
        }
        if (particle == "으로" || particle == "로") {
            const auto jamo          = similar_name::toJamo(utf8::toCodePoints(stem).back());
            const bool endsWithRieul = jamo.size() == 3 && jamo.back() == 0x11AF;
            return endsWithRieul ? particle == "로" : agrees("으로", "로");
        }
        return true;
    }

    shared_ptr<Token> wordToken(const Token& source, const string& text, long long column, long long endColumn) {
        const auto keyword = keywords().find(text);
        const auto type    = keyword == keywords().end() ? TokenType::IDENTIFIER : keyword->second;
        return make_shared<Token>(Token{type, text, source.line, column, endColumn});
    }

    // 낱말을 앞말과 뒷말로 나눈다
    pair<shared_ptr<Token>, shared_ptr<Token>> split(const Token& word, const string& ending, TokenType endingType) {
        const long long middle = word.endColumn - static_cast<long long>(utf8::toCodePoints(ending).size());
        auto stem = wordToken(word, word.text.substr(0, word.text.size() - ending.size()), word.column, middle);
        auto tail = make_shared<Token>(Token{endingType, ending, word.line, middle, word.endColumn});
        return {std::move(stem), std::move(tail)};
    }

    // ── 문법 낱말 떼기 ──────────────────────────────────────────────────────────────────────

    class ClauseReader {
    public:
        ClauseReader(TokenList& tokens, const KnownNames& names) : tokens(tokens), names(names) {}

        void readAll() {
            for (size_t i = 0; i < tokens.size();) {
                while (i < tokens.size() && isLayout(tokens[i]->type)) {
                    i++;
                }
                readLine(i);
                while (i < tokens.size() && tokens[i]->type != TokenType::NEW_LINE) {
                    i++;
                }
            }
        }

    private:
        TokenList& tokens;
        const KnownNames& names;

        bool is(size_t i, TokenType type) const {
            return i < tokens.size() && tokens[i]->type == type;
        }

        void readLine(size_t first) {
            if (is(first, TokenType::아니면)) {
                first++;
            }
            if (is(first, TokenType::만약)) {
                detach("라면", first + 1);
            } else if (is(first, TokenType::각각)) {
                detach("에서", first + 3);
            } else if (is(first, TokenType::반복)) {
                if (first + 1 < tokens.size() && isType(tokens[first + 1]->type)) {
                    detach("씩", detach("까지", detach("부터", first + 3)));
                } else {
                    detach("동안", first + 1);
                }
            }
        }

        // from부터 줄 끝까지에서 문법 낱말을 찾는다. 따로 쓴 낱말이 없을 때만 이름 끝에 붙은 것을 뗀다.
        // 그 낱말 바로 뒤의 위치를 돌려준다.
        size_t detach(const string& word, size_t from) {
            const bool endsHeader = word != "부터" && word != "까지";
            optional<size_t> attached;
            int depth = 0;
            for (size_t i = from; i + 1 < tokens.size() && tokens[i]->type != TokenType::NEW_LINE; i++) {
                const Token& token = *tokens[i];
                const auto next    = tokens[i + 1]->type;
                if (token.type == TokenType::LPAREN || token.type == TokenType::LBRACKET
                    || token.type == TokenType::LBRACE) {
                    depth++;
                } else if (token.type == TokenType::RPAREN || token.type == TokenType::RBRACKET
                           || token.type == TokenType::RBRACE) {
                    depth--;
                }
                const bool inPlace = depth == 0 && (next == TokenType::COLON || (!endsHeader && startsValue(next)));
                if (token.text == word && token.type != TokenType::STRING && (inPlace || !endsHeader)) {
                    return i + 1;
                }
                if (!attached && inPlace && token.type == TokenType::IDENTIFIER && token.text.ends_with(word)) {
                    attached = i;
                }
            }
            return attached ? detachAt(*attached, word) : from;
        }

        size_t detachAt(size_t position, const string& word) {
            const Token& token  = *tokens[position];
            const auto keyword  = keywords().find(word);
            const auto type     = keyword == keywords().end() ? TokenType::IDENTIFIER : keyword->second;
            const string ending = endingOf(token.text, word);
            if (ending == token.text) { // 19 이라면
                tokens[position] = make_shared<Token>(Token{type, word, token.line, token.column, token.endColumn});
                return position + 1;
            }
            auto [stem, tail] = split(token, ending, type);
            tail->text        = word;
            tokens[position]  = std::move(stem);
            tokens.insert(tokens.begin() + static_cast<ptrdiff_t>(position) + 1, std::move(tail));
            return position + 2;
        }

        // '회원이라면'은 '회원 + 이라면', '높이라면'은 높이를 선언했으면 '높이 + 라면'이다.
        string endingOf(const string& text, const string& word) const {
            if (word != "라면" || !text.ends_with("이라면")) {
                return word;
            }
            const string stem = text.substr(0, text.size() - string("이라면").size());
            const bool named  = names.declared.contains(stem + "이");
            return !named && (stem.empty() || fits(stem, "이라면")) ? "이라면" : word;
        }
    };

    // ── 조사 떼기 ───────────────────────────────────────────────────────────────────────────

    class ParticleReader {
    public:
        ParticleReader(const TokenList& tokens, const KnownNames& names)
            : tokens(tokens), names(names), declares(tokens.size()) {}

        TokenList read() {
            TokenList result;
            result.reserve(tokens.size());
            for (size_t i = 0; i < tokens.size(); i++) {
                trackPosition(i);
                if (declares[i] || i + 1 >= tokens.size()) {
                    result.push_back(tokens[i]);
                } else if (isStandalone(i)) {
                    auto particle  = make_shared<Token>(*tokens[i]);
                    particle->type = typeOf(particle->text);
                    result.push_back(std::move(particle));
                } else if (const string ending = attachedParticle(i); !ending.empty()) {
                    auto [stem, particle] = split(*tokens[i], ending, typeOf(ending));
                    result.push_back(std::move(stem));
                    result.push_back(std::move(particle));
                } else {
                    result.push_back(tokens[i]);
                }
            }
            return result;
        }

    private:
        const TokenList& tokens;
        const KnownNames& names;
        vector<bool> declares; // '타입 이름'이 나란히 오는 선언이라 떼지 않는 자리
        int blockDepth = 0;
        vector<int> classBodies; // 열려 있는 클래스 본문의 들여쓰기 깊이

        static TokenType typeOf(const string& particle) {
            return particle == "의" ? TokenType::의 : TokenType::조사;
        }

        TokenType at(size_t i) const {
            return i < tokens.size() ? tokens[i]->type : TokenType::END_OF_FILE;
        }

        void trackPosition(size_t i) {
            const auto type = tokens[i]->type;
            if (type == TokenType::START_BLOCK) {
                blockDepth++;
            } else if (type == TokenType::END_BLOCK) {
                blockDepth--;
                while (!classBodies.empty() && classBodies.back() > blockDepth) {
                    classBodies.pop_back();
                }
            }
            if (!isLayout(type) && (i == 0 || isLayout(tokens[i - 1]->type))) {
                startLine(i);
            } else if (type == TokenType::함수 && at(i + 1) == TokenType::LPAREN) {
                skipParameters(i + 1);
            }
        }

        void startLine(size_t i) {
            const bool inClassBody = !classBodies.empty() && classBodies.back() == blockDepth;
            const auto type        = tokens[i]->type;
            if (type == TokenType::클래스) {
                classBodies.push_back(blockDepth + 1);
            }
            if (type == TokenType::함수 && at(i + 1) == TokenType::IDENTIFIER) {
                declare(i, i + 2);
                skipParameters(i + 2);
            } else if (type == TokenType::생성) {
                skipParameters(i + 1);
            } else if (type == TokenType::함수 && at(i + 1) == TokenType::LPAREN) {
                skipParameters(i + 1);
            } else if (type == TokenType::각각) {
                declare(i, i + 3);
            } else if (inClassBody
                       || (!isPossessive(*tokens[i]) && at(i + 1) == TokenType::IDENTIFIER
                           && (at(i + 2) == TokenType::ASSIGN || at(i + 2) == TokenType::COMMA))) {
                declare(i, i + 2);
            }
        }

        // '철수의 잔액 = 3'은 '회의 안건 = …'과 모양이 같다. 철수가 선언된 이름일 때만 대입으로 본다.
        bool isPossessive(const Token& token) const {
            const string ending = "의";
            if (names.declared.contains(token.text) || !token.text.ends_with(ending)) {
                return false;
            }
            return isKnown(token.text.substr(0, token.text.size() - ending.size()));
        }

        bool isKnown(const string& stem) const {
            return names.declared.contains(stem) || keywords().contains(stem) || names.functions.contains(stem)
                || particles::exampleCalls().contains(stem);
        }

        void declare(size_t from, size_t to) {
            for (size_t i = from; i < min(to, tokens.size()); i++) {
                declares[i] = true;
            }
        }

        // 괄호 안에서 '타입 이름 조사' 자리만 선언이다. '=' 뒤의 기본값은 일반 식이다.
        void skipParameters(size_t open) {
            int depth      = 0;
            bool inDefault = false;
            for (size_t i = open; i < tokens.size() && tokens[i]->type != TokenType::NEW_LINE; i++) {
                const auto type = tokens[i]->type;
                if (type == TokenType::LPAREN || type == TokenType::LBRACKET || type == TokenType::LBRACE) {
                    depth++;
                } else if (type == TokenType::RPAREN || type == TokenType::RBRACKET || type == TokenType::RBRACE) {
                    depth--;
                }
                if (depth == 1 && (type == TokenType::ASSIGN || type == TokenType::COMMA)) {
                    inDefault = type == TokenType::ASSIGN;
                }
                declares[i] = !inDefault;
                if (depth == 0) {
                    break;
                }
            }
        }

        // "영희"를, 3을, (…)을
        bool isStandalone(size_t i) const {
            const Token& token = *tokens[i];
            const bool isWord  = token.type == TokenType::IDENTIFIER || token.type == TokenType::에서;
            const auto next    = at(i + 1);
            // 이름 뒤에서는 '가'라는 변수일 수도 있지만, 리터럴이나 괄호 뒤에는 이름이 올 수 없다.
            const bool isName =
                i > 0 && tokens[i - 1]->type == TokenType::IDENTIFIER && names.declared.contains(token.text);
            return isWord && isParticleText(token.text) && i > 0 && endsValue(tokens[i - 1]->type)
                && (startsValue(next) || isBracketOrSign(next)) && !isName;
        }

        // 이름 끝에 붙은 조사. 뗄 수 없으면 빈 문자열
        string attachedParticle(size_t i) const {
            const Token& token = *tokens[i];
            const Token& next  = *tokens[i + 1];
            if (token.type != TokenType::IDENTIFIER || names.declared.contains(token.text)) {
                return "";
            }
            // '명단에 [1]'과 '명단에[1]'처럼 괄호와 부호는 띄어 쓴 것만 새 값의 시작으로 본다.
            const bool opensValue = isBracketOrSign(next.type) && next.column > token.endColumn;
            if (!startsValue(next.type) && !opensValue) {
                return "";
            }
            for (const string particle : kParticles) {
                if (!token.text.ends_with(particle) || token.text == particle) {
                    continue;
                }
                const string stem = token.text.substr(0, token.text.size() - particle.size());
                const bool known  = isKnown(stem);
                if (known || (!opensValue && !needsDeclaredStem(particle) && fits(stem, particle))) {
                    return particle;
                }
            }
            return "";
        }
    };

} // namespace

// 내장 함수가 받는 조사. 매개변수 순서는 src/runtime/builtins와 같다. 인자가 하나인 함수는 적지 않아도 '을'을 받는다.
KnownNames::KnownNames()
    : declared{"길이", "되풀이"}, // '이'로 끝나 '길이라면'을 '길 + 이라면'으로 읽을 수 있는 내장 함수
      functions{
          {"추가", {"에", "을"}},
          {"설정", {"에", "을", "로"}},
          {"삭제", {"에서", "을"}},
          {"찾기", {"에서", "을"}},
          {"포함", {"에", "이"}},
          {"시작확인", {"이", "로"}},
          {"끝확인", {"이", "로"}},
          {"정렬", {"을", "로"}},
          {"합치기", {"을", "로"}},
          {"분리", {"을", "로"}},
          {"치환", {"에서", "을", "로"}},
          {"파일쓰기", {"에", "을"}},
          {"매핑", {"을", "로"}},
          {"걸러내기", {"을", "로"}},
      },
      logicalSentences{"포함", "시작확인", "끝확인"} {}

void KnownNames::collect(const TokenList& tokens, const SourceReader& readImport) {
    unreadImports.clear();
    if (readImport) {
        unordered_set<string> seen;
        collectImports(tokens, readImport, seen);
    }
    collectDeclared(tokens); // 같은 이름이면 이 파일의 선언이 이긴다
}

void KnownNames::collectImports(const TokenList& tokens, const SourceReader& readImport, unordered_set<string>& seen) {
    for (size_t i = 0; i + 1 < tokens.size(); i++) {
        const string& path = tokens[i + 1]->text;
        if (tokens[i]->type != TokenType::가져오기 || tokens[i + 1]->type != TokenType::STRING
            || !seen.insert(path).second) {
            continue;
        }
        const auto source = readImport(path);
        if (!source) {
            unreadImports.push_back(path);
            continue;
        }
        try {
            const auto imported = Lexer().Tokenize(utf8::toCodePoints(*source + "\n"));
            collectImports(imported, readImport, seen);
            collectDeclared(imported);
        } catch (const ParseError&) {
            // 가져온 파일의 문법 오류는 그 파일을 실행할 때 줄 번호와 함께 알린다.
        }
    }
}

void KnownNames::collectDeclared(const TokenList& tokens) {
    const auto at = [&](size_t i) { return i < tokens.size() ? tokens[i]->type : TokenType::END_OF_FILE; };
    int depth     = 0;
    vector<int> classBodies;
    for (size_t i = 0; i < tokens.size(); i++) {
        const auto type = tokens[i]->type;
        if (type == TokenType::START_BLOCK) {
            depth++;
        } else if (type == TokenType::END_BLOCK) {
            depth--;
            while (!classBodies.empty() && classBodies.back() > depth) {
                classBodies.pop_back();
            }
        } else if (type == TokenType::클래스) {
            classBodies.push_back(depth + 1);
        }
        if (type != TokenType::IDENTIFIER || i == 0) {
            continue;
        }

        const string& name      = tokens[i]->text;
        const auto previous     = at(i - 1);
        const auto next         = at(i + 1);
        const bool typed        = isType(previous) || previous == TokenType::QUESTION || previous == TokenType::클래스
                               || previous == TokenType::실패;
        const bool typedByClass = previous == TokenType::IDENTIFIER
                               && (next == TokenType::ASSIGN || next == TokenType::COMMA || next == TokenType::RPAREN);
        if (typed || (typedByClass && !isParticleText(name))) { // (고양이 대상 을,)의 '을'은 이름이 아니다
            declared.insert(name);
        }

        const bool isMethod = !classBodies.empty() && classBodies.back() == depth && previous == TokenType::함수
                           && next == TokenType::LPAREN;
        if (typed && !isMethod) {
            logicalSentences.erase(name);
        }
        if (isMethod) {
            methods[name] = at(i + 2) != TokenType::RPAREN;
        }
        if (previous != TokenType::함수 || next != TokenType::LPAREN || isMethod) {
            continue;
        }
        // 함수 보내기(문자 내용 을, 문자 사람 에게)
        vector<string> taken;
        int nesting     = 0;
        bool hasDefault = false;
        for (size_t j = i + 1; j < tokens.size() && at(j) != TokenType::NEW_LINE; j++) {
            const auto part = at(j);
            nesting += part == TokenType::LPAREN || part == TokenType::LBRACKET || part == TokenType::LBRACE ? 1 : 0;
            nesting -= part == TokenType::RPAREN || part == TokenType::RBRACKET || part == TokenType::RBRACE ? 1 : 0;
            if (nesting == 0) {
                break;
            }
            if (nesting != 1) {
                continue;
            }
            const bool startsParameter =
                (part == TokenType::LPAREN || part == TokenType::COMMA) && at(j + 1) != TokenType::RPAREN;
            if (startsParameter) {
                taken.emplace_back();
                hasDefault = false;
            } else if (part == TokenType::ASSIGN) {
                hasDefault = true;
            } else if (!hasDefault && !taken.empty() && at(j - 1) == TokenType::IDENTIFIER
                       && isParticleText(tokens[j]->text) && at(j + 1) != TokenType::IDENTIFIER
                       && (at(j - 2) != TokenType::LPAREN && at(j - 2) != TokenType::COMMA)) {
                taken.back() = particles::canonical(tokens[j]->text);
            }
        }
        functions[name] = std::move(taken);
    }
}

namespace particles {

    string canonical(const string& text) {
        if (text == "를") {
            return "을";
        }
        if (text == "으로") {
            return "로";
        }
        if (text == "가") {
            return "이";
        }
        if (text == "과") {
            return "와";
        }
        return isParticleText(text) ? text : "";
    }

    bool endsWithParticle(const string& word) {
        return !isParticleText(word)
            && ranges::any_of(kParticles, [&](const char* particle) { return word.ends_with(particle); });
    }

    string describe(const string& canonicalParticle) {
        if (canonicalParticle == "을") {
            return "을/를";
        }
        if (canonicalParticle == "이") {
            return "이/가";
        }
        if (canonicalParticle == "로") {
            return "로/으로";
        }
        if (canonicalParticle == "와") {
            return "와/과";
        }
        return canonicalParticle;
    }

    const unordered_map<string, string>& exampleCalls() {
        static const unordered_map<string, string> kCalls = {
            {"길이", "길이([1, 2, 3])"},
            {"출력", "출력(\"안녕\", 3)"},
            {"타입", "타입(3)"},
            {"정수변환", "정수변환(\"3\")"},
            {"실수변환", "실수변환(\"3.5\")"},
            {"문자변환", "문자변환(3)"},
            {"입력", "입력(\"이름: \")"},
            {"오류내기", "오류내기(\"값이 없습니다\")"},
            {"키목록", "키목록({\"가\": 1})"},
            {"값목록", "값목록({\"가\": 1})"},
            {"파일읽기", "파일읽기(\"자료.txt\")"},
            {"절대값", "절대값(-3)"},
            {"제곱근", "제곱근(16)"},
            {"합계", "합계([1, 2, 3])"},
            {"최대", "최대(3, 5)"},
            {"최소", "최소(3, 5)"},
            {"난수", "난수(1, 10)"},
            {"현재시각", "현재시각()"},
            {"사인", "사인(0.5)"},
            {"코사인", "코사인(0.5)"},
            {"탄젠트", "탄젠트(0.5)"},
            {"로그", "로그(100)"},
            {"자연로그", "자연로그(10)"},
            {"거듭제곱", "거듭제곱(2, 10)"},
            {"파이", "파이()"},
            {"자연상수", "자연상수()"},
            {"자연수e", "자연수e()"},
            {"반올림", "반올림(3.14159, 2)"},
            {"올림", "올림(3.2)"},
            {"내림", "내림(3.7)"},
            {"대문자", "대문자(\"abc\")"},
            {"소문자", "소문자(\"ABC\")"},
            {"자르기", "자르기(\" 안녕 \")"},
            {"되풀이", "되풀이(\"=\", 10)"},
            {"채우기", "채우기(\"사과\", 5, \".\")"},
            {"앞채우기", "앞채우기(\"7\", 3, \"0\")"},
            {"부분문자", "부분문자(\"안녕하세요\", 0, 2)"},
            {"뒤집기", "뒤집기([1, 2, 3])"},
            {"조각", "조각([1, 2, 3, 4], 1, 3)"},
            {"범위", "범위(1, 10)"},
            {"줄이기", "줄이기([1, 2, 3], 함수(정수 a, 정수 b) a + b, 0)"},
            {"JSON_파싱", "JSON_파싱(\"[1, 2]\")"},
            {"JSON_직렬화", "JSON_직렬화([1, 2])"},
        };
        return kCalls;
    }

    TokenList separate(const TokenList& tokens, const KnownNames& names) {
        TokenList words = tokens;
        ClauseReader(words, names).readAll();
        return ParticleReader(words, names).read();
    }

} // namespace particles
