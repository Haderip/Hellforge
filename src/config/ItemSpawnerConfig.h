#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pd2dev {

struct SpawnerModSpec {
    std::string code;
    std::string stat;
    int minVal = 0;
    int maxVal = 0;
    int unlockedMin = 0;
    int unlockedMax = 0;
    std::string unit;
    int propId = -1;
    int param = 0;
    int rawScale = 1;
    bool isCtc = false;
    bool isCharged = false;
    std::string skillName;
    std::string trigger;
};

struct UtilityItemDef {
    int classId = -1;
    std::string code;
    std::string name;
    std::string invFile;
    int reqLvl = 0;
    bool stackable = false;
    int maxStack = 1;
};

struct UniqueSetItemDef {
    int fileIndex = -1;
    std::string name;
    std::string groupName; // category (for Uniques) or set_name (for Sets)
    std::string baseName;
    std::string code;
    int classId = -1;
    std::string invFile;
    int reqLvl = 0;
    int minDmg = 0;
    int maxDmg = 0;
    int minAc = 0;
    int maxAc = 0;
    int durability = 0;
    bool noDurability = false;
    bool isSet = false;
    std::vector<SpawnerModSpec> mods;
    int altFileIndex = -1; // Level-Up variant for grouped Rainbow Facets
    std::vector<SpawnerModSpec> altMods;
};

struct ItemSpawnerConfigData {
    int schemaVersion = 0;
    std::string pd2Season;
    std::vector<UtilityItemDef> gemsInfusions;
    std::vector<UtilityItemDef> runes;
    std::vector<UtilityItemDef> misc;
    std::vector<UtilityItemDef> maps;
    std::vector<UtilityItemDef> uberMats;
    std::vector<UniqueSetItemDef> uniques;
    std::vector<UniqueSetItemDef> sets;
    std::vector<std::string> uniqueCategories;
    std::vector<std::string> setNames;
};

struct ItemSpawnerLoadResult {
    bool ok = false;
    std::string error;
    ItemSpawnerConfigData data;
};

ItemSpawnerLoadResult LoadItemSpawnerConfig(const std::filesystem::path& filePath);

} // namespace pd2dev
