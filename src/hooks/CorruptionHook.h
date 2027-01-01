#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace pd2dev::CorruptionHook {

struct ArmedRoll {
    int propId = -1;
    int rawValue = 0;
};

struct CursorItemState {
    bool inGame = false;
    bool hasCursorItem = false;
    bool isLocked = false;
    bool isDesecrated = false;
    bool isSocketed = false;
};

struct DirectCorruptRequest {
    std::string summary;
    std::string statsSummary;
    std::string poolName;
    std::vector<int> allowedItemTypeIds;
    bool requireUnique = false;
    bool allowBaseMismatch = false;
    bool isDesecration = false;
    int corruptId = -1;
    bool isSockets = false;
    bool lockCorruption = true;
    std::vector<ArmedRoll> rolls;
};

struct ItemModApply {
    int propId = -1;
    int param = 0;
    int rawValue = 0;
    int rawMax = 0;
    bool useDistinctMinMax = false;
};

struct ItemRollRequest {
    int classId = -1;
    int quality = 2; // 1=Low, 2=Normal, 3=Superior, 4=Magic, 5=Set, 6=Rare, 7=Unique, 8=Crafted
    int fileIndex = -1; // UniqueItems.txt / SetItems.txt index when spawning a specific Unique or Set
    int quantity = 0;   // Stack count for stackable items (0 = default)
    int itemLevel = 85;
    bool identified = false;
    bool ethereal = false;
    int sockets = 0;
    bool cheatOverrideAffixes = false;
    std::string summary;
    std::vector<ItemModApply> extraMods;
};

enum class QuestRewardType {
    DenSkill = 0,     // +1 Skill Point
    RadamentSkill,    // +1 Skill Point
    GoldenBirdLife,   // +20 Max Life
    LamEsenStats,     // +5 Stat Points
    IzualSkills,      // +2 Skill Points
    AnyaResist,       // +10 All Resistances
    AllOneDifficulty, // All of the above once
};

struct PerLevelModDef {
    const char* key;
    const char* label;
    const char* unit;
    int statId; // -1 = All Resist (stats 39, 41, 43, 45)
    int valShift = 0; // 8 for Flat Life (7) and Flat Mana (9)
};

constexpr std::size_t kPerLevelModCount = 75;
const std::array<PerLevelModDef, kPerLevelModCount>& GetPerLevelModDefs();

struct PerLevelSettings {
    double statsPerLevel = 5.0;
    double skillsPerLevel = 1.0;
    std::array<double, kPerLevelModCount> mods{};
    std::array<int, kPerLevelModCount> flatBonuses{};
    bool cannotBeFrozen = false;
    bool preventMonsterHeal = false;
};

struct CharacterSnapshot {
    bool inGame = false;
    int classId = -1;
    int currentDifficulty = 0; // 0=Normal, 1=Nightmare, 2=Hell
    int currentAct = 0;        // 0=Act 1 .. 4=Act 5
    bool inTown = false;
    int strength = 0;
    int dexterity = 0;
    int energy = 0;
    int vitality = 0;
    int level = 1;
    uint32_t experience = 0;
    int statPoints = 0;
    int skillPoints = 0;
    std::vector<std::pair<int, int>> skills; // (skillId, baseLevel)
    std::array<std::array<bool, 42>, 3> quests{};
    std::array<uint64_t, 3> waypoints{};
};

struct CharacterStatsRequest {
    int strength = 0;
    int dexterity = 0;
    int energy = 0;
    int vitality = 0;
    int level = 1;
    uint32_t experience = 0;
    int statPoints = 0;
    int skillPoints = 0;
    bool updateExpBounds = false;
    uint32_t lastExp = 0;
    uint32_t nextExp = 0;
};

// Resolves D2Common helpers and hooks D2Game.dll+0x02CA20 via MinHook.
bool Install();

// Disables and removes hooks (does not call MH_Uninitialize; RenderHook owns that).
void Uninstall(bool processTerminating);

// Direct cursor-item corruption (executed safely on the D2Game server tick thread).
bool IsDirectSupported();
bool ArmCursor(const DirectCorruptRequest& request);
void DisarmCursor();
bool IsCursorArmed();
std::string GetCursorArmedSummary();
std::string GetCursorArmedStatsSummary();
bool IsCursorArmedDesecration();
std::string GetCursorArmedPoolName();
CursorItemState GetCursorItemState();
std::string GetLastDirectResult();
bool IsLastDirectResultError();

// Item creator / roller (executed safely on the D2Game server tick thread).
bool IsItemRollSupported();
bool QueueItemRoll(const ItemRollRequest& request);
std::string GetLastItemRollResult();
bool IsLastItemRollError();

// Character editor (executed safely on the D2Game server tick thread).
bool IsRespecSupported();
CharacterSnapshot GetCharacterSnapshot();
bool QueueRespec();
bool QueueApplyStats(const CharacterStatsRequest& request);
bool QueueApplySkills(const std::vector<std::pair<int, int>>& skills);
bool QueueApplyQuests(int difficulty, const std::array<bool, 42>& completed);
bool QueueCompleteAllQuests(int difficulty); // 0..2 = single diff, -1 = all difficulties
bool QueueGrantQuestReward(QuestRewardType reward);
bool QueueGrantQuestRewardsMask(uint32_t mask); // bits 0..5 = Den, Radament, GoldenBird, LamEsen, Izual, Anya
bool QueueApplyWaypoints(int difficulty, uint64_t mask);
void SetPerLevelSettings(const PerLevelSettings& settings);
PerLevelSettings GetPerLevelSettings();
std::string GetLastCharacterResult();
bool IsLastCharacterError();

// Teleports & boss spawner (executed safely on the server tick thread).
bool IsPortalsSupported();
bool IsUberPortalsSupported();
bool IsSpawnBossSupported();
bool QueueTeleportToTown(int townLevelId, const std::string& label, int preTownLevelId = 0);
bool QueueOpenUberPortal(int destLevelId, int tier, const std::string& label);
bool QueueSpawnBoss(int monsterId, const std::string& label);
std::string GetLastPortalResult();
bool IsLastPortalError();

bool IsInstalled();

} // namespace pd2dev::CorruptionHook
