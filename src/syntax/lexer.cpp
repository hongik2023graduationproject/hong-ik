#include "syntax/lexer.h"

#include "syntax/keywords.h"
#include "syntax/parse_error.h"
#include "syntax/particles.h"
#include <algorithm>
#include <stdexcept>
#include <unordered_map>

using namespace std;

namespace {
    constexpr int kIndentWidth = 4;
} // namespace

Lexer::Lexer() {
    singleCharacterTokens = {
        {"+", TokenType::PLUS},
        {"*", TokenType::ASTERISK},
        {"/", TokenType::SLASH},
        {"%", TokenType::PERCENT},
        {"(", TokenType::LPAREN},
        {")", TokenType::RPAREN},
        {"{", TokenType::LBRACE},
        {"}", TokenType::RBRACE},
        {"[", TokenType::LBRACKET},
        {"]", TokenType::RBRACKET},
        {":", TokenType::COLON},
        {";", TokenType::SEMICOLON},
        {",", TokenType::COMMA},
        {"-", TokenType::MINUS},
        {"=", TokenType::ASSIGN},
        {"!", TokenType::BANG},
        {"<", TokenType::LESS_THAN},
        {">", TokenType::GREATER_THAN},
        {"&", TokenType::BITWISE_AND},
        {"|", TokenType::BITWISE_OR},
        {"?", TokenType::QUESTION},
        {"~", TokenType::TILDE},
    };
    multiCharacterTokens = {
        {"->", TokenType::RIGHT_ARROW},
        {"==", TokenType::EQUAL},
        {"!=", TokenType::NOT_EQUAL},
        {"&&", TokenType::LOGICAL_AND},
        {"||", TokenType::LOGICAL_OR},
        {"<=", TokenType::LESS_EQUAL},
        {">=", TokenType::GREATER_EQUAL},
        {"+=", TokenType::PLUS_ASSIGN},
        {"-=", TokenType::MINUS_ASSIGN},
        {"*=", TokenType::ASTERISK_ASSIGN},
        {"/=", TokenType::SLASH_ASSIGN},
        {"%=", TokenType::PERCENT_ASSIGN},
        {"++", TokenType::INCREMENT},
        {"--", TokenType::DECREMENT},
        {"**", TokenType::POWER},
    };
}


std::vector<std::shared_ptr<Token>> Lexer::Tokenize(const std::vector<std::string>& source) {
    const bool hasByteOrderMark = !source.empty() && source.front() == "\uFEFF";
    characters.assign(source.begin() + (hasByteOrderMark ? 1 : 0), source.end());
    current_read_position = 0;
    next_read_position    = 1;
    at_line_start         = true;
    if (indent == 0) {
        line = 1;
    }
    line_start_pos = 0;
    tokens.clear();
    openBrackets.clear();

    if (characters.empty()) {
        for (int i = indent; i >= 0; i--) {
            addToken(TokenType::END_BLOCK, "");
        }
        return tokens;
    }

    while (current_read_position < static_cast<long long>(characters.size())) {
        token_start = current_read_position;
        if (at_line_start) {
            readIndentation();
        } else {
            readToken();
        }
    }
    requireBracketsClosed();
    return tokens;
}

vector<shared_ptr<Token>> Lexer::TokenizeExpression(const vector<string>& characters) {
    joinLines = true;
    return Tokenize(characters);
}

void Lexer::trackBracket(const string& character) {
    if (character == "(" || character == "[" || character == "{") {
        openBrackets.push_back({character, line, token_start - line_start_pos});
    } else if ((character == ")" || character == "]" || character == "}") && !openBrackets.empty()) {
        openBrackets.pop_back();
    }
}

void Lexer::requireBracketsClosed() const {
    if (openBrackets.empty()) {
        return;
    }
    const auto& open = openBrackets.back();
    throw ParseError("[줄 " + to_string(open.line) + "] 여는 괄호 '" + open.text + "'의 짝이 없습니다.", open.line,
        open.column, open.column + 1);
}

void Lexer::readIndentation() {
    const int spaces = skipIndentSpaces();
    // 빈 줄·공백만 있는 줄·주석만 있는 줄은 뒤에 코드가 더 이어지면 들여쓰기에 영향을 주지 않는다.
    // (블록 안의 빈 줄이 END_BLOCK → START_BLOCK을 만들어 파싱을 깨뜨리던 문제)
    // 입력 끝의 빈 줄은 기존대로 들여쓰기를 반영한다 — REPL이 빈 줄로 여러 줄 입력을 끝내는 동작 유지.
    // 이런 줄은 NEW_LINE 토큰도 만들지 않고 통째로 건너뛴다 — 토큰열이 빈 줄 없는 소스와 같아진다.
    if (isBlankLine(current_read_position) && hasCodeAfterBlankLines(current_read_position)) {
        skipBlankLine();
        return;
    }
    if (!isBlankLine(current_read_position)) {
        requireIndentUnit(spaces);
    }
    changeIndent(spaces / kIndentWidth);
    at_line_start = false;
}

void Lexer::requireIndentUnit(int spaces) const {
    if (spaces % kIndentWidth == 0) {
        return;
    }
    throw ParseError("[줄 " + to_string(line) + "] 들여쓰기는 공백 " + to_string(kIndentWidth)
                         + "칸 단위입니다. 이 줄은 " + to_string(spaces) + "칸입니다.",
        line, 0, current_read_position - line_start_pos);
}

int Lexer::skipIndentSpaces() {
    int space_counter = 0;
    while (current_read_position < static_cast<long long>(characters.size())
           && (characters[current_read_position] == " " || characters[current_read_position] == "\t")) {
        if (characters[current_read_position] == " ") {
            space_counter++;
        }

        if (characters[current_read_position] == "\t") {
            space_counter += kIndentWidth;
        }

        current_read_position++;
        next_read_position++;
    }
    return space_counter;
}

void Lexer::skipBlankLine() {
    const long long end = blankLineEnd(current_read_position);
    for (; current_read_position <= end; current_read_position++) {
        if (characters[current_read_position] == "\n") {
            line++;
            line_start_pos = current_read_position + 1;
        }
    }
    next_read_position = current_read_position + 1;
}

void Lexer::changeIndent(int current_indent) {
    if (indent < current_indent) {
        // 입력 끝의 빈 줄은 블록을 닫기만 하고 새 블록을 열지 않는다
        if (!isBlankLine(current_read_position)) {
            for (int i = indent; i < current_indent; i++) {
                addToken(TokenType::START_BLOCK, "");
            }
            indent = current_indent;
        }
    } else if (indent > current_indent) {
        for (int i = indent; i > current_indent; i--) {
            addToken(TokenType::END_BLOCK, "");
        }
        indent = current_indent;
    }
}

void Lexer::readToken() {
    string current_character = characters[current_read_position];
    string next_character =
        (next_read_position < static_cast<long long>(characters.size())) ? characters[next_read_position] : "";

    if (current_character == " " || current_character == "\t") {
        current_read_position++;
        next_read_position++;
        return;
    }

    // \r 문자 무시 (Windows 줄바꿈 호환)
    if (current_character == "\r") {
        current_read_position++;
        next_read_position++;
        return;
    }

    if (current_character == "\n") {
        current_read_position++;
        next_read_position++;
        if (openBrackets.empty() && !joinLines) {
            addToken(TokenType::NEW_LINE, "\n");
            at_line_start = true;
        }
        line++;
        line_start_pos = current_read_position;
        return;
    }

    // 한 줄 주석 처리 (//)
    if (current_character == "/" && next_character == "/") {
        skipLineComment();
        return;
    }

    // 여러 줄 주석 처리 (/* */)
    if (current_character == "/" && next_character == "*") {
        skipBlockComment();
        return;
    }

    // 2글자 연산자 처리
    if (auto iterator = multiCharacterTokens.find(current_character + next_character);
        iterator != multiCharacterTokens.end()) {
        current_read_position += 2;
        next_read_position += 2;
        addToken(iterator->second, current_character + next_character);
        return;
    }

    // 1글자 연산자 처리
    if (auto iterator = singleCharacterTokens.find(current_character); iterator != singleCharacterTokens.end()) {
        current_read_position++;
        next_read_position++;
        addToken(iterator->second, current_character);
        trackBracket(current_character);
        return;
    }

    // 문자열
    if (current_character == "\"") {
        string string_value = readString();
        addToken(TokenType::STRING, string_value);
        // 여러 줄 문자열 토큰은 시작한 줄에 두고, 그 뒤의 줄 번호는 문자열 안의 줄바꿈만큼 옮긴다.
        for (long long i = token_start; i < current_read_position; i++) {
            if (characters[i] == "\n") {
                line++;
                line_start_pos = i + 1;
            }
        }
        return;
    }

    // 숫자 (정수 또는 실수)
    if (isNumber(current_character)) {
        bool isFloat         = false;
        string number_string = readNumber(isFloat);
        if (isFloat) {
            addToken(TokenType::FLOAT, number_string);
        } else {
            addToken(TokenType::INTEGER, number_string);
        }
        return;
    }

    // 식별자 | 키워드
    if (isLetter(current_character)) {
        string identifier = readLetter();
        handleIdentifierAndKeywords(identifier);
        return;
    }

    // DOT 또는 ELLIPSIS
    if (current_character == ".") {
        // ... (ELLIPSIS) 체크
        if (next_character == "." && next_read_position + 1 < static_cast<long long>(characters.size())
            && characters[next_read_position + 1] == ".") {
            current_read_position += 3;
            next_read_position += 3;
            addToken(TokenType::ELLIPSIS, "...");
            return;
        }
        current_read_position++;
        next_read_position++;
        addToken(TokenType::DOT, ".");
        return;
    }

    throw UnknownCharacterException(current_character, line);
}

// pos부터 줄 끝까지가 비어 있는지(공백·탭·\r·한 줄 주석뿐인지) 확인한다.
bool Lexer::isBlankLine(long long pos) const {
    return blankLineEnd(pos) >= 0;
}

// pos부터 줄 끝까지 공백과 주석뿐이면 그 줄바꿈의 위치(입력 끝이면 크기), 코드가 있으면 -1.
// 여러 줄 주석은 주석이 끝나는 줄까지 한 줄로 본다.
long long Lexer::blankLineEnd(long long pos) const {
    const auto size       = static_cast<long long>(characters.size());
    const auto startsWith = [&](const char* first, const char* second) {
        return pos + 1 < size && characters[pos] == first && characters[pos + 1] == second;
    };
    while (pos < size && characters[pos] != "\n") {
        if (characters[pos] == " " || characters[pos] == "\t" || characters[pos] == "\r") {
            pos++;
        } else if (startsWith("/", "/")) {
            while (pos < size && characters[pos] != "\n") {
                pos++;
            }
        } else if (startsWith("/", "*")) {
            pos += 2;
            while (pos < size && !startsWith("*", "/")) {
                pos++;
            }
            pos = std::min(pos + 2, size);
        } else {
            return -1;
        }
    }
    return pos;
}

// pos가 속한 빈 줄 뒤로 빈 줄이 아닌 줄이 남아 있는지 확인한다.
bool Lexer::hasCodeAfterBlankLines(long long pos) const {
    const auto size = static_cast<long long>(characters.size());
    while (pos < size) {
        const long long end = blankLineEnd(pos);
        if (end < 0) {
            return true;
        }
        pos = end + 1;
    }
    return false;
}


bool Lexer::isNumber(const std::string& s) {
    return "0" <= s && s <= "9";
}

string Lexer::readNumber(bool& isFloat) {
    const auto isDigitAt = [this](long long position) {
        return position < static_cast<long long>(characters.size()) && isNumber(characters[position]);
    };
    string number_string;
    // 숫자 사이의 '_'는 자릿수 구분용이라 버린다 (1_000_000).
    const auto readDigits = [&] {
        while (isDigitAt(current_read_position)
               || (current_read_position < static_cast<long long>(characters.size())
                   && characters[current_read_position] == "_" && isDigitAt(next_read_position))) {
            if (characters[current_read_position] != "_") {
                number_string += characters[current_read_position];
            }
            current_read_position++;
            next_read_position++;
        }
    };

    readDigits();
    isFloat = current_read_position < static_cast<long long>(characters.size())
           && characters[current_read_position] == "." && isDigitAt(next_read_position);
    if (isFloat) {
        number_string += ".";
        current_read_position++;
        next_read_position++;
        readDigits();
    }
    return number_string;
}

// TODO: 한글 범위 비교가 문자열 비교 기반이라 일부 멀티바이트 문자가 잘못 매칭될 수 있음
bool Lexer::isLetter(const std::string& s) {
    return (("a" <= s && s <= "z") || ("A" <= s && s <= "Z") || s == "_" || ("가" <= s && s <= "힣"));
}

std::string Lexer::readLetter() {
    string identifier;

    while (current_read_position < static_cast<long long>(characters.size())
           && (isLetter(characters[current_read_position]) || isNumber(characters[current_read_position]))) {
        identifier += characters[current_read_position];
        current_read_position++;
        next_read_position++;
    }
    return identifier;
}

// [begin, end)가 공백을 뺀 앞뒤 모두 +인지
bool Lexer::isConcatenation(long long begin, long long end) const {
    const auto [first, last] = trimSpaces(begin, end);
    return first < last && characters[first] == "+" && characters[last - 1] == "+"
        && (last - first >= 2 || textFollows(end));
}

// 여러 줄에 걸친 '{' 뒤의 첫 따옴표가 문자열을 끝내는지: `" + 값 + "`, `" + 합치기(글들, "`, `" + 학생["`, `", 값, "`
bool Lexer::endsTextAcrossLines(long long begin, long long end) const {
    const auto [first, last] = trimSpaces(begin, end);
    if (first >= last || string("+,").find(characters[first]) == string::npos) {
        return false;
    }
    return last - first >= 2 ? string("+,([").find(characters[last - 1]) != string::npos
                             : textFollows(end) && !particleFollows(end);
}

// 닫는 따옴표에 조사 하나만 붙었는지: (글들을 ", "로 합치기)
bool Lexer::particleFollows(long long closing) const {
    string word;
    for (long long i = closing + 1; i < static_cast<long long>(characters.size()); i++) {
        if (characters[i] == " " || characters[i] == "\n") {
            return !particles::canonical(word).empty();
        }
        word += characters[i];
    }
    return false;
}

std::pair<long long, long long> Lexer::trimSpaces(long long begin, long long end) const {
    while (begin < end && characters[begin] == " ") {
        begin++;
    }
    while (end > begin && characters[end - 1] == " ") {
        end--;
    }
    return {begin, end};
}

// `+` 하나뿐이면 진짜 인자 {f(" + ")}일 수도 있다. 닫는 따옴표에 글자가 바로 이어질 때만 다음 문자열의 시작으로 본다.
bool Lexer::textFollows(long long closing) const {
    static const string kEndsArgument = " )]},.:+-*/%<>=!&|?\"\n";
    return closing + 1 < static_cast<long long>(characters.size())
        && kEndsArgument.find(characters[closing + 1]) == string::npos;
}

// characters[open]의 '{'가 여는 보간 식의 끝('}') 위치. 식 안에 이스케이프하지 않은 따옴표가 없으면 -1이고,
// 그때는 문자열을 평소처럼 읽는다. "{" + 값 + "}"처럼 나눠 쓴 코드와 헷갈리지 않도록, 따옴표는 식 안의 괄호가
// 열린 자리에서만 문자열의 시작으로 본다: {학생["이름"]}, {치환(글, "가", "나")}.
long long Lexer::rawInterpolationEnd(long long open) const {
    const auto size   = static_cast<long long>(characters.size());
    int brackets      = 0;
    bool hasRawQuotes = false;
    bool endsText     = false;
    bool crossesLines = false;
    for (long long i = open + 1; i < size; i++) {
        const string& c = characters[i];
        if (c == "\\") {
            i++;
        } else if (c == "\n") {
            crossesLines = true;
        } else if (c == "\"") {
            if (brackets == 0) {
                return -1;
            }
            const long long opening = i;
            for (i++; i < size && characters[i] != "\""; i++) {
                if (characters[i] == "\n") {
                    return -1;
                }
                if (characters[i] == "\\") {
                    i++;
                }
            }
            // 괄호 바로 뒤에서 닫히고 열린 따옴표 사이가 ` + 값 + ` 꼴이면 문자열을 이어 붙인 것이다: "{[" + 값 + "]}"
            const string& before = characters[opening - 1];
            if ((before == "[" || before == "(" || before == "{") && i < size && isConcatenation(opening + 1, i)) {
                return -1;
            }
            endsText     = endsText || (!hasRawQuotes && endsTextAcrossLines(opening + 1, i));
            hasRawQuotes = true;
        } else if (c == "(" || c == "[" || c == "{") {
            brackets++;
        } else if (c == ")" || c == "]") {
            brackets--;
        } else if (c == "}") {
            if (brackets == 0) {
                return hasRawQuotes && !(crossesLines && endsText) ? i : -1;
            }
            brackets--;
        }
    }
    return -1;
}

string Lexer::readString() {
    const long long openedLine = line;
    string string_value;
    bool escape_mode           = false;
    long long interpolationEnd = -1; // 이 위치까지는 따옴표가 문자열을 끝내지 않는다

    // characters[current_read_position]은 "\""인 상황, 다음 토큰으로 넘겨서 문자열만 추출하기
    current_read_position++;
    next_read_position++;

    while (current_read_position < static_cast<long long>(characters.size())) {
        string current_character = characters[current_read_position];

        // 이스케이프 모드
        if (escape_mode) {
            if (current_character == "n") {
                string_value += "\n";
            } else if (current_character == "t") {
                string_value += "\t";
            } else if (current_character == "\\") {
                string_value += "\\";
            } else if (current_character == "\"") {
                string_value += "\"";
            } else if (current_character == "{" || current_character == "}") {
                // \{ \} — 보간이 아닌 중괄호 글자. 파서의 보간 분해(Parser::parseStringLiteral)가 쓰는
                // 이스케이프 표기 {{ }}로 바꿔 넘긴다. 그래야 "\\{x}"(백슬래시 + 보간)와 구별된다.
                string_value += current_character + current_character;
            } else {
                string_value += "\\" + current_character;
            }
            escape_mode = false;
            current_read_position++;
            next_read_position++;
            continue;
        }

        // 이스케이프 문자
        if (current_character == "\\") {
            escape_mode = true;
            current_read_position++;
            next_read_position++;
            continue;
        }

        if (current_character == "\"" && current_read_position < interpolationEnd) {
            // 보간 식 안의 문자열은 이스케이프까지 그대로 넘긴다. 식을 파싱할 때 다시 읽는다.
            do {
                if (characters[current_read_position] == "\\") {
                    string_value += characters[current_read_position++];
                }
                string_value += characters[current_read_position++];
            } while (characters[current_read_position] != "\"");
            string_value += characters[current_read_position++];
            next_read_position = current_read_position + 1;
            continue;
        }

        if (current_character == "\"") {
            current_read_position++;
            next_read_position++;
            return string_value;
        }

        if (current_character == "{" && current_read_position > interpolationEnd) {
            if (next_read_position < static_cast<long long>(characters.size())
                && characters[next_read_position] == "{") {
                string_value += "{{";
                current_read_position += 2;
                next_read_position += 2;
                continue;
            }
            interpolationEnd = rawInterpolationEnd(current_read_position);
        }

        // 일반 문자 처리
        string_value += current_character;
        current_read_position++;
        next_read_position++;
    }

    throw UnterminatedStringException(openedLine);
}

void Lexer::skipLineComment() {
    // "//" 이후 줄 끝까지 무시
    current_read_position += 2;
    next_read_position += 2;

    while (current_read_position < static_cast<long long>(characters.size())
           && characters[current_read_position] != "\n") {
        current_read_position++;
        next_read_position++;
    }
}

void Lexer::skipBlockComment() {
    // "/*" 이후 "*/" 까지 무시
    const long long openedLine   = line;
    const long long openedColumn = token_start - line_start_pos;
    current_read_position += 2;
    next_read_position += 2;

    while (current_read_position < static_cast<long long>(characters.size())) {
        string current_character = characters[current_read_position];
        string next_character =
            (next_read_position < static_cast<long long>(characters.size())) ? characters[next_read_position] : "";

        if (current_character == "\n") {
            line++;
            line_start_pos = current_read_position + 1;
        }

        if (current_character == "*" && next_character == "/") {
            current_read_position += 2;
            next_read_position += 2;
            return;
        }

        current_read_position++;
        next_read_position++;
    }

    throw ParseError("[줄 " + to_string(openedLine) + "] 여기서 연 주석을 닫는 */가 없습니다.", openedLine,
        openedColumn, openedColumn + 2);
}

// literal이 주어지지 않는 경우 lexer가 바라보는 토큰을 literal으로 전달한다.
void Lexer::addToken(TokenType type) {
    if (current_read_position < static_cast<long long>(characters.size())) {
        addToken(type, characters[current_read_position]);
    }
}

void Lexer::addToken(TokenType type, string literal) {
    long long col    = token_start - line_start_pos;
    long long endCol = current_read_position - line_start_pos;
    if (col < 0) {
        col = 0;
    }
    if (endCol < col) {
        endCol = col;
    }
    tokens.push_back(make_shared<Token>(Token{type, std::move(literal), line, col, endCol}));
}

void Lexer::handleIdentifierAndKeywords(std::string& identifier) {
    if (auto iterator = keywords().find(identifier); iterator != keywords().end()) {
        addToken(iterator->second, identifier);
    } else {
        addToken(TokenType::IDENTIFIER, identifier);
    }
}
