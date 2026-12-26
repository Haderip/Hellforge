#include "config/CorruptionConfig.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>
#include <utility>

namespace pd2dev {

CorruptionLoadResult LoadCorruptionConfig(const std::filesystem::path& filePath) {
    CorruptionLoadResult result;

    std::ifstream file(filePath, std::ios::in);
    if (!file.is_open()) {
        result.error = "Failed to open corruption config file: " + filePath.string();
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

        if (root.contains("pd2_season") && root["pd2_season"].is_string()) {
            result.data.pd2Season = root["pd2_season"].get<std::string>();
        }
        if (root.contains("notes") && root["notes"].is_string()) {
            result.data.notes = root["notes"].get<std::string>();
        }

        if (!root.contains("pools") || !root["pools"].is_array()) {
            result.error = "Missing or invalid array field: pools.";
            return result;
        }

        for (std::size_t i = 0; i < root["pools"].size(); ++i) {
            const auto& poolJson = root["pools"][i];
            if (!poolJson.is_object()) {
                std::ostringstream oss;
                oss << "Pool entry at index " << i << " must be an object.";
                result.error = oss.str();
                return result;
            }
            if (!poolJson.contains("id") || !poolJson["id"].is_string()) {
                std::ostringstream oss;
                oss << "Pool entry at index " << i << " is missing string field: id.";
                result.error = oss.str();
                return result;
            }
            if (!poolJson.contains("outcomes") || !poolJson["outcomes"].is_array()) {
                std::ostringstream oss;
                oss << "Pool '" << poolJson["id"].get<std::string>() << "' is missing array field: outcomes.";
                result.error = oss.str();
                return result;
            }

            CorruptionPool pool;
            pool.id = poolJson["id"].get<std::string>();
            pool.displayName = poolJson.value("display_name", pool.id);

            if (poolJson.contains("item_categories") && poolJson["item_categories"].is_array()) {
                for (const auto& cat : poolJson["item_categories"]) {
                    if (cat.is_string()) {
                        pool.itemCategories.push_back(cat.get<std::string>());
                    }
                }
            }
            if (poolJson.contains("item_type_ids") && poolJson["item_type_ids"].is_array()) {
                for (const auto& typeId : poolJson["item_type_ids"]) {
                    if (typeId.is_number_integer()) {
                        pool.itemTypeIds.push_back(typeId.get<int>());
                    }
                }
            }
            pool.requireUnique = poolJson.value("require_unique", false);

            for (std::size_t j = 0; j < poolJson["outcomes"].size(); ++j) {
                const auto& outcomeJson = poolJson["outcomes"][j];
                if (!outcomeJson.is_object()) {
                    std::ostringstream oss;
                    oss << "Outcome " << j << " in pool '" << pool.id << "' must be an object.";
                    result.error = oss.str();
                    return result;
                }
                if (!outcomeJson.contains("id") || !outcomeJson["id"].is_string() ||
                    !outcomeJson.contains("label") || !outcomeJson["label"].is_string()) {
                    std::ostringstream oss;
                    oss << "Outcome " << j << " in pool '" << pool.id << "' must contain string fields 'id' and 'label'.";
                    result.error = oss.str();
                    return result;
                }

                CorruptionOutcome outcome;
                outcome.id = outcomeJson["id"].get<std::string>();
                outcome.label = outcomeJson["label"].get<std::string>();
                outcome.corruptId = outcomeJson.value("corrupt_id", -1);
                outcome.cubeValue = outcomeJson.value("cube_value", 0);
                outcome.cubeValueSock = outcomeJson.value("cube_value_sock", 0);
                outcome.cubeValueWhite = outcomeJson.value("cube_value_white", 0);
                outcome.isSockets = outcomeJson.value("is_sockets", false);
                outcome.isBrick = outcomeJson.value("is_brick", false);
                outcome.modPlaceholder = outcomeJson.value("mod_placeholder", "");

                if (outcomeJson.contains("rolls")) {
                    if (!outcomeJson["rolls"].is_array()) {
                        std::ostringstream oss;
                        oss << "Field 'rolls' in outcome '" << outcome.id << "' must be an array.";
                        result.error = oss.str();
                        return result;
                    }
                    for (std::size_t k = 0; k < outcomeJson["rolls"].size(); ++k) {
                        const auto& rollJson = outcomeJson["rolls"][k];
                        if (!rollJson.is_object() ||
                            !rollJson.contains("stat") || !rollJson["stat"].is_string() ||
                            !rollJson.contains("min") || !rollJson["min"].is_number_integer() ||
                            !rollJson.contains("max") || !rollJson["max"].is_number_integer()) {
                            std::ostringstream oss;
                            oss << "Roll " << k << " in outcome '" << outcome.id
                                << "' must contain string 'stat' and integer 'min'/'max'.";
                            result.error = oss.str();
                            return result;
                        }

                        CorruptionRoll roll;
                        roll.stat = rollJson["stat"].get<std::string>();
                        roll.minVal = rollJson["min"].get<int>();
                        roll.maxVal = rollJson["max"].get<int>();
                        if (roll.maxVal < roll.minVal) {
                            std::swap(roll.minVal, roll.maxVal);
                        }
                        roll.unlockedMin = rollJson.value("unlocked_min", roll.minVal);
                        roll.unlockedMax = rollJson.value("unlocked_max", roll.maxVal);
                        if (roll.unlockedMax < roll.unlockedMin) {
                            std::swap(roll.unlockedMin, roll.unlockedMax);
                        }
                        if (rollJson.contains("unit") && rollJson["unit"].is_string()) {
                            roll.unit = rollJson["unit"].get<std::string>();
                        }
                        roll.propId = rollJson.value("prop_id", -1);
                        roll.rawScale = rollJson.value("raw_scale", 1);
                        roll.rawFixed = rollJson.value("raw_fixed", 0);

                        outcome.rolls.push_back(std::move(roll));
                    }
                }

                pool.outcomes.push_back(std::move(outcome));
                ++result.data.totalOutcomes;
            }

            result.data.pools.push_back(std::move(pool));
        }

        result.ok = true;
    } catch (const std::exception& ex) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + ex.what();
    }

    return result;
}

} // namespace pd2dev
