#include "lsp/features/definition.h"

#include "lsp/position.h"
#include "lsp/features/diagnostics.h"
#include "lsp/features/hover.h"

namespace lsp::features {

    nlohmann::json definition(const AnalyzedDocument& doc, long long lspLine, long long lspChar) {
        if (lspLine < 0 || lspLine >= static_cast<long long>(doc.lines.size())) {
            return nullptr;
        }
        const long long cpCol = utf16ToCp(doc.lines[lspLine], lspChar);
        auto token            = tokenAt(doc, lspLine + 1, cpCol);
        if (!token || token->type != TokenType::IDENTIFIER) {
            return nullptr;
        }
        const auto* sym = resolveSymbol(doc, token->text, lspLine + 1);
        if (!sym) {
            return nullptr;
        }
        return {{"uri", doc.uri}, {"range", toRange(doc, sym->line, sym->column, sym->endColumn)}};
    }

} // namespace lsp::features
