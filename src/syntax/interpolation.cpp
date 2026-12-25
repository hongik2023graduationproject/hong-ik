#include "syntax/interpolation.h"

using namespace std;

namespace interpolation {

    size_t findEnd(const string& raw, size_t open) {
        int depth = 0;
        for (size_t j = open; j < raw.size(); j++) {
            const char c = raw[j];
            if (c == '"') {
                // 식 안의 중첩 문자열: 닫는 따옴표까지 건너뛴다 (\" 는 문자열 안의 따옴표)
                for (j++; j < raw.size() && raw[j] != '"'; j++) {
                    if (raw[j] == '\\') {
                        j++;
                    }
                }
                if (j >= raw.size()) {
                    return string::npos;
                }
            } else if (c == '{') {
                depth++;
            } else if (c == '}') {
                if (--depth == 0) {
                    return j;
                }
            }
        }
        return string::npos;
    }

    optional<string> unclosedText(const string& raw) {
        for (size_t i = 0; i < raw.size(); i++) {
            const char c = raw[i];
            if ((c == '{' || c == '}') && i + 1 < raw.size() && raw[i + 1] == c) {
                i++;
            } else if (c == '{') {
                const size_t close = findEnd(raw, i);
                if (close == string::npos) {
                    return raw.substr(i + 1);
                }
                i = close;
            }
        }
        return nullopt;
    }

} // namespace interpolation
