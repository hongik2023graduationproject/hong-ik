// src/·apps/ 폴더 사이의 include 방향을 지킨다. 컴파일러는 순환이 없는 거꾸로 된 include를 막지 않는다.
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace {

    namespace fs = std::filesystem;

    const std::set<std::string> kCore = {"common", "syntax", "runtime", "analysis", "vm", "evaluator"};

    // 폴더마다 include해도 되는 다른 폴더. 설계: docs/superpowers/specs/2026-12-09-structure-cleanup-design.md 「경계」
    const std::map<std::string, std::set<std::string>> kAllowedIncludes = {
        {"common", {}},
        {"syntax", {"common"}},
        {"runtime", {"common", "syntax"}},
        {"analysis", {"common", "syntax", "runtime"}},
        {"vm", {"common", "syntax", "runtime"}},
        {"evaluator", {"common", "syntax", "runtime"}},
        {"cli", kCore},
        {"lsp", kCore},
        {"wasm", kCore},
    };

    struct Include {
        std::string file;
        std::string from;
        std::string to;
    };

    std::vector<std::string> foldersUnder(const fs::path& top) {
        std::vector<std::string> folders;
        for (const auto& entry : fs::directory_iterator(top)) {
            if (entry.is_directory()) {
                folders.push_back(entry.path().filename().string());
            }
        }
        return folders;
    }

    std::vector<Include> includesUnder(const fs::path& top) {
        static const std::regex includeLine(R"re(^\s*#\s*include\s+"([^"/]+)/)re");
        std::vector<Include> includes;
        for (const auto& entry : fs::recursive_directory_iterator(top)) {
            if (!entry.is_regular_file()) {
                continue;
            }
            const auto relative = fs::relative(entry.path(), top);
            const auto folder   = relative.begin()->string();
            std::ifstream file(entry.path());
            std::string line;
            std::smatch match;
            while (std::getline(file, line)) {
                if (std::regex_search(line, match, includeLine)) {
                    includes.push_back({(top.filename() / relative).generic_string(), folder, match[1].str()});
                }
            }
        }
        return includes;
    }

    bool isAllowed(const Include& include) {
        if (include.from == include.to) {
            return true;
        }
        const auto rule = kAllowedIncludes.find(include.from);
        return rule != kAllowedIncludes.end() && rule->second.contains(include.to);
    }

} // namespace

// 깨지면: 코어가 앱이나 다른 백엔드를 부르게 돼, 예를 들어 VM 변경이 평가기 빌드를 깨거나 WASM에 콘솔 입출력이 실린다.
TEST(ArchitectureTest, IncludesFollowFolderRules) {
    std::vector<std::string> violations;
    for (const auto* top : {"src", "apps"}) {
        for (const auto& include : includesUnder(fs::path(HONGIK_SOURCE_DIR) / top)) {
            if (!isAllowed(include)) {
                violations.push_back(include.file + " -> " + include.to);
            }
        }
    }
    EXPECT_TRUE(violations.empty()) << ::testing::PrintToString(violations);
}

// 깨지면: 규칙 없이 새 폴더가 생겨 그 폴더의 include가 방향 검사를 빠져나간다.
TEST(ArchitectureTest, EveryFolderHasRule) {
    for (const auto* top : {"src", "apps"}) {
        for (const auto& folder : foldersUnder(fs::path(HONGIK_SOURCE_DIR) / top)) {
            EXPECT_TRUE(kAllowedIncludes.contains(folder)) << top << "/" << folder;
        }
    }
}
