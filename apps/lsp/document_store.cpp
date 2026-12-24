#include "lsp/document_store.h"

#include "lsp/position.h"
#include "runtime/import_reader.h"
#include "syntax/parse_error.h"
#include "syntax/source.h"

namespace {

    // file:///Users/me/%ED%99%8D/a.hik → /Users/me/홍. 파일이 아니면 빈 경로
    std::filesystem::path folderOf(const std::string& uri) {
        const std::string scheme = "file://";
        if (!uri.starts_with(scheme)) {
            return {};
        }
        std::string path;
        for (size_t i = scheme.size(); i < uri.size(); i++) {
            const bool escaped = uri[i] == '%' && i + 2 < uri.size()
                              && std::isxdigit(static_cast<unsigned char>(uri[i + 1]))
                              && std::isxdigit(static_cast<unsigned char>(uri[i + 2]));
            path += escaped ? static_cast<char>(std::stoi(uri.substr(i + 1, 2), nullptr, 16)) : uri[i];
            i += escaped ? 2 : 0;
        }
        if (path.size() > 2 && path[0] == '/' && path[2] == ':') { // /C:/work
            path.erase(0, 1);
        }
        return std::filesystem::path(std::u8string(path.begin(), path.end())).parent_path();
    }

    // 가져오는 파일은 문서 옆에서 먼저 찾고, 없으면 서버를 띄운 폴더에서 찾는다.
    SourceReader importReaderFor(const std::string& uri) {
        return [besideDocument = importReader(nullptr, folderOf(uri)), fromWorkingFolder = importReader()](
                   const std::string& path) {
            auto source = besideDocument(path);
            return source ? source : fromWorkingFolder(path);
        };
    }

} // namespace

namespace lsp {

    AnalyzedDocument DocumentStore::analyze(std::string uri, std::string text, long long version) {
        AnalyzedDocument doc;
        doc.uri     = std::move(uri);
        doc.text    = std::move(text);
        doc.version = version;
        doc.lines   = splitLines(doc.text);

        ParsedSource parsed;
        try {
            parsed = parseSource(doc.text, importReaderFor(doc.uri));
        } catch (const ParseError& e) {
            // 렉서 에러 복구는 v2 — 파일 전체 분석 중단, 단일 진단 (spec v1.1 한계 ③)
            doc.parseDiagnostics.push_back({e.line, e.column, e.endColumn, e.what()});
            return doc;
        } catch (const std::exception& e) {
            doc.parseDiagnostics.push_back({0, 0, 0, e.what()});
            return doc;
        }

        doc.tokens           = parsed.tokens;
        doc.program          = parsed.program;
        doc.parseDiagnostics = parsed.diagnostics;

        if (doc.program) {
            try {
                TypeChecker checker; // 매 분석 새 인스턴스 — REPL용 글로벌 누적이 편집 간 오염을 만들기 때문
                doc.typeDiagnostics = checker.check(doc.program).diagnostics;
            } catch (...) {
                // 에러 복구된 부분 AST 방어 — 타입 진단만 생략하고 계속
            }
            try {
                SymbolCollector collector;
                doc.symbols = collector.collect(doc.program);
            } catch (...) {
                // 동일 방어
            }
        }
        return doc;
    }

    const AnalyzedDocument* DocumentStore::open(const std::string& uri, const std::string& text, long long version) {
        docs_[uri] = analyze(uri, text, version);
        return &docs_[uri];
    }

    const AnalyzedDocument* DocumentStore::update(const std::string& uri, const std::string& text, long long version) {
        return open(uri, text, version);
    }

    void DocumentStore::close(const std::string& uri) {
        docs_.erase(uri);
    }

    const AnalyzedDocument* DocumentStore::get(const std::string& uri) const {
        auto it = docs_.find(uri);
        return it == docs_.end() ? nullptr : &it->second;
    }

} // namespace lsp
