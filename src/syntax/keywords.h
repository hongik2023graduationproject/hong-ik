#ifndef KEYWORDS_H
#define KEYWORDS_H

#include "syntax/token_type.h"
#include <string>
#include <unordered_map>

const std::unordered_map<std::string, TokenType>& keywords();

#endif // KEYWORDS_H
