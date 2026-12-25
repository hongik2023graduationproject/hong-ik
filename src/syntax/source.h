#ifndef SOURCE_H
#define SOURCE_H

#include "syntax/ast/program.h"
#include "syntax/token.h"
#include "syntax/parser.h"
#include <memory>
#include <string>
#include <vector>

struct ParsedSource {
    std::vector<std::shared_ptr<Token>> tokens; // 이름에서 조사를 떼어 낸 토큰
    std::shared_ptr<Program> program;
    std::vector<std::string> errors;
    std::vector<ParseDiagnostic> diagnostics;
};

// readImport로 가져오는 파일의 함수가 받는 조사를 안다. 없으면 그런 함수는 괄호로만 부를 수 있다.
ParsedSource parseSource(std::string text, SourceReader readImport = {});

#endif // SOURCE_H
