#ifndef IMPORT_READER_H
#define IMPORT_READER_H

#include "runtime/io_interface.h"
#include "runtime/path_utils.h"
#include "syntax/particles.h"
#include <filesystem>
#include <fstream>
#include <sstream>

// 실행할 때 가져오기가 읽는 것과 같은 파일을 읽는다. 돌려준 함수를 쓰는 동안 ioCtx가 살아 있어야 한다.
// folder를 주면 현재 폴더 대신 그 폴더에서 찾는다.
inline SourceReader importReader(const IOContext* ioCtx = nullptr, const std::filesystem::path& folder = {}) {
    return [ioCtx, folder](const std::string& path) -> std::optional<std::string> {
        if (path_utils::userPathError(path)) {
            return std::nullopt;
        }
        if (ioCtx && ioCtx->fileRead) {
            try {
                return ioCtx->fileRead(path);
            } catch (const std::exception&) {
                return std::nullopt;
            }
        }
        std::ifstream file(folder / path);
        if (!file.is_open()) {
            return std::nullopt;
        }
        std::ostringstream content;
        content << file.rdbuf();
        return content.str();
    };
}

#endif // IMPORT_READER_H
