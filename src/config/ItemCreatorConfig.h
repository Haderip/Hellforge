#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pd2dev {

struct ItemModSpec {
    std::string code;
    std::string stat;
    int minVal = 0;
    int maxVal = 0;
    std::string unit;
    int propId = -1;
    int param = 0;
    int rawScale = 1;
    bool isCtc = false;
    bool isCharged = false;
    std::string skillName;
    std::string trigger;
};

struct BaseItemDef {
    int classId = -1;
    std::string code;
    std::string name;
    std::string itemType;
    std::vector<std::string> equivTypes;
    int minDmg = 0;
    int maxDmg = 0;
    int twoHandMinDmg = 0;
    int twoHandMaxDmg = 0;
    int minAc = 0;
    int maxAc = 0;
    int reqStr = 0;
    int reqDex = 0;
    int reqLvl = 0;
    int maxSockets = 0;
    std::string invFile;
    int durability = 0;
    bool noDurability = false;
};

struct ItemCategoryDef {
    std::string id;
    std::string displayName;
    std::vector<BaseItemDef> items;
};

struct CraftRecipeDef {
    std::string id;
    std::string craftType;
    std::string itemType;
    std::vector<ItemModSpec> mods;
};

struct AffixDef {
    int id = 0;
    std::string name;
    bool rare = false;
    int level = 1;
    int reqLvl = 1;
    std::vector<std::string> itypes;
    std::vector<std::string> etypes;
    std::vector<ItemModSpec> mods;
};

struct CtcTriggerDef {
    std::string code;
    std::string label;
    int propId = -1;
};

struct CtcSkillDef {
    int id = 0;
    std::string name;
};

struct ItemCreatorConfigData {
    int schemaVersion = 0;
    std::string pd2Season;
    std::vector<ItemCategoryDef> categories;
    std::vector<CraftRecipeDef> craftRecipes;
    std::vector<AffixDef> prefixes;
    std::vector<AffixDef> suffixes;
    std::vector<CtcTriggerDef> ctcTriggers;
    std::vector<CtcSkillDef> ctcSkills;
    std::size_t totalBaseItems = 0;
};

struct ItemCreatorLoadResult {
    bool ok = false;
    std::string error;
    ItemCreatorConfigData data;
};

ItemCreatorLoadResult LoadItemCreatorConfig(const std::filesystem::path& filePath);

// Returns true if an affix is eligible for the given base item and rarity.
bool IsAffixEligibleForItem(const AffixDef& affix, const BaseItemDef& item, bool forRareOrCrafted);

// Finds the craft recipe matching craftType (e.g. "Blood") and base item's equiv types.
const CraftRecipeDef* FindCraftRecipeForItem(
    const ItemCreatorConfigData& cfg,
    const std::string& craftType,
    const BaseItemDef& item);

// Returns sorted distinct craft type names (e.g. Blood, Bountiful, Brilliant, Caster, ...).
std::vector<std::string> GetCraftTypeNames(const ItemCreatorConfigData& cfg);

} // namespace pd2dev
