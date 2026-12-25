#ifndef LSP_FEATURES_HOVER_H
#define LSP_FEATURES_HOVER_H

#include "lsp/document_store.h"

#include <nlohmann/json.hpp>

namespace lsp::features {

    // 내부 좌표(line 1-based, cp col)의 토큰. 없으면 nullptr
    std::shared_ptr<Token> tokenAt(const AnalyzedDocument& doc, long long line1, long long cpCol);
    // doc의 토큰 → 심볼. 선언 line <= 토큰 line 중 최근접, 없으면 최초 선언 (spec v1.1 한계 ②)
    // '.'이나 '의' 뒤의 이름은 필드와 메서드에서 먼저 찾는다.
    const SymbolInfo* resolveSymbol(const AnalyzedDocument& doc, const Token& token);
    // LSP 좌표를 받아 Hover result JSON (해당 없음 → null)
    nlohmann::json hover(const AnalyzedDocument& doc, long long lspLine, long long lspChar);

} // namespace lsp::features

#endif // LSP_FEATURES_HOVER_H
