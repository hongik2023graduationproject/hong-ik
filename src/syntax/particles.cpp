#include "syntax/particles.h"
#include "syntax/conjugation.h"

#include "common/josa.h"
#include "common/similar_name.h"
#include "common/utf8.h"
#include "syntax/condition_words.h"
#include "syntax/keywords.h"
#include "syntax/lexer.h"
#include "syntax/parse_error.h"
#include "syntax/token_split.h"
#include "syntax/word_order.h"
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
        if (particle == "이" || particle == "가") {
            return agrees("이", "가");
        }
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

    // 앞에 '-'가 붙을 수 있는 수 리터럴에서 숫자 토큰의 위치
    optional<size_t> numberAt(const TokenList& tokens, size_t pos) {
        const size_t digits = pos + (pos < tokens.size() && tokens[pos]->type == TokenType::MINUS ? 1 : 0);
        if (digits < tokens.size()
            && (tokens[digits]->type == TokenType::INTEGER || tokens[digits]->type == TokenType::FLOAT)) {
            return digits;
        }
        return nullopt;
    }

    void checkParticle(const Token& stem, const Token& ending) {
        if (stem.type == TokenType::IDENTIFIER && !stem.text.empty() && !fits(stem.text, ending.text)) {
            throw ParseError("[줄 " + to_string(ending.line) + "] '" + stem.text + "' 뒤의 조사 '"
                + ending.text + "'가 받침에 맞지 않습니다. " + particles::describe(particles::canonical(ending.text))
                + " 중 받침에 맞는 꼴을 쓰세요.", ending.line, ending.column, ending.endColumn);
        }
    }

    // ── 조건 문장의 비교 낱말 ───────────────────────────────────────────────────────────────

    // '힘보다 크고'를 '힘', '크다면', '이고'로 나눈다. 꼴은 condition_words.h에 있다.
    class ConditionWords {
    public:
        ConditionWords(TokenList input, const KnownNames& names) : words(std::move(input)), names(names) {}

        TokenList read() {
            for (size_t i = 0; i < words.size(); i++) {
                const Token& word = *words[i];
                if (splitDeclaredSubject(i)) {
                    continue;
                }
                const bool isWord = word.type == TokenType::IDENTIFIER || (i > 0 && word.type == TokenType::아니면);
                if (!isWord || isName(word.text)
                    || !(readPredicate(i) || readLink(i) || readAdnominal(i))) {
                    result.push_back(words[i]);
                }
            }
            return std::move(result);
        }

    private:
        TokenList words;
        const KnownNames& names;
        TokenList result;

        bool isName(const string& text) const {
            return names.declared.contains(text) || names.functions.contains(text);
        }

        string textAt(size_t i) const {
            return i < words.size() && words[i]->type != TokenType::STRING ? words[i]->text : "";
        }

        void put(const Token& at, TokenType type, const string& text) {
            result.push_back(make_shared<Token>(Token{type, text, at.line, at.column, at.endColumn}));
        }

        // 문장의 첫 이름이고 그 문장에 범위 낱말이나 '보다'가 있는지
        bool startsRange(size_t i) const {
            const bool startsClause = result.empty() || result.back()->type == TokenType::LOGICAL_AND
                                   || result.back()->type == TokenType::LOGICAL_OR
                                   || result.back()->type == TokenType::LPAREN || result.back()->type == TokenType::의;
            const size_t value = i + 1 + (numberAt(words, i + 1) == i + 2 ? 1 : 0);
            if (!startsClause || value >= words.size() || !startsValue(words[value]->type)) {
                return false;
            }
            int depth = 0;
            for (size_t at = value; at < words.size() && depth >= 0; at++) {
                const auto type = words[at]->type;
                depth += type == TokenType::LPAREN || type == TokenType::LBRACKET ? 1 : 0;
                depth -= type == TokenType::RPAREN || type == TokenType::RBRACKET ? 1 : 0;
                if (depth == 0 && (type == TokenType::LOGICAL_AND || type == TokenType::LOGICAL_OR)) {
                    return false;
                }
                const string text = textAt(at);
                if (depth == 0 && type == TokenType::IDENTIFIER && !isName(text)
                    && (text.ends_with("보다") || condition::bound(text.substr(0, string("이상").size())))) {
                    return true;
                }
            }
            return false;
        }

        // '나이'와 '나이가'를 모두 선언했어도 '나이가 19 이상이라면'의 주어는 '나이'다
        bool splitDeclaredSubject(size_t i) {
            const Token& word = *words[i];
            if (word.type != TokenType::IDENTIFIER || !names.declared.contains(word.text) || !startsRange(i)) {
                return false;
            }
            for (const string particle : {"이", "가"}) {
                if (word.text.ends_with(particle)
                    && names.declared.contains(word.text.substr(0, word.text.size() - particle.size()))) {
                    auto [stem, tail] = split(word, particle, TokenType::조사);
                    result.push_back(std::move(stem));
                    result.push_back(std::move(tail));
                    return true;
                }
            }
            return false;
        }

        // 서술어를 남기고 어미를 토큰으로 바꾼다. 이 자리에 올 수 없는 어미면 false
        bool putPredicate(size_t i, const string& meaning, const condition::Predicate& predicate) {
            const Token& word = *words[i];
            const bool isLast = i + 1 == words.size();
            if ((word.text == predicate.plain || word.text == predicate.forms.when) && isLast) {
                put(word, TokenType::IDENTIFIER, meaning);
                put(word, TokenType::라면, "라면");
            } else if (word.text == predicate.forms.link) {
                put(word, TokenType::IDENTIFIER, meaning);
                put(word, TokenType::LOGICAL_AND, "이고");
            } else if (word.text == predicate.forms.either) {
                put(word, TokenType::IDENTIFIER, meaning);
                put(word, TokenType::LOGICAL_OR, "이거나");
            } else if (word.text == predicate.forms.modifier && textAt(i + 1) == "동안") {
                put(word, TokenType::IDENTIFIER, meaning);
            } else {
                return false;
            }
            return true;
        }

        // 앞말에서 '보다'를 뗀다. 없으면 false
        bool takeThan() {
            const string than = "보다";
            if (result.empty() || result.back()->type != TokenType::IDENTIFIER || isName(result.back()->text)
                || !result.back()->text.ends_with(than)) {
                return false;
            }
            if (result.back()->text == than) {
                result.pop_back();
            } else {
                result.back() = split(*result.back(), than, TokenType::조사).first;
            }
            return true;
        }

        bool readPredicate(size_t& i) {
            const string text   = textAt(i);
            const bool negative = text == "크지" || text == "작지" || text == "존재하지";
            const size_t ending = i + (negative ? 1 : 0);
            for (const auto& predicate : condition::predicates()) {
                const string& plain = predicate.plain;
                const bool matches = !negative                ? !plain.starts_with("않")
                                   : text == "존재하지" ? plain == "않는다면"
                                                              : plain == "않다면";
                if (!matches || !predicate.has(textAt(ending))) {
                    continue;
                }
                const bool comparesSize = plain == "크다면" || plain == "작다면" || text == "크지" || text == "작지";
                const auto before       = result;
                if ((comparesSize && !takeThan())
                    || !putPredicate(ending, negative ? text + " " + plain : plain, predicate)) {
                    result = before;
                    return false;
                }
                i = ending;
                return true;
            }
            return false;
        }

        // 이상이고, 회원이거나, 10이고
        bool readLink(size_t i) {
            const Token& word = *words[i];
            for (const auto& [ending, type] :
                {pair<string, TokenType>{"이고", TokenType::LOGICAL_AND}, {"이거나", TokenType::LOGICAL_OR}}) {
                if (word.text == ending && !result.empty() && endsValue(result.back()->type)) {
                    put(word, type, ending);
                    return true;
                }
                if (word.text != ending && word.text.ends_with(ending) && isStem(word.text, ending)) {
                    auto [stem, link] = split(word, ending, type);
                    result.push_back(std::move(stem));
                    result.push_back(std::move(link));
                    return true;
                }
            }
            return false;
        }

        // 이상인 동안, 회원인 동안, 10인 동안
        bool readAdnominal(size_t i) {
            const string ending = "인";
            const Token& word   = *words[i];
            if (word.text == ending && textAt(i + 1) == "동안" && !result.empty() && endsValue(result.back()->type)) {
                return true;
            }
            if (textAt(i + 1) != "동안" || !word.text.ends_with(ending) || !isStem(word.text, ending)) {
                return false;
            }
            result.push_back(split(word, ending, TokenType::조사).first);
            return true;
        }

        bool isStem(const string& text, const string& ending) const {
            const string stem = text.substr(0, text.size() - ending.size());
            return condition::bound(stem) || isName(stem) || keywords().contains(stem);
        }
    };

    // ── 문법 낱말 떼기 ──────────────────────────────────────────────────────────────────────

    // '점수에서 0보다 큰 것만 고른 결과'를 '점수 에서 [고르기] (고른 값)이 0보다 크다면 결과'로 옮긴다.
    // 조건은 파서가 만약의 조건과 같은 규칙으로 읽는다.
    class PickReader {
    public:
        PickReader(TokenList input, const KnownNames& names) : words(std::move(input)), names(names) {}

        TokenList read() {
            for (size_t i = 0; i + 1 < words.size(); i++) {
                if (!isWord(i, "것만")) {
                    continue;
                }
                if (isWord(i + 1, "골라") && !names.functions.contains("골라")) {
                    expandConnector(i + 1);
                    i = rewrite(i);
                } else if (i + 2 < words.size() && isWord(i + 1, "고른") && words[i + 2]->type == TokenType::IDENTIFIER
                    && words[i + 2]->text.starts_with("결과")) {
                    i = rewrite(i);
                }
            }
            for (size_t i = 0; i < words.size(); i++) {
                i = readTruth(i);
            }
            return std::move(words);
        }

    private:
        TokenList words;
        const KnownNames& names;

        bool isWord(size_t i, const string& text) const {
            return words[i]->type == TokenType::IDENTIFIER && words[i]->text == text && !names.declared.contains(text);
        }

        [[noreturn]] static void fail(const Token& at, const string& message) {
            throw ParseError("[줄 " + to_string(at.line) + "] " + message
                                 + " (예: 점수에서 0보다 큰 것만 고른 결과)",
                at.line, at.column, at.endColumn);
        }

        // '골라'를 '고른 결과를'로 읽는다. 줄을 나눴다면 이어지는 한 줄만 같은 식에 넣는다.
        void expandConnector(size_t pos) {
            const auto token = words[pos];
            const auto at = [&](size_t i) {
                return i < words.size() ? words[i]->type : TokenType::END_OF_FILE;
            };
            const auto iter = [&](size_t i) { return words.begin() + static_cast<ptrdiff_t>(i); };
            if (at(pos + 1) == TokenType::NEW_LINE) {
                if (at(pos + 2) != TokenType::START_BLOCK) {
                    fail(*token, "'골라' 뒤에 호출을 잇거나 다음 줄을 한 단계 들여씁니다.");
                }
                size_t end = pos + 3;
                while (!isLayout(at(end)) && at(end) != TokenType::END_OF_FILE) {
                    ++end;
                }
                if (end == pos + 3 || at(end) != TokenType::NEW_LINE || at(end + 1) != TokenType::END_BLOCK) {
                    fail(*token, "'골라' 뒤에는 한 줄만 들여써서 호출합니다.");
                }
                words.erase(iter(end + 1));
                words.erase(iter(pos + 1), iter(pos + 3));
            }
            if (at(pos + 1) != TokenType::IDENTIFIER) {
                fail(*token, "'골라' 뒤에 호출할 함수를 적습니다.");
            }
            const auto marker = [&](TokenType type, const string& text) {
                return make_shared<Token>(Token{type, text, token->line, token->column, token->endColumn});
            };
            words.insert(iter(pos + 1), {marker(TokenType::IDENTIFIER, "결과"), marker(TokenType::조사, "를")});
        }

        // only는 '것만'의 자리. 바꾼 뒤 '결과'의 자리를 돌려준다
        size_t rewrite(size_t only) {
            const Token& word = *words[only];
            const size_t from = sourceEnd(only);
            TokenList clause(words.begin() + static_cast<ptrdiff_t>(from) + 1,
                words.begin() + static_cast<ptrdiff_t>(only));
            if (clause.empty() || !endCondition(clause)) {
                fail(word, "'것만' 앞에 조건을 적습니다.");
            }
            const auto mark = [&](TokenType type, const string& text) {
                return make_shared<Token>(Token{type, text, word.line, word.column, word.endColumn});
            };
            TokenList result;
            const Token& source = *words[from];
            if (source.text == "에서") {
                result.push_back(make_shared<Token>(source));
                result.back()->type = TokenType::조사;
            } else {
                auto [stem, particle] = split(source, "에서", TokenType::조사);
                result.push_back(std::move(stem));
                result.push_back(std::move(particle));
            }
            result.push_back(mark(TokenType::고르기, "고른 값"));
            const auto condition = ConditionWords(std::move(clause), names).read();
            TokenList subject{mark(TokenType::IDENTIFIER, "고른 값"), mark(TokenType::조사, "이")};
            const TokenList element = subject;
            for (size_t start = 0; start < condition.size();) {
                const size_t end = clauseEnd(condition, start);
                putClause(result, TokenList(condition.begin() + static_cast<ptrdiff_t>(start),
                    condition.begin() + static_cast<ptrdiff_t>(end)), element, subject);
                start = end;
            }
            const auto first = words.erase(words.begin() + static_cast<ptrdiff_t>(from),
                words.begin() + static_cast<ptrdiff_t>(only) + 2);
            words.insert(first, result.begin(), result.end());
            return from + result.size();
        }

        static int depthChange(TokenType type) {
            const bool opens  = type == TokenType::LPAREN || type == TokenType::LBRACKET || type == TokenType::LBRACE;
            const bool closes = type == TokenType::RPAREN || type == TokenType::RBRACKET || type == TokenType::RBRACE;
            return opens ? 1 : closes ? -1 : 0;
        }

        // 괄호 밖의 '이고'나 '이거나' 바로 뒤, 없으면 끝
        static size_t clauseEnd(const TokenList& condition, size_t start) {
            int depth = 0;
            for (size_t i = start; i < condition.size(); i++) {
                const auto type = condition[i]->type;
                depth += depthChange(type);
                if (depth == 0 && (type == TokenType::LOGICAL_AND || type == TokenType::LOGICAL_OR)) {
                    return i + 1;
                }
            }
            return condition.size();
        }

        // 주어를 채운다. 0보다 큰 → 고른 값이, 나이가 19 이상인 → 고른 값의 나이가, 짝수인 → 짝수(고른 값)
        void putClause(TokenList& out, const TokenList& clause, const TokenList& element, TokenList& subject) const {
            const auto rest = [&](size_t from) {
                out.insert(out.end(), clause.begin() + static_cast<ptrdiff_t>(from), clause.end());
            };
            const auto particle = [](const Token& word) -> string {
                for (const string each : {"이", "가"}) {
                    if (word.type == TokenType::IDENTIFIER && word.text.size() > each.size()
                        && word.text.ends_with(each)) {
                        return each;
                    }
                }
                return "";
            };
            const auto symbol = [&](TokenType type, const string& text) {
                return make_shared<Token>(Token{type, text, clause[0]->line, clause[0]->endColumn, clause[0]->endColumn});
            };
            const bool notEqual   = clause.size() > 1 && clause[1]->text == "아니라면";
            const string& first   = clause[0]->text;
            const string attached = particle(*clause[0]);
            const string callee   = notEqual ? first.substr(0, first.size() - attached.size()) : first;
            const bool alone      = notEqual || clause.size() == 1 || clause[1]->type == TokenType::라면
                            || clause[1]->type == TokenType::LOGICAL_AND || clause[1]->type == TokenType::LOGICAL_OR;
            if (alone && names.functions.contains(callee) && !names.functionVariables.contains(callee)) {
                out.push_back(notEqual ? split(*clause[0], attached, TokenType::조사).first : clause[0]);
                out.push_back(symbol(TokenType::LPAREN, "("));
                out.push_back(element[0]);
                out.push_back(symbol(TokenType::RPAREN, ")"));
                if (notEqual) {
                    out.push_back(symbol(TokenType::조사, "이"));
                }
                rest(1);
                return;
            }
            size_t field = 0;
            while (field + 1 < clause.size() && clause[field]->type == TokenType::IDENTIFIER
                   && clause[field]->text.ends_with("의")) {
                field++;
            }
            const string ending = particle(*clause[field]);
            const bool hasField = !ending.empty() && !names.declared.contains(clause[field]->text)
                               && field + 1 < clause.size() && clause[field + 1]->text != "아니라면"
                               && startsValue(clause[field + 1]->type);
            if (hasField) {
                subject = {element[0], symbol(TokenType::의, "의")};
                for (size_t i = 0; i <= field; i++) {
                    auto [stem, tail] = split(*clause[i], i == field ? ending : "의",
                        i == field ? TokenType::조사 : TokenType::의);
                    stem->type = TokenType::IDENTIFIER;
                    subject.push_back(std::move(stem));
                    subject.push_back(std::move(tail));
                }
            }
            out.insert(out.end(), subject.begin(), subject.end());
            rest(hasField ? field + 1 : 0);
        }

        // 나이가 19 이상인지, 회원이 아닌지를, 논리 성인 = 나이가 19 이상. 다음에 볼 자리를 돌려준다
        size_t readTruth(size_t i) {
            const Token word = *words[i];
            if (word.type != TokenType::IDENTIFIER || names.declared.contains(word.text)
                || names.functions.contains(word.text)) {
                return i;
            }
            string text = word.text;
            string particle;
            for (const string each : {"를", "가", "로"}) {
                if (text.ends_with("지" + each)) {
                    particle = each;
                    text.resize(text.size() - each.size());
                }
            }
            const auto next = i + 1 < words.size() ? words[i + 1]->type : TokenType::NEW_LINE;
            const bool bare = condition::bound(text)
                           && (next == TokenType::NEW_LINE || next == TokenType::RPAREN || next == TokenType::COMMA);
            const string ending = "지";
            if (!bare && !text.ends_with(ending)) {
                return i;
            }
            size_t start = i;
            int depth    = 0;
            while (start > 0) {
                const auto type = words[start - 1]->type;
                depth -= depthChange(type);
                if (isLayout(type) || depth < 0
                    || (depth == 0 && (type == TokenType::ASSIGN || type == TokenType::COMMA || type == TokenType::리턴
                                       || type == TokenType::COLON || type == TokenType::만약))) {
                    break;
                }
                start--;
            }
            const auto at = [&](size_t index) { return words.begin() + static_cast<ptrdiff_t>(index); };
            TokenList clause(at(start), at(i));
            const bool hasSubject = ranges::any_of(clause, [](const auto& token) {
                return token->text.ends_with("이") || token->text.ends_with("가");
            });
            const bool inCondition = start > 0 && words[start - 1]->type == TokenType::만약;
            if (bare && (!hasSubject || inCondition)) {
                return i;
            }
            auto last  = make_shared<Token>(word);
            last->text = bare ? text + "인" : text.substr(0, text.size() - ending.size());
            last->endColumn += static_cast<long long>(utf8::toCodePoints(last->text).size())
                             - static_cast<long long>(utf8::toCodePoints(word.text).size());
            const string noun = "인";
            if (last->text.ends_with(noun)) {
                const string stem = last->text.substr(0, last->text.size() - noun.size());
                const bool known  = stem.empty() ? !clause.empty() && endsValue(clause.back()->type)
                                                 : condition::bound(stem) || names.declared.contains(stem)
                                                      || names.functions.contains(stem) || keywords().contains(stem);
                if (!known) {
                    return i;
                }
            }
            clause.push_back(std::move(last));
            if (!endCondition(clause)) {
                return i;
            }
            const auto mark = [&](TokenType type, const string& text) {
                return make_shared<Token>(Token{type, text, word.line, word.column, word.endColumn});
            };
            TokenList result = ConditionWords(std::move(clause), names).read();
            result.insert(result.begin(), mark(TokenType::여부, "인지"));
            if (!particle.empty()) {
                result.push_back(mark(TokenType::조사, particle));
            }
            words.insert(words.erase(at(start), at(i + 1)), result.begin(), result.end());
            return start + result.size() - 1;
        }

        // 같은 괄호 안에서 가장 가까운 '…에서'의 자리
        size_t sourceEnd(size_t only) const {
            int depth = 0;
            for (size_t i = only; i-- > 0 && !isLayout(words[i]->type);) {
                const auto type = words[i]->type;
                depth -= depthChange(type);
                if (depth < 0) {
                    break;
                }
                if (depth == 0 && type != TokenType::STRING && words[i]->text.ends_with("에서")
                    && !names.declared.contains(words[i]->text)) {
                    return i;
                }
            }
            fail(*words[only], "어디에서 고르는지 적습니다.");
        }

        // 큰 → 크다면, 이상인 → 이상 라면. 조건으로 읽을 수 없는 낱말이면 false
        bool endCondition(TokenList& clause) const {
            const Token last  = *clause.back();
            const auto put    = [&](const string& text) {
                clause.back() = make_shared<Token>(last);
                clause.back()->text = text;
            };
            if (last.type != TokenType::IDENTIFIER || names.declared.contains(last.text)) {
                return false;
            }
            const bool negative = clause.size() > 1 && clause[clause.size() - 2]->text.ends_with("지");
            for (const auto& predicate : condition::predicates()) {
                if (last.text == predicate.forms.modifier && predicate.plain.starts_with("않") == negative) {
                    put(predicate.plain);
                    return true;
                }
            }
            const string ending = "인";
            if (!last.text.ends_with(ending)) {
                return false;
            }
            clause.pop_back();
            if (last.text != ending) {
                clause.push_back(split(last, ending, TokenType::조사).first);
            }
            clause.push_back(make_shared<Token>(last));
            clause.back()->type = TokenType::라면;
            clause.back()->text = "라면";
            return clause.size() > 1;
        }
    };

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
            readCondition(first);
            if (is(first, TokenType::만약)) {
                detach("라면", first + 1);
            } else if (is(first, TokenType::각각)) {
                detach("에서", first + 3);
            } else if (is(first, TokenType::반복)) {
                if (first + 1 < tokens.size() && isType(tokens[first + 1]->type)) {
                    const size_t end = detach("부터", first + 3);
                    splitBefore(end);
                    detach("씩", detach("까지", end));
                } else {
                    detach("동안", first + 1);
                }
            }
        }

        // ':'로 끝나는 줄의 콜론. 없으면 nullopt
        optional<size_t> headerEnd(size_t first) const {
            size_t end = first;
            while (end < tokens.size() && tokens[end]->type != TokenType::NEW_LINE
                   && tokens[end]->type != TokenType::END_OF_FILE) {
                end++;
            }
            return end > first && is(end - 1, TokenType::COLON) ? optional(end - 1) : nullopt;
        }

        // 'if 참 라면:'처럼 모르는 낱말로 시작하는 줄. '만약'을 채우면 '만약'을 쓰라는 안내를 못 한다.
        bool startsWithUnknownWord(size_t first) const {
            const Token& word = *tokens[first];
            return word.type == TokenType::IDENTIFIER && startsValue(tokens[first + 1]->type)
                && !names.declared.contains(word.text) && !word.text.ends_with("이고") && !word.text.ends_with("이거나")
                && ranges::none_of(kParticles, [&](const char* particle) { return word.text.ends_with(particle); });
        }

        // 조건을 마치는 서술어인지: 크면, 있으면
        static bool endsWithPredicate(const string& text) {
            return ranges::any_of(
                condition::predicates(), [&](const auto& predicate) { return text == predicate.forms.when; });
        }

        // '회원이면'을 '회원이라면'으로 읽는다. 선언한 이름과 서술어는 그대로 둔다.
        string withRamyeon(const Token& word) const {
            const string& text = word.text;
            const auto known   = [&](const string& name) {
                return names.declared.contains(name) || names.functions.contains(name) || keywords().contains(name);
            };
            if (!text.ends_with("면") || text.ends_with("라면") || text.ends_with("다면") || known(text)
                || endsWithPredicate(text)) {
                return text;
            }
            const string stem = text.substr(0, text.size() - string("면").size());
            return stem.empty() || stem.ends_with("이") || known(stem) ? stem + "라면" : text;
        }

        // 조건 줄이면 빠진 '만약'이나 '반복'을 채우고 비교 낱말을 뗀다
        void readCondition(size_t first) {
            auto end = headerEnd(first);
            if (!end || *end == first) {
                return;
            }
            const Token& ending = *tokens[*end - 1];
            const string last   = ending.type == TokenType::STRING ? "" : withRamyeon(ending);
            const bool loops   = last.ends_with("동안");
            const bool isHead  = loops || last.ends_with("라면") || last.ends_with("다면")
                               || endsWithPredicate(last);
            const auto opening = tokens[first]->type;
            if (opening == TokenType::만약
                || (opening == TokenType::반복 && !isType(tokens[first + 1]->type))) {
                first++;
            } else if (isHead && opening != TokenType::함수 && !startsWithUnknownWord(first)
                       && (startsValue(opening) || isBracketOrSign(opening) || opening == TokenType::BANG)) {
                const auto& start = *tokens[first];
                tokens.insert(tokens.begin() + static_cast<ptrdiff_t>(first),
                    wordToken(start, loops ? "반복" : "만약", start.column, start.column));
                first++;
                ++*end;
            } else {
                return;
            }
            if (last != tokens[*end - 1]->text && !last.empty()) {
                const Token& word = *tokens[*end - 1];
                tokens[*end - 1]  = wordToken(word, last, word.column, word.endColumn);
            }
            const auto from = tokens.begin() + static_cast<ptrdiff_t>(first);
            const auto to   = tokens.begin() + static_cast<ptrdiff_t>(*end);
            const auto read = ConditionWords(TokenList(from, to), names).read();
            const auto same = min(read.size(), *end - first);
            const auto rest = copy_n(read.begin(), same, from);
            tokens.insert(tokens.erase(rest, to), read.begin() + static_cast<ptrdiff_t>(same), read.end());
        }

        // '3 전까지'의 '전까지'를 '전'과 '까지'로 나눈다. 앞에 값이 없으면 '전'이라는 이름이다.
        void splitBefore(size_t from) {
            for (size_t i = from + 1; i < tokens.size() && tokens[i]->type != TokenType::NEW_LINE; i++) {
                if (is(i, TokenType::IDENTIFIER) && tokens[i]->text == "전까지" && endsValue(tokens[i - 1]->type)) {
                    detachAt(i, "까지");
                    return;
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
                if (!attached && inPlace && token.type == TokenType::IDENTIFIER && token.text.ends_with(word)
                    && token.text != "이상라면" && token.text != "미만라면") {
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
                    checkParticle(*tokens[i - 1], *particle);
                    result.push_back(std::move(particle));
                } else if (const string ending = attachedParticle(i); !ending.empty()) {
                    auto [stem, particle] = split(*tokens[i], ending, typeOf(ending));
                    checkParticle(*stem, *particle);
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

    // 선언은 이름 수집 전에 읽어야 다음 줄의 '나이가'도 '나이 + 가'로 분리된다.
    // 단일 리터럴에서만 타입을 결정한다. 객체의 필드는 이미 선언되어 있으므로 대입한다.
    // 이름은 "세종"이다, 목록은 [1, 2]이다, 정수 합은 점수의 합계이다
    class TopicReader {
    public:
        explicit TopicReader(const TokenList& source) : source(source) {
            for (size_t i = 0; i + 1 < source.size(); i++) {
                if (source[i]->type == TokenType::클래스) {
                    classes.insert(source[i + 1]->text);
                }
            }
        }

        // start에서 시작한 줄을 '타입 이름 = 값'으로 바꾸고 start를 줄의 마지막 토큰으로 옮긴다.
        // 새로 선언한 이름의 토큰을 돌려준다. 주제 문장이 아니면 nullopt, 있는 필드에 담으면 nullptr
        optional<shared_ptr<Token>> read(size_t& start, TokenList& result) const {
            const bool field   = at(start) == TokenType::IDENTIFIER && source[start]->text.ends_with("의")
                               && at(start + 1) == TokenType::IDENTIFIER;
            const size_t typed = field || isTopic(start) ? start : typeEnd(start);
            const size_t topic = field ? start + 1 : typed;
            if (!isTopic(topic)) {
                return nullopt;
            }
            const auto& word    = *source[topic];
            const string ending = word.text.ends_with("은") ? "은" : "는";
            auto [name, assign] = split(word, ending, TokenType::ASSIGN);
            const auto value    = valueOf(topic + 1);
            if (name->type != TokenType::IDENTIFIER || !value) {
                return nullopt;
            }
            string type = field || typed != start ? "" : typeOf(*value);
            if (!field && typed == start && type.empty()) {
                if (at(topic + 1) == TokenType::MINUS) {
                    return nullopt;
                }
                // 이름과 호출을 해석한 뒤 타입을 결정한다. 소스에 쓸 수 없는 임시 이름이다.
                type = "<추론>";
            }
            checkTopicParticle(word, *name, ending);
            result.insert(result.end(), source.begin() + static_cast<ptrdiff_t>(start),
                source.begin() + static_cast<ptrdiff_t>(topic));
            if (!type.empty()) {
                result.push_back(wordToken(word, type, word.column, word.column));
            }
            assign->text = "=";
            result.push_back(name);
            result.push_back(assign);
            result.insert(result.end(), value->begin(), value->end());
            start = lineEnd(topic) - 1;
            return field ? nullptr : source[topic];
        }

    private:
        const TokenList& source;
        unordered_set<string> classes;

        TokenType at(size_t i) const {
            return i < source.size() ? source[i]->type : TokenType::END_OF_FILE;
        }

        size_t lineEnd(size_t i) const {
            while (i < source.size() && !isLayout(at(i)) && at(i) != TokenType::END_OF_FILE) {
                i++;
            }
            return i;
        }

        bool isTopic(size_t i) const {
            if (at(i) != TokenType::IDENTIFIER) {
                return false;
            }
            const string& text = source[i]->text;
            return (text.ends_with("은") || text.ends_with("는")) && text != "은" && text != "는"
                && (startsValue(at(i + 1)) || isBracketOrSign(at(i + 1)));
        }

        // 앞에 적은 타입이 끝나는 위치. 없으면 start
        size_t typeEnd(size_t start) const {
            if (!isType(at(start)) && at(start) != TokenType::IDENTIFIER) {
                return start;
            }
            return start + (at(start + 1) == TokenType::QUESTION ? 2 : 1);
        }

        // '이다'를 뗀 값. 줄이 '이다'로 끝나지 않으면 nullopt
        optional<TokenList> valueOf(size_t start) const {
            const string copula = "이다";
            const size_t end    = lineEnd(start);
            if (end <= start || at(end - 1) != TokenType::IDENTIFIER || !source[end - 1]->text.ends_with(copula)) {
                return nullopt;
            }
            TokenList value(source.begin() + static_cast<ptrdiff_t>(start), source.begin() + static_cast<ptrdiff_t>(end));
            const auto last = value.back();
            value.pop_back();
            if (last->text != copula) {
                value.push_back(split(*last, copula, TokenType::IDENTIFIER).first);
            }
            return value.empty() ? nullopt : optional(value);
        }

        // 실행하지 않고 알 수 있는 값의 타입. 모르면 빈 문자열
        string typeOf(const TokenList& value) const {
            const size_t first = value.size() == 2 && value[0]->type == TokenType::MINUS ? 1 : 0;
            if (value.size() == first + 1) {
                switch (value[first]->type) {
                case TokenType::INTEGER:
                    return "정수";
                case TokenType::FLOAT:
                    return "실수";
                case TokenType::STRING:
                    return first == 0 ? "문자" : "";
                case TokenType::TRUE:
                case TokenType::FALSE:
                    return first == 0 ? "논리" : "";
                default:
                    return "";
                }
            }
            if (isOneBracket(value, 0)) {
                return value[0]->type == TokenType::LBRACKET ? "배열" : value[0]->type == TokenType::LBRACE ? "사전" : "";
            }
            const bool creates = value[0]->type == TokenType::IDENTIFIER && classes.contains(value[0]->text)
                              && value[1]->type == TokenType::LPAREN && isOneBracket(value, 1);
            return creates ? value[0]->text : "";
        }

        // from에서 연 괄호가 마지막 토큰에서 닫히는지
        static bool isOneBracket(const TokenList& value, size_t from) {
            int depth = 0;
            for (size_t i = from; i < value.size(); i++) {
                const auto type = value[i]->type;
                depth += type == TokenType::LPAREN || type == TokenType::LBRACKET || type == TokenType::LBRACE ? 1 : 0;
                depth -= type == TokenType::RPAREN || type == TokenType::RBRACKET || type == TokenType::RBRACE ? 1 : 0;
                if (depth == 0) {
                    return i > from && i + 1 == value.size();
                }
            }
            return false;
        }

        static void checkTopicParticle(const Token& word, const Token& name, const string& ending) {
            const auto expected = josa(name.text, "은", "는");
            if (!expected.ends_with(")") && expected != ending) {
                throw ParseError("[줄 " + to_string(word.line) + "] '" + word.text
                    + "'의 조사가 받침에 맞지 않습니다. 올바른 표기는 '" + name.text + expected + "'입니다.",
                    word.line, word.column, word.endColumn);
            }
        }
    };

    // 조사 분리 뒤 완성된 한 줄만 바꾼다. 산술과 대입은 기존 파서 및 실행기의 의미를 따른다.
    class QuantityReader {
    public:
        QuantityReader(const TokenList& input, const KnownNames& names) : words(input), names(names) {}

        TokenList read() const {
            TokenList result;
            result.reserve(words.size());
            for (size_t i = 0; i < words.size();) {
                if (isLayout(words[i]->type) || words[i]->type == TokenType::END_OF_FILE) {
                    result.push_back(words[i++]);
                    continue;
                }
                const size_t start = i;
                while (i < words.size() && !isLayout(words[i]->type) && words[i]->type != TokenType::END_OF_FILE) {
                    ++i;
                }
                if (!rewrite(start, i, result)) {
                    result.insert(result.end(), words.begin() + start, words.begin() + i);
                }
            }
            return result;
        }

    private:
        const TokenList& words;
        const KnownNames& names;

        // 변수 또는 '소유자의 필드'가 끝나는 위치
        size_t targetEnd(size_t start, size_t end) const {
            if (start >= end || (words[start]->type != TokenType::IDENTIFIER && words[start]->type != TokenType::자기)) {
                return start;
            }
            size_t pos = start + 1;
            while (pos + 1 < end && words[pos]->type == TokenType::의 && words[pos + 1]->type == TokenType::IDENTIFIER) {
                pos += 2;
            }
            return pos;
        }

        // '점수[0]', '철수의 짐[0]'처럼 이름 뒤에 붙은 인덱스가 끝나는 위치
        size_t indexEnd(size_t start, size_t end) const {
            int depth = 0;
            size_t pos = start;
            for (; pos < end && (depth > 0 || words[pos]->type == TokenType::LBRACKET); pos++) {
                depth += words[pos]->type == TokenType::LBRACKET ? 1 : 0;
                depth -= words[pos]->type == TokenType::RBRACKET ? 1 : 0;
            }
            return pos;
        }

        // 대입과 증감의 서술어. 어미가 다르면 문장을 맺거나 잇는다.
        struct Action {
            TokenType op;
            const char* symbol;
            KnownNames::Forms forms;
        };

        static const array<Action, 3>& actions() {
            const auto forms = [](const char* verb) {
                return conjugation::regular(Token{TokenType::IDENTIFIER, verb, 0});
            };
            static const array<Action, 3> kActions = {{{TokenType::ASSIGN, "=", forms("바꾸다")},
                {TokenType::PLUS_ASSIGN, "+=", forms("늘리다")}, {TokenType::MINUS_ASSIGN, "-=", forms("줄이다")}}};
            return kActions;
        }

        // 괄호 밖에 조사나 논리 연산자가 없는 식인지. '의'는 조사 토큰이 아니다.
        bool isAmount(size_t start, size_t end) const {
            int depth = 0;
            for (size_t i = start; i < end; i++) {
                const auto type = words[i]->type;
                if (type == TokenType::LPAREN || type == TokenType::LBRACKET || type == TokenType::LBRACE) {
                    depth++;
                } else if (type == TokenType::RPAREN || type == TokenType::RBRACKET || type == TokenType::RBRACE) {
                    depth--;
                } else if (depth == 0
                           && (type == TokenType::조사 || type == TokenType::LOGICAL_AND
                               || type == TokenType::LOGICAL_OR)) {
                    return false;
                }
            }
            return start < end;
        }

        // 3을 돌려준다, 값을 생산한다, 중단한다
        bool rewriteControl(size_t start, size_t end, TokenList& out) const {
            struct Control {
                const char* verb;
                TokenType type;
                const char* keyword;
                bool takesValue;
                bool standsAlone;
            };
            static constexpr array<Control, 4> kControls = {{{"돌려준다", TokenType::리턴, "리턴", true, true},
                {"생산한다", TokenType::생산, "생산", true, false}, {"중단한다", TokenType::중단, "중단", false, true},
                {"계속한다", TokenType::계속, "계속", false, true}}};
            const auto& verb = words[end - 1];
            const auto found = ranges::find_if(kControls, [&](const Control& each) { return verb->text == each.verb; });
            if (found == kControls.end() || verb->type != TokenType::IDENTIFIER || names.declared.contains(verb->text)
                || names.functions.contains(verb->text) || names.originals[0].contains(verb->text)) {
                return false;
            }
            const bool alone     = end - start == 1 && found->standsAlone;
            const bool withValue = found->takesValue && end - start > 2 && words[end - 2]->type == TokenType::조사
                                && particles::canonical(words[end - 2]->text) == "을";
            if (!alone && !withValue) {
                return false;
            }
            auto keyword  = make_shared<Token>(*verb);
            keyword->type = found->type;
            keyword->text = found->keyword;
            out.push_back(std::move(keyword));
            if (withValue) {
                out.insert(out.end(), words.begin() + start, words.begin() + end - 2);
            }
            auto ending  = make_shared<Token>(*verb);
            ending->type = TokenType::어미;
            out.push_back(std::move(ending));
            return true;
        }

        bool rewrite(size_t start, size_t end, TokenList& out) const {
            if (rewriteControl(start, end, out)) {
                return true;
            }
            if (end - start < 4) {
                return false;
            }
            const bool after   = words[end - 1]->type == TokenType::IDENTIFIER && words[end - 1]->text == "뒤";
            const size_t verb  = end - (after ? 2 : 1);
            const auto& word   = *words[verb];
            const auto action  = ranges::find_if(actions(), [&](const Action& each) {
                return after ? word.text == each.forms[2] : word.text == each.forms[0] || word.text == each.forms[1];
            });
            if (word.type != TokenType::IDENTIFIER || action == actions().end()) {
                return false;
            }
            const size_t name = targetEnd(start, verb);
            const size_t role = name == start ? start : indexEnd(name, verb);
            if (role == start || role + 1 >= verb || words[role]->type != TokenType::조사
                || particles::canonical(words[role]->text) != "을") {
                return false;
            }
            const auto put = [&](TokenList value) {
                out.insert(out.end(), words.begin() + start, words.begin() + role);
                auto op  = make_shared<Token>(*words[role]);
                op->type = action->op;
                op->text = action->symbol;
                out.push_back(std::move(op));
                out.insert(out.end(), value.begin(), value.end());
                auto ending  = make_shared<Token>(word);
                ending->type = TokenType::어미;
                out.push_back(std::move(ending));
                return true;
            };
            const auto& last = *words[verb - 1];
            if (action->op == TokenType::ASSIGN) {
                if (role + 2 >= verb || last.type != TokenType::조사 || particles::canonical(last.text) != "로") {
                    return false;
                }
                return put({words.begin() + role + 1, words.begin() + verb - 1});
            }

            const string suffix = "만큼";
            const bool attached = last.text != suffix;
            if (last.type != TokenType::IDENTIFIER || !last.text.ends_with(suffix)
                || (attached && names.declared.contains(last.text))) {
                return false;
            }
            const size_t value = role + 1;
            const size_t limit = verb - (attached ? 0 : 1);
            if (!isAmount(value, limit)) {
                return false;
            }
            TokenList amount(words.begin() + value, words.begin() + limit);
            if (attached) {
                amount.back() = split(last, suffix, TokenType::조사).first;
            }
            return put(std::move(amount));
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

namespace {
    // 동사로 활용하는 내장 함수의 기본형: 점수를 양수로 걸러낸 결과. '출력'·'추가'·'정렬'은 collect가 따로 다룬다.
    constexpr pair<const char*, const char*> kBuiltinVerbs[] = {
        {"합계", "합산하다"},
        {"걸러내기", "걸러내다"}, {"매핑", "매핑하다"}, {"뒤집기", "뒤집다"}, {"합치기", "합치다"},
        {"분리", "분리하다"}, {"치환", "치환하다"}, {"찾기", "찾다"}, {"삭제", "삭제하다"}, {"설정", "설정하다"},
        {"자르기", "자르다"}, {"반올림", "반올림하다"}, {"올림", "올림하다"}, {"내림", "내림하다"},
        {"정수변환", "정수변환하다"}, {"실수변환", "실수변환하다"}, {"문자변환", "문자변환하다"}};
} // namespace

void KnownNames::collect(const TokenList& tokens, const SourceReader& readImport) {
    unreadImports.clear();
    if (readImport) {
        unordered_set<string> seen;
        collectImports(tokens, readImport, seen);
    }
    collectDeclared(tokens); // 같은 이름이면 이 파일의 선언이 이긴다
    for (auto& index : originals) {
        index.clear();
    }
    const auto add = [&](const string& name, const Forms& forms) {
        for (size_t i = 0; i < forms.size(); ++i) {
            auto [it, inserted] = originals[i].emplace(forms[i], name);
            if (!inserted && it->second != name) {
                it->second.clear();
            }
        }
    };
    for (const auto& [name, forms] : verbs) {
        add(name, forms);
    }
    for (const string stem : {"출력", "추가", "정렬"}) {
        if (!declared.contains(stem)) {
            add(stem, {stem + "한다", stem + "하고", stem + "한"});
        }
    }
    // 나머지 내장 함수는 같은 꼴로 활용하는 사용자 함수가 있으면 비켜선다
    for (const auto& [name, verb] : kBuiltinVerbs) {
        // 기존 메서드의 '합산한다'를 새 내장 활용형으로 가로채지 않는다.
        if (string_view(name) == "합계" && (methods.contains("합산") || methods.contains("합산하다"))) {
            continue;
        }
        const auto forms   = conjugation::regular(Token{TokenType::IDENTIFIER, verb, 0});
        const bool claimed = declared.contains(name) || declared.contains(verb)
                          || originals[0].contains(forms[0]) || originals[1].contains(forms[1])
                          || originals[2].contains(forms[2]);
        if (!claimed) {
            add(name, forms);
        }
    }
    // 메서드도 활용한다: 입금 → 입금한다, 비우기 → 비운다. 같은 꼴의 함수가 있으면 비켜선다
    for (const auto& [name, takesArguments] : methods) {
        const bool isNoun = name.ends_with("기") && name != "기";
        const auto verb   = name.ends_with("다") ? name
                          : isNoun ? name.substr(0, name.size() - string("기").size()) + "다" : name + "하다";
        if (verb == "다" || !endings::isSyllable(utf8::toCodePoints(verb.substr(0, verb.size() - string("다").size())).back())) {
            continue;
        }
        const auto forms = conjugation::regular(Token{TokenType::IDENTIFIER, verb, 0});
        for (size_t i = 0; i < forms.size(); ++i) {
            originals[i].emplace(forms[i], name);
        }
    }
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
            collectDeclared(particles::normalizeDeclarations(imported));
        } catch (const ParseError&) {
            // 가져온 파일의 문법 오류는 그 파일을 실행할 때 줄 번호와 함께 알린다.
        }
    }
}

namespace {
    // 함수 머리가 아닌 괄호 안인지. '출력(회원이 아닌지)'의 '아닌지'는 선언한 이름이 아니다
    bool isArgument(const TokenList& tokens, size_t i) {
        int depth = 0;
        while (i-- > 0 && !isLayout(tokens[i]->type)) {
            const auto type = tokens[i]->type;
            if (type == TokenType::RPAREN) {
                depth++;
            } else if (type == TokenType::LPAREN && depth-- == 0) {
                const auto before = i > 0 ? tokens[i - 1]->type : TokenType::NEW_LINE;
                const bool named  = i > 1 && tokens[i - 2]->type == TokenType::함수;
                return !named && before != TokenType::함수 && before != TokenType::생성;
            }
        }
        return false;
    }
} // namespace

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
                               && (next == TokenType::ASSIGN || next == TokenType::COMMA || next == TokenType::RPAREN)
                               && !isArgument(tokens, i);
        if (typed || (typedByClass && !isParticleText(name))) { // (고양이 대상 을,)의 '을'은 이름이 아니다
            declared.insert(name);
        }

        if (previous == TokenType::함수 && next != TokenType::LPAREN) {
            functionVariables.insert(name);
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
                size_t pos = j + 1;
                if (at(pos) == TokenType::RIGHT_ARROW) {
                    pos += 2;
                    if (at(pos) == TokenType::QUESTION) {
                        ++pos;
                    }
                }
                if (at(pos) == TokenType::IDENTIFIER && tokens[pos]->text == "활용") {
                    verbs[name] = conjugation::read(tokens, pos, *tokens[i]);
                } else if (name.ends_with("하다") && name != "하다") {
                    verbs[name] = conjugation::regular(*tokens[i]);
                } else {
                    verbs.erase(name);
                }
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
            {"파일존재", "파일존재(\"자료.txt\")"},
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

    // 함수 (타입 이름)조사 ... 동사 → 함수 동사(타입 이름 조사, ...)
    // 매개변수 수집과 파싱에서 같은 표기를 사용한다. 원본 토큰은 변경하지 않는다.
    TokenList normalizeDeclarations(const TokenList& input, TokenList* topics) {
        const TokenList source = word_order::loopsFirst(input);
        TokenList result;
        result.reserve(source.size());
        const auto at = [&](size_t i) {
            return i < source.size() ? source[i]->type : TokenType::END_OF_FILE;
        };
        const TopicReader topicReader(source);
        for (size_t i = 0; i < source.size(); ++i) {
            if (i == 0 || isLayout(at(i - 1))) {
                if (const auto topic = topicReader.read(i, result)) {
                    if (topics && *topic) {
                        topics->push_back(*topic);
                    }
                    continue;
                }
            }
            result.push_back(source[i]);
            if (at(i) != TokenType::함수 || at(i + 1) != TokenType::LPAREN
                || (i != 0 && !isLayout(at(i - 1)))) {
                continue;
            }
            size_t pos = i + 1;
            TokenList parameters;
            while (at(pos) == TokenType::LPAREN) {
                size_t name = pos + 2;
                if (at(name) == TokenType::QUESTION) {
                    ++name;
                }
                if ((!isType(at(pos + 1)) && at(pos + 1) != TokenType::IDENTIFIER)
                    || at(name) != TokenType::IDENTIFIER || at(name + 1) != TokenType::RPAREN
                    || (at(name + 2) != TokenType::IDENTIFIER && at(name + 2) != TokenType::에서)) {
                    break;
                }
                if (!parameters.empty()) {
                    const auto& open = *source[pos];
                    parameters.push_back(make_shared<Token>(Token{TokenType::COMMA, ",", open.line,
                        open.column, open.endColumn}));
                }
                for (size_t j = pos + 1; j <= name; ++j) {
                    parameters.push_back(source[j]);
                }
                auto particle = make_shared<Token>(*source[name + 2]);
                particle->type = TokenType::조사;
                parameters.push_back(std::move(particle));
                pos = name + 3;
            }
            // 익명 함수의 식 본문은 이름과 콜론(또는 반환 타입 화살표)이 없다.
            if (parameters.empty() || at(pos) != TokenType::IDENTIFIER
                || (at(pos + 1) != TokenType::COLON && at(pos + 1) != TokenType::RIGHT_ARROW
                    && !(at(pos + 1) == TokenType::IDENTIFIER && source[pos + 1]->text == "활용"))) {
                continue;
            }
            result.push_back(source[pos]);
            result.push_back(source[i + 1]);
            result.insert(result.end(), parameters.begin(), parameters.end());
            result.push_back(source[pos - 2]);
            i = pos;
        }
        return result;
    }

    TokenList separate(const TokenList& tokens, const KnownNames& names) {
        TokenList words = PickReader(tokens, names).read();
        ClauseReader(words, names).readAll();
        const auto separated = ParticleReader(words, names).read();
        return QuantityReader(separated, names).read();
    }

} // namespace particles
