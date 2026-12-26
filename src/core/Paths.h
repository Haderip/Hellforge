#pragma once

#include <Windows.h>
#include <filesystem>

namespace pd2dev::paths {

std::filesystem::path GetModuleDirectory(HMODULE module);
std::filesystem::path GetModulePath(HMODULE module);
std::filesystem::path GetHostExecutablePath();

} // namespace pd2dev::paths
