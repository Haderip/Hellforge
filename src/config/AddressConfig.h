#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pd2dev {

struct AddressTarget {
    std::string name;
    std::string module;
    std::string kind;
    std::string exportName;
    std::string pattern;
    std::string rvaHex;
    bool verified = false;
    std::string notes;
};

struct AddressConfigData {
    int schemaVersion = 0;
    std::string pd2Season;
    std::string warning;
    std::vector<AddressTarget> targets;
    std::size_t verifiedCount = 0;
};

struct AddressLoadResult {
    bool ok = false;
    std::string error;
    AddressConfigData data;
};

AddressLoadResult LoadAddressConfig(const std::filesystem::path& filePath);

// Placeholder resolution helpers. Never resolves targets marked verified=false.
std::uintptr_t ResolveVerifiedTarget(const AddressTarget& target);

// Stub pattern scanner for Milestone 2+.
std::uintptr_t PatternScanModule(const char* moduleName, const std::string& idaPattern);

} // namespace pd2dev
