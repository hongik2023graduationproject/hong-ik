#ifndef SOURCE_H
#define SOURCE_H

#include "syntax/ast/program.h"
#include "syntax/token.h"
#include "syntax/parser.h"
#include <memory>
#include <string>
#include <vector>

struct ParsedSource {
    std::vector<std::shared_ptr<Token>> tokens;
    std::shared_ptr<Program> program;
    std::vector<std::string> errors;
    std::vector<ParseDiagnostic> diagnostics;
};

ParsedSource parseSource(std::string text);

#endif // SOURCE_H
