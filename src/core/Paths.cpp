#include "core/Paths.h"

#include <array>
#include <string>

namespace pd2dev::paths {

namespace {

std::filesystem::path QueryModuleFilePath(HMODULE module) {
    std::string buffer(MAX_PATH, '\0');
    for (;;) {
        const DWORD len = ::GetModuleFileNameA(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (len == 0) {
            return {};
        }
        if (len < buffer.size() - 1) {
            buffer.resize(len);
            return std::filesystem::path(buffer);
        }
        if (buffer.size() >= 32768) {
            buffer.resize(len);
            return std::filesystem::path(buffer);
        }
        buffer.resize(buffer.size() * 2);
    }
}

} // namespace

std::filesystem::path GetModulePath(HMODULE module) {
    return QueryModuleFilePath(module);
}

std::filesystem::path GetModuleDirectory(HMODULE module) {
    const std::filesystem::path fullPath = QueryModuleFilePath(module);
    if (fullPath.empty()) {
        return {};
    }
    return fullPath.parent_path();
}

std::filesystem::path GetHostExecutablePath() {
    return QueryModuleFilePath(nullptr);
}

} // namespace pd2dev::paths
