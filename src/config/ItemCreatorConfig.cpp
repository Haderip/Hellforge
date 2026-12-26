#include "config/ItemCreatorConfig.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include <utility>

namespace pd2dev {

namespace {

ItemModSpec ParseModSpec(const nlohmann::json& j) {
    ItemModSpec mod;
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
    mod.unit = j.value("unit", "");
    mod.propId = j.value("prop_id", -1);
    mod.param = j.value("param", 0);
    mod.rawScale = j.value("raw_scale", 1);
    return mod;
}

AffixDef ParseAffix(const nlohmann::json& j) {
    AffixDef affix;
    affix.id = j.value("id", 0);
    affix.name = j.value("name", "");
    affix.rare = j.value("rare", false);
    affix.level = j.value("level", 1);
    affix.reqLvl = j.value("req_lvl", 1);
    if (j.contains("itypes") && j["itypes"].is_array()) {
        for (const auto& t : j["itypes"]) {
            if (t.is_string()) {
                affix.itypes.push_back(t.get<std::string>());
            }
        }
    }
    if (j.contains("etypes") && j["etypes"].is_array()) {
        for (const auto& t : j["etypes"]) {
            if (t.is_string()) {
                affix.etypes.push_back(t.get<std::string>());
            }
        }
    }
    if (j.contains("mods") && j["mods"].is_array()) {
        for (const auto& m : j["mods"]) {
            if (m.is_object()) {
                affix.mods.push_back(ParseModSpec(m));
            }
        }
    }
    return affix;
}

bool HasAnyIntersection(
    const std::vector<std::string>& a,
    const std::vector<std::string>& b) {
    for (const auto& s1 : a) {
        for (const auto& s2 : b) {
            if (s1 == s2) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

ItemCreatorLoadResult LoadItemCreatorConfig(const std::filesystem::path& filePath) {
    ItemCreatorLoadResult result;

    std::ifstream file(filePath, std::ios::in);
    if (!file.is_open()) {
        result.error = "Failed to open item creator config file: " + filePath.string();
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

        if (root.contains("categories") && root["categories"].is_array()) {
            for (const auto& catJson : root["categories"]) {
                if (!catJson.is_object()) {
                    continue;
                }
                ItemCategoryDef cat;
                cat.id = catJson.value("id", "");
                cat.displayName = catJson.value("display_name", cat.id);
                if (catJson.contains("items") && catJson["items"].is_array()) {
                    for (const auto& itemJson : catJson["items"]) {
                        if (!itemJson.is_object()) {
                            continue;
                        }
                        BaseItemDef item;
                        item.classId = itemJson.value("class_id", -1);
                        item.code = itemJson.value("code", "");
                        item.name = itemJson.value("name", item.code);
                        item.itemType = itemJson.value("item_type", "");
                        if (itemJson.contains("equiv_types") && itemJson["equiv_types"].is_array()) {
                            for (const auto& eq : itemJson["equiv_types"]) {
                                if (eq.is_string()) {
                                    item.equivTypes.push_back(eq.get<std::string>());
                                }
                            }
                        }
                        item.minDmg = itemJson.value("min_dmg", 0);
                        item.maxDmg = itemJson.value("max_dmg", 0);
                        item.twoHandMinDmg = itemJson.value("twohand_min_dmg", 0);
                        item.twoHandMaxDmg = itemJson.value("twohand_max_dmg", 0);
                        item.minAc = itemJson.value("min_ac", 0);
                        item.maxAc = itemJson.value("max_ac", 0);
                        item.reqStr = itemJson.value("req_str", 0);
                        item.reqDex = itemJson.value("req_dex", 0);
                        item.reqLvl = itemJson.value("req_lvl", 0);
                        item.maxSockets = itemJson.value("max_sockets", 0);
                        item.invFile = itemJson.value("invfile", "");
                        item.durability = itemJson.value("durability", 0);
                        item.noDurability = itemJson.value("no_durability", false);
                        cat.items.push_back(std::move(item));
                        ++result.data.totalBaseItems;
                    }
                }
                if (!cat.items.empty()) {
                    result.data.categories.push_back(std::move(cat));
                }
            }
        }

        if (root.contains("craft_recipes") && root["craft_recipes"].is_array()) {
            for (const auto& recJson : root["craft_recipes"]) {
                if (!recJson.is_object()) {
                    continue;
                }
                CraftRecipeDef rec;
                rec.id = recJson.value("id", "");
                rec.craftType = recJson.value("craft_type", "");
                rec.itemType = recJson.value("item_type", "");
                if (recJson.contains("mods") && recJson["mods"].is_array()) {
                    for (const auto& m : recJson["mods"]) {
                        if (m.is_object()) {
                            rec.mods.push_back(ParseModSpec(m));
                        }
                    }
                }
                result.data.craftRecipes.push_back(std::move(rec));
            }
        }

        if (root.contains("prefixes") && root["prefixes"].is_array()) {
            for (const auto& p : root["prefixes"]) {
                if (p.is_object()) {
                    result.data.prefixes.push_back(ParseAffix(p));
                }
            }
        }

        if (root.contains("suffixes") && root["suffixes"].is_array()) {
            for (const auto& s : root["suffixes"]) {
                if (s.is_object()) {
                    result.data.suffixes.push_back(ParseAffix(s));
                }
            }
        }

        if (root.contains("ctc_triggers") && root["ctc_triggers"].is_array()) {
            for (const auto& t : root["ctc_triggers"]) {
                if (t.is_object()) {
                    CtcTriggerDef trig;
                    trig.code = t.value("code", "");
                    trig.label = t.value("label", trig.code);
                    trig.propId = t.value("prop_id", -1);
                    if (trig.propId >= 0) {
                        result.data.ctcTriggers.push_back(std::move(trig));
                    }
                }
            }
        }

        if (root.contains("ctc_skills") && root["ctc_skills"].is_array()) {
            for (const auto& s : root["ctc_skills"]) {
                if (s.is_object()) {
                    CtcSkillDef sk;
                    sk.id = s.value("id", 0);
                    sk.name = s.value("name", "");
                    if (!sk.name.empty()) {
                        result.data.ctcSkills.push_back(std::move(sk));
                    }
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

bool IsAffixEligibleForItem(const AffixDef& affix, const BaseItemDef& item, bool forRareOrCrafted) {
    if (forRareOrCrafted && !affix.rare) {
        return false;
    }
    if (!HasAnyIntersection(affix.itypes, item.equivTypes)) {
        return false;
    }
    if (!affix.etypes.empty() && HasAnyIntersection(affix.etypes, item.equivTypes)) {
        return false;
    }
    return true;
}

const CraftRecipeDef* FindCraftRecipeForItem(
    const ItemCreatorConfigData& cfg,
    const std::string& craftType,
    const BaseItemDef& item) {
    for (const auto& rec : cfg.craftRecipes) {
        if (rec.craftType != craftType) {
            continue;
        }
        for (const auto& eq : item.equivTypes) {
            if (eq == rec.itemType) {
                return &rec;
            }
        }
    }
    return nullptr;
}

std::vector<std::string> GetCraftTypeNames(const ItemCreatorConfigData& cfg) {
    std::set<std::string> names;
    for (const auto& rec : cfg.craftRecipes) {
        if (!rec.craftType.empty()) {
            names.insert(rec.craftType);
        }
    }
    return std::vector<std::string>(names.begin(), names.end());
}

} // namespace pd2dev
