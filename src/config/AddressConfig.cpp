#include "config/AddressConfig.h"
#include "core/Logger.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

namespace pd2dev {

AddressLoadResult LoadAddressConfig(const std::filesystem::path& filePath) {
    AddressLoadResult result;

    std::ifstream file(filePath, std::ios::in);
    if (!file.is_open()) {
        result.error = "Failed to open address config file: " + filePath.string();
        return result;
    }

    try {
        nlohmann::json root;
        file >> root;

        if (!root.is_object()) {
            result.error = "Root JSON element must be an object.";
            return result;
        }

        if (!root.contains("schema_version") || !root["schema_version"].is_number_integer()) {
            result.error = "Missing or invalid integer field: schema_version.";
            return result;
        }
        result.data.schemaVersion = root["schema_version"].get<int>();
        result.data.pd2Season = root.value("pd2_season", "");
        result.data.warning = root.value("warning", "");

        if (!root.contains("targets") || !root["targets"].is_array()) {
            result.error = "Missing or invalid array field: targets.";
            return result;
        }

        for (std::size_t i = 0; i < root["targets"].size(); ++i) {
            const auto& item = root["targets"][i];
            if (!item.is_object() ||
                !item.contains("name") || !item["name"].is_string() ||
                !item.contains("module") || !item["module"].is_string()) {
                std::ostringstream oss;
                oss << "Target entry at index " << i << " must be an object with string 'name' and 'module'.";
                result.error = oss.str();
                return result;
            }

            AddressTarget target;
            target.name = item["name"].get<std::string>();
            target.module = item["module"].get<std::string>();
            target.kind = item.value("kind", "pattern");
            target.exportName = item.value("export_name", "");
            target.pattern = item.value("pattern", "UNVERIFIED_PLACEHOLDER");
            target.rvaHex = item.value("rva_hex", "0x00000000");
            target.verified = item.value("verified", false);
            target.notes = item.value("notes", "");

            if (target.verified) {
                ++result.data.verifiedCount;
            }
            result.data.targets.push_back(std::move(target));
        }

        result.ok = true;
    } catch (const std::exception& ex) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + ex.what();
    }

    return result;
}

std::uintptr_t ResolveVerifiedTarget(const AddressTarget& target) {
    if (!target.verified) {
        Logger::Instance().Warn(
            "Refusing to resolve unverified target '" + target.name +
            "' in module '" + target.module + "'. Confirm against local PD2 DLLs first.");
        return 0;
    }

    if (target.kind == "pattern") {
        return PatternScanModule(target.module.c_str(), target.pattern);
    }

    Logger::Instance().Warn(
        "Target resolution for kind '" + target.kind + "' is stubbed in Milestone 1 ('" + target.name + "').");
    return 0;
}

std::uintptr_t PatternScanModule(const char* moduleName, const std::string& idaPattern) {
    Logger::Instance().Warn(
        std::string("PatternScanModule stub called for module '") +
        (moduleName ? moduleName : "<null>") +
        "' with pattern '" + idaPattern + "'. Not implemented in Milestone 1.");
    return 0;
}

} // namespace pd2dev
