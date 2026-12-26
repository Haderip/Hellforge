#include "config/ItemSpawnerConfig.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <set>
#include <utility>

namespace pd2dev {

namespace {

SpawnerModSpec ParseMod(const nlohmann::json& j) {
    SpawnerModSpec mod;
    mod.code = j.value("code", "");
    mod.stat = j.value("stat", mod.code);
    mod.isCtc = j.value("is_ctc", false);
    mod.isCharged = j.value("is_charged", false);
    mod.skillName = j.value("skill_name", "");
    mod.trigger = j.value("trigger", "");
    mod.minVal = j.value("min", 0);
    mod.maxVal = j.value("max", mod.minVal);
    if (!mod.isCtc && !mod.isCharged && mod.maxVal < mod.minVal) {
        std::swap(mod.minVal, mod.maxVal);
    }
    mod.unlockedMin = j.value("unlocked_min", mod.minVal);
    mod.unlockedMax = j.value("unlocked_max", mod.maxVal);
    if (!mod.isCtc && !mod.isCharged && mod.unlockedMax < mod.unlockedMin) {
        std::swap(mod.unlockedMin, mod.unlockedMax);
    }
    mod.unit = j.value("unit", "");
    mod.propId = j.value("prop_id", -1);
    mod.param = j.value("param", 0);
    mod.rawScale = j.value("raw_scale", 1);
    return mod;
}

void ParseUtilityArray(const nlohmann::json& root, const char* key, std::vector<UtilityItemDef>& out) {
    if (!root.contains(key) || !root[key].is_array()) {
        return;
    }
    for (const auto& j : root[key]) {
        if (!j.is_object()) continue;
        UtilityItemDef item;
        item.classId = j.value("class_id", -1);
        item.code = j.value("code", "");
        item.name = j.value("name", item.code);
        item.invFile = j.value("invfile", "");
        item.reqLvl = j.value("req_lvl", 0);
        item.stackable = j.value("stackable", false);
        item.maxStack = j.value("max_stack", 1);
        if (item.classId >= 0) {
            out.push_back(std::move(item));
        }
    }
}

void ParseUniqueSetArray(
    const nlohmann::json& root,
    const char* key,
    const char* groupKey,
    bool isSet,
    std::vector<UniqueSetItemDef>& out,
    std::vector<std::string>& outGroups) {
    if (!root.contains(key) || !root[key].is_array()) {
        return;
    }
    std::set<std::string> groupSet;
    for (const auto& j : root[key]) {
        if (!j.is_object()) continue;
        UniqueSetItemDef item;
        item.fileIndex = j.value("file_index", -1);
        item.name = j.value("name", "");
        item.groupName = j.value(groupKey, "Other");
        item.baseName = j.value("base_name", "");
        item.code = j.value("code", "");
        item.classId = j.value("class_id", -1);
        item.invFile = j.value("invfile", "");
        item.reqLvl = j.value("req_lvl", 0);
        item.minDmg = j.value("min_dmg", 0);
        item.maxDmg = j.value("max_dmg", 0);
        item.minAc = j.value("min_ac", 0);
        item.maxAc = j.value("max_ac", 0);
        item.durability = j.value("durability", 0);
        item.noDurability = j.value("no_durability", false);
        item.isSet = isSet;
        if (j.contains("mods") && j["mods"].is_array()) {
            for (const auto& m : j["mods"]) {
                if (m.is_object()) {
                    item.mods.push_back(ParseMod(m));
                }
            }
        }
        item.altFileIndex = j.value("alt_file_index", -1);
        if (j.contains("alt_mods") && j["alt_mods"].is_array()) {
            for (const auto& m : j["alt_mods"]) {
                if (m.is_object()) {
                    item.altMods.push_back(ParseMod(m));
                }
            }
        }
        if (item.classId >= 0 && item.fileIndex >= 0 && !item.name.empty()) {
            groupSet.insert(item.groupName);
            out.push_back(std::move(item));
        }
    }
    outGroups.assign(groupSet.begin(), groupSet.end());
}

} // namespace

ItemSpawnerLoadResult LoadItemSpawnerConfig(const std::filesystem::path& filePath) {
    ItemSpawnerLoadResult result;

    std::ifstream file(filePath, std::ios::in);
    if (!file.is_open()) {
        result.error = "Failed to open item spawner config file: " + filePath.string();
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

        ParseUtilityArray(root, "gems_infusions", result.data.gemsInfusions);
        ParseUtilityArray(root, "runes", result.data.runes);
        ParseUtilityArray(root, "misc", result.data.misc);
        ParseUtilityArray(root, "maps", result.data.maps);
        ParseUtilityArray(root, "uber_mats", result.data.uberMats);
        ParseUniqueSetArray(root, "uniques", "category", false, result.data.uniques, result.data.uniqueCategories);
        ParseUniqueSetArray(root, "sets", "set_name", true, result.data.sets, result.data.setNames);

        result.ok = true;
    } catch (const std::exception& ex) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + ex.what();
    }

    return result;
}

} // namespace pd2dev
