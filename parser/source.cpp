#include "source.h"

#include "../lexer/lexer.h"
#include "../utf8_converter/utf8_converter.h"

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

ParsedSource parseSource(std::string text) {
    ParsedSource parsed;
    Lexer lexer;
    parsed.tokens = lexer.Tokenize(Utf8Converter::Convert(endWithNewline(std::move(text))));
    closeOpenBlocks(parsed.tokens);

    Parser parser;
    parsed.program     = parser.Parsing(parsed.tokens);
    parsed.errors      = parser.getErrors();
    parsed.diagnostics = parser.getDiagnostics();
    return parsed;
}
