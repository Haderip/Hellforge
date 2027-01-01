#include "config/CharacterConfig.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <utility>

namespace pd2dev {

CharacterLoadResult LoadCharacterConfig(const std::filesystem::path& filePath) {
    CharacterLoadResult result;

    std::ifstream file(filePath, std::ios::in);
    if (!file.is_open()) {
        result.error = "Failed to open character config file: " + filePath.string();
        return result;
    }

    try {
        nlohmann::json root;
        file >> root;
        if (!root.is_object()) {
            result.error = "Root JSON element must be an object.";
            return result;
        }

        result.data.schemaVersion = root.value("schema_version", 0);
        result.data.pd2Season = root.value("pd2_season", "");

        if (root.contains("classes") && root["classes"].is_array()) {
            for (const auto& jc : root["classes"]) {
                if (!jc.is_object()) continue;
                CharacterClassDef cls;
                cls.id = jc.value("id", -1);
                cls.code = jc.value("code", "");
                cls.name = jc.value("name", "");
                if (jc.contains("tab_names") && jc["tab_names"].is_array()) {
                    for (const auto& jt : jc["tab_names"]) {
                        if (jt.is_string()) {
                            cls.tabNames.push_back(jt.get<std::string>());
                        }
                    }
                }
                while (cls.tabNames.size() < 3) {
                    cls.tabNames.push_back("Tree " + std::to_string(cls.tabNames.size() + 1));
                }
                if (jc.contains("skills") && jc["skills"].is_array()) {
                    for (const auto& js : jc["skills"]) {
                        if (!js.is_object()) continue;
                        ClassSkillDef sk;
                        sk.id = js.value("id", -1);
                        sk.name = js.value("name", "");
                        sk.page = js.value("page", 1);
                        sk.row = js.value("row", 1);
                        sk.col = js.value("col", 1);
                        if (sk.id >= 0 && !sk.name.empty() &&
                            sk.page >= 1 && sk.page <= 3 &&
                            sk.row >= 1 && sk.row <= 6 &&
                            sk.col >= 1 && sk.col <= 3) {
                            cls.skills.push_back(std::move(sk));
                        }
                    }
                }
                if (cls.id >= 0 && !cls.name.empty()) {
                    result.data.classes.push_back(std::move(cls));
                }
            }
        }

        if (root.contains("experience_table") && root["experience_table"].is_array()) {
            for (const auto& je : root["experience_table"]) {
                if (je.is_number_unsigned() || je.is_number_integer()) {
                    result.data.experienceTable.push_back(je.get<uint32_t>());
                }
            }
        }

        result.ok = true;
    } catch (const std::exception& ex) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + ex.what();
    }

    return result;
}

} // namespace pd2dev
