// VSCode 문법 파일이 칠하는 키워드·내장 함수가 언어의 실제 표와 같은지 본다. hongik-new-web도 이 파일을 받아 쓴다.
#include "runtime/builtin_registry.h"
#include "syntax/keywords.h"
#include "syntax/particles.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <regex>
#include <set>
#include <string>

#include <nlohmann/json.hpp>

namespace {

    nlohmann::json loadGrammar() {
        std::ifstream file(std::filesystem::path(HONGIK_SOURCE_DIR) / "editors/vscode/syntaxes/hongik.tmLanguage.json");
        return nlohmann::json::parse(file);
    }

    std::set<std::string> wordsIn(const std::string& pattern) {
        static const std::regex word(R"([가-힣A-Za-z_][가-힣A-Za-z0-9_]*)");
        const std::string withoutLookahead = std::regex_replace(pattern, std::regex(R"(\(\?=[^)]*\))"), "");
        const std::string withoutEscapes   = std::regex_replace(withoutLookahead, std::regex(R"(\\[bs?])"), " ");
        std::set<std::string> words;
        for (std::sregex_iterator it(withoutEscapes.begin(), withoutEscapes.end(), word), end; it != end; ++it) {
            words.insert(it->str());
        }
        return words;
    }

    std::set<std::string> wordsInGroups(const nlohmann::json& grammar, std::initializer_list<const char*> groups) {
        std::set<std::string> words;
        for (const auto* group : groups) {
            for (const auto& pattern : grammar["repository"][group]["patterns"]) {
                words.merge(wordsIn(pattern["match"].get<std::string>()));
            }
        }
        return words;
    }

} // namespace

// 깨지면: 에디터와 웹이 키워드가 아닌 낱말을 키워드처럼 칠하거나, 새 키워드를 일반 식별자처럼 보여 준다.
TEST(VscodeGrammarTest, KeywordsMatchLexerTable) {
    std::set<std::string> lexerKeywords;
    for (const auto& [text, type] : keywords()) {
        lexerKeywords.insert(text);
    }

    EXPECT_EQ(wordsInGroups(loadGrammar(), {"keywords", "types", "constants"}), lexerKeywords);
}

// 깨지면: 에디터와 웹이 새 내장 함수를 일반 함수처럼 보여 주거나, 없는 함수를 내장 함수처럼 칠한다.
TEST(VscodeGrammarTest, BuiltinsMatchRegistry) {
    std::set<std::string> registered(BuiltinRegistry::names().begin(), BuiltinRegistry::names().end());
    registered.insert(BuiltinRegistry::specialOperatorNames().begin(), BuiltinRegistry::specialOperatorNames().end());

    EXPECT_EQ(wordsInGroups(loadGrammar(), {"builtins"}), registered);
}

// 깨지면: '출력'은 내장 함수 색인데 '출력한다', '추가하고', '정렬한'은 일반 이름처럼 보인다.
TEST(VscodeGrammarTest, VerbEndingsMatchLanguage) {
    KnownNames names;
    names.collect({}, nullptr);
    std::set<std::string> forms;
    for (const auto& index : names.originals) {
        for (const auto& [form, original] : index) {
            forms.insert(form);
        }
    }

    const auto grammar = loadGrammar();
    ASSERT_TRUE(grammar["repository"].contains("verb-endings"));
    EXPECT_EQ(wordsInGroups(grammar, {"verb-endings"}), forms);

    const auto& included = grammar["patterns"];
    EXPECT_NE(std::find(included.begin(), included.end(), nlohmann::json{{"include", "#verb-endings"}}), included.end());
}
