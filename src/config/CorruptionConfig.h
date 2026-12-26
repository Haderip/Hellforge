#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pd2dev {

struct CorruptionRoll {
    std::string stat;
    int minVal = 0;
    int maxVal = 0;
    int unlockedMin = 0;
    int unlockedMax = 0;
    std::string unit;
    int propId = -1;
    int rawScale = 1;
    int rawFixed = 0;
};

struct CorruptionOutcome {
    std::string id;
    std::string label;
    std::vector<CorruptionRoll> rolls;
    int corruptId = -1;
    int cubeValue = 0;
    int cubeValueSock = 0;
    int cubeValueWhite = 0;
    bool isSockets = false;
    bool isBrick = false;
    std::string modPlaceholder;
};

struct CorruptionPool {
    std::string id;
    std::string displayName;
    std::vector<std::string> itemCategories;
    std::vector<int> itemTypeIds;
    bool requireUnique = false;
    std::vector<CorruptionOutcome> outcomes;
};

struct CorruptionConfigData {
    int schemaVersion = 0;
    std::string pd2Season;
    std::string notes;
    std::vector<CorruptionPool> pools;
    std::size_t totalOutcomes = 0;
};

struct CorruptionLoadResult {
    bool ok = false;
    std::string error;
    CorruptionConfigData data;
};

CorruptionLoadResult LoadCorruptionConfig(const std::filesystem::path& filePath);

} // namespace pd2dev
