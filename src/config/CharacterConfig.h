#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pd2dev {

struct ClassSkillDef {
    int id = -1;
    std::string name;
    int page = 1; // 1..3
    int row = 1;  // 1..6
    int col = 1;  // 1..3
};

struct CharacterClassDef {
    int id = -1;
    std::string code;
    std::string name;
    std::vector<std::string> tabNames; // 3 skill tree names
    std::vector<ClassSkillDef> skills;
};

struct CharacterConfigData {
    int schemaVersion = 0;
    std::string pd2Season;
    std::vector<CharacterClassDef> classes;
    std::vector<uint32_t> experienceTable; // index 0 = lvl 1 (0), index 98 = lvl 99
};

struct CharacterLoadResult {
    bool ok = false;
    std::string error;
    CharacterConfigData data;
};

CharacterLoadResult LoadCharacterConfig(const std::filesystem::path& filePath);

} // namespace pd2dev
