#include "syntax/source.h"

#include "common/utf8.h"
#include "syntax/lexer.h"
#include "syntax/parse_error.h"

namespace {

    std::string endWithNewline(std::string text) {
        if (text.empty() || text.back() != '\n') {
            text += '\n';
        }
        return text;
    }

    void closeOpenBlocks(std::vector<std::shared_ptr<Token>>& tokens) {
        int depth = 0;
        for (const auto& token : tokens) {
            if (token->type == TokenType::START_BLOCK) {
                ++depth;
            } else if (token->type == TokenType::END_BLOCK) {
                --depth;
            }
        }
        for (int i = 0; i < depth; ++i) {
            tokens.push_back(std::make_shared<Token>(Token{TokenType::END_BLOCK, "", 0}));
        }
    }

} // namespace

ParsedSource parseSource(std::string text, SourceReader readImport) {
    ParsedSource parsed;
    Lexer lexer;
    try {
        parsed.tokens = lexer.Tokenize(utf8::toCodePoints(endWithNewline(std::move(text))));
    } catch (const ParseError& e) {
        parsed.errors.push_back(e.what());
        parsed.diagnostics.push_back({e.line, e.column, e.endColumn, e.what()});
        return parsed;
    }
    closeOpenBlocks(parsed.tokens);

    Parser parser(std::move(readImport));
    parsed.program     = parser.Parsing(parsed.tokens);
    parsed.tokens      = parser.getTokens();
    parsed.errors      = parser.getErrors();
    parsed.diagnostics = parser.getDiagnostics();
    return parsed;
}
