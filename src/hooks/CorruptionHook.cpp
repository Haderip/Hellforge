#include "hooks/CorruptionHook.h"
#include "core/Logger.h"

#include <Windows.h>
#include <MinHook.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace pd2dev::CorruptionHook {

namespace {

// Verified D2Common.dll ordinals (1.13c / PD2 Season 14)
constexpr int32_t kOrdAssignSkill = 10008;
constexpr int32_t kOrdInventoryUpdateItem = 10050;
constexpr int32_t kOrdUnitsSetUpdateFlag = 10201;
constexpr int32_t kOrdAddUnitStat = 10551;
constexpr int32_t kOrdGetUnitBaseStat = 10587;
constexpr int32_t kOrdSetUnitStat = 10887;
constexpr int32_t kOrdItemsAssignProperty = 10914;
constexpr int32_t kOrdGetPlayerData = 10920;
constexpr int32_t kOrdGetUnitStatSigned = 10973;
constexpr int32_t kOrdInventoryGetCursorItem = 11017;
constexpr int32_t kOrdItemsGetItemType = 11088;

// Verified D2Game.dll RVAs and prologues (timestamp 0x4B95C6B2)
constexpr std::uintptr_t kRvaCreateItem = 0x011490;
constexpr std::uintptr_t kRvaGameTick = 0x02CA20;
constexpr std::uintptr_t kRvaSendQuestLog = 0x035640;
constexpr std::uintptr_t kRvaSendStatPacket = 0x08BD00;
constexpr std::uintptr_t kRvaSendItemPacket = 0x08D3D0;
constexpr std::uintptr_t kRvaSendSkillPacket = 0x08D5F0;
constexpr std::uintptr_t kRvaTeleportToLevel = 0x09E170;
constexpr std::uintptr_t kRvaResetSkills = 0x0A1280;
constexpr std::uintptr_t kRvaResetStats = 0x0D29F0;
constexpr std::uintptr_t kRvaSyncInventory = 0x0D51A0;
constexpr std::uintptr_t kRvaTeleportToXY = 0x0E19C0;
constexpr std::uintptr_t kRvaRespecFinish = 0x0EAF80;
constexpr std::uintptr_t kRvaSpawnMonster = 0x0EF650;
constexpr std::array<uint8_t, 15> kCreateItemPrologue = {
    0x55, 0x8B, 0x6C, 0x24, 0x0C, 0x57, 0x8B, 0x7C, 0x24, 0x0C, 0x8B, 0x47, 0x70, 0x85, 0xC0
};
constexpr std::array<uint8_t, 11> kGameTickPrologue = {
    0x83, 0xEC, 0x28, 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x34, 0x56, 0x57
};
constexpr std::array<uint8_t, 10> kSyncInventoryPrologue = {
    0x83, 0xEC, 0x30, 0x55, 0x8B, 0x6C, 0x24, 0x3C, 0x85, 0xED
};
constexpr std::array<uint8_t, 12> kSendItemPacketPrologue = {
    0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC, 0x04, 0x01, 0x00, 0x00
};
constexpr std::array<uint8_t, 10> kResetStatsPrologue = {
    0x83, 0xEC, 0x08, 0x55, 0x8B, 0x6C, 0x24, 0x10, 0x85, 0xED
};
constexpr std::array<uint8_t, 10> kResetSkillsPrologue = {
    0x83, 0xEC, 0x08, 0x56, 0x57, 0x8B, 0xF0, 0x33, 0xFF, 0x3B
};
constexpr std::array<uint8_t, 10> kRespecFinishPrologue = {
    0x56, 0x8B, 0xF0, 0x85, 0xF6, 0x0F, 0x84, 0xD4, 0x00, 0x00
};
constexpr std::array<uint8_t, 10> kSendStatPacketPrologue = {
    0x83, 0xEC, 0x08, 0x66, 0x81, 0xFA, 0xFF, 0x00, 0x72, 0x1F
};
constexpr std::array<uint8_t, 10> kSendSkillPacketPrologue = {
    0x83, 0xEC, 0x0C, 0x85, 0xF6, 0x57, 0x8B, 0xF8, 0x74, 0x6C
};
constexpr std::array<uint8_t, 10> kSendQuestLogPrologue = {
    0x83, 0xEC, 0x58, 0x53, 0x8B, 0x5C, 0x24, 0x60, 0x55, 0x8B
};
constexpr std::array<uint8_t, 10> kTeleportToLevelPrologue = {
    0x83, 0xEC, 0x0C, 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x18, 0x56
};
constexpr std::array<uint8_t, 10> kSpawnMonsterPrologue = {
    0x83, 0xEC, 0x28, 0x89, 0x4C, 0x24, 0x0C, 0x8B, 0x4C, 0x24
};
constexpr std::array<uint8_t, 10> kTeleportToXYPrologue = {
    0x83, 0xEC, 0x2C, 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x3C, 0x85
};
constexpr std::uintptr_t kPd2RvaCreatePortal = 0x38A370;
constexpr std::uintptr_t kPd2RvaRegisterPortal = 0x38A6F0;
constexpr std::array<uint8_t, 6> kPd2CreatePortalPrologue = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x24
};
constexpr std::array<uint8_t, 6> kPd2RegisterPortalPrologue = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34
};
constexpr uint32_t kItemActionCursorUpdate = 0x12;

// Verified property & stat IDs
constexpr int32_t kPropSock = 133;
constexpr int32_t kPropCorrupt = 270;
constexpr int32_t kPropCorruptNum = 271;
constexpr int32_t kPropDesecrate = 425;
constexpr int32_t kPropDesecrateNum = 426;
constexpr int32_t kStatDesecrated = 206;
constexpr int32_t kStatDesecrator = 207;
constexpr int32_t kStatStrength = 0;
constexpr int32_t kStatEnergy = 1;
constexpr int32_t kStatDexterity = 2;
constexpr int32_t kStatVitality = 3;
constexpr int32_t kStatStatPts = 4;
constexpr int32_t kStatNewSkills = 5;
constexpr int32_t kStatHitPoints = 6;
constexpr int32_t kStatMaxHp = 7;
constexpr int32_t kStatMana = 8;
constexpr int32_t kStatMaxMana = 9;
constexpr int32_t kStatStamina = 10;
constexpr int32_t kStatMaxStamina = 11;
constexpr int32_t kStatLevel = 12;
constexpr int32_t kStatExperience = 13;
constexpr int32_t kStatLastExp = 29;
constexpr int32_t kStatNextExp = 30;
constexpr int32_t kStatFireResist = 39;
constexpr int32_t kStatLightResist = 41;
constexpr int32_t kStatColdResist = 43;
constexpr int32_t kStatPoisonResist = 45;
constexpr int32_t kStatQuantity = 70;
constexpr int32_t kStatCorrupted = 360;
constexpr int32_t kStatCorruptor = 361;

constexpr std::array<PerLevelModDef, kPerLevelModCount> kPerLevelModDefs = {{
    {"frw_per_level", "FRW %", "%", 96},
    {"fcr_per_level", "FCR %", "%", 105},
    {"ias_per_level", "IAS %", "%", 93},
    {"mf_per_level", "MF %", "%", 80},
    {"gf_per_level", "GF %", "%", 79},
    {"exp_per_level", "Experience %", "%", 85},
    {"all_skills_per_level", "All Skills", "", 127},
    {"all_res_per_level", "All Resist", "", -1},
    {"curse_res_per_level", "Curse Res %", "%", 109},
    {"plr_per_level", "Poison Len Red %", "%", 110},
    {"fire_abs_flat_per_level", "Fire Absorb", "", 143},
    {"fire_abs_pct_per_level", "Fire Absorb %", "%", 142},
    {"ltng_abs_flat_per_level", "Light Absorb", "", 145},
    {"ltng_abs_pct_per_level", "Light Absorb %", "%", 144},
    {"cold_abs_flat_per_level", "Cold Absorb", "", 149},
    {"cold_abs_pct_per_level", "Cold Absorb %", "%", 148},
    {"mag_abs_flat_per_level", "Magic Absorb", "", 147},
    {"mag_abs_pct_per_level", "Magic Absorb %", "%", 146},
    {"phys_dr_flat_per_level", "Phys DR Flat", "", 34},
    {"phys_dr_pct_per_level", "Phys DR %", "%", 36},
    {"mag_dr_flat_per_level", "Magic DR Flat", "", 35},
    {"mag_dr_pct_per_level", "Magic DR %", "%", 37},
    {"fire_mastery_per_level", "Fire Mastery %", "%", 329},
    {"ltng_mastery_per_level", "Light Mastery %", "%", 330},
    {"cold_mastery_per_level", "Cold Mastery %", "%", 331},
    {"pois_mastery_per_level", "Poison Mastery %", "%", 332},
    {"mag_mastery_per_level", "Magic Mastery %", "%", 357},
    {"fire_pierce_per_level", "Fire Pierce %", "%", 333},
    {"ltng_pierce_per_level", "Light Pierce %", "%", 334},
    {"cold_pierce_per_level", "Cold Pierce %", "%", 335},
    {"pois_pierce_per_level", "Poison Pierce %", "%", 336},
    {"mag_pierce_per_level", "Magic Pierce %", "%", 358},
    {"ar_flat_per_level", "Attack Rating", "", 19},
    {"def_flat_per_level", "Defense", "", 31},
    {"cb_per_level", "Crushing Blow %", "%", 136},
    {"ds_per_level", "Deadly Strike %", "%", 141},
    {"cs_per_level", "Critical Strike %", "%", 337},
    {"ll_per_level", "Life Leech %", "%", 60},
    {"ml_per_level", "Mana Leech %", "%", 62},
    {"pierce_per_level", "Pierce %", "%", 156},
    {"laek_per_level", "LAEK", "", 86},
    {"maek_per_level", "MAEK", "", 138},
    {"fire_res_per_level", "Fire Resist %", "%", 39},
    {"ltng_res_per_level", "Light Resist %", "%", 41},
    {"cold_res_per_level", "Cold Resist %", "%", 43},
    {"pois_res_per_level", "Poison Resist %", "%", 45},
    {"max_fire_res_per_level", "Max Fire Res %", "%", 40},
    {"max_ltng_res_per_level", "Max Light Res %", "%", 42},
    {"max_cold_res_per_level", "Max Cold Res %", "%", 44},
    {"max_pois_res_per_level", "Max Poison Res %", "%", 46},
    {"fhr_per_level", "FHR %", "%", 99},
    {"fbr_per_level", "FBR %", "%", 102},
    {"block_per_level", "Block Chance %", "%", 20},
    {"flat_life_per_level", "Flat Life", "", 7, 8},
    {"max_life_pct_per_level", "Max Life %", "%", 76},
    {"flat_mana_per_level", "Flat Mana", "", 9, 8},
    {"max_mana_pct_per_level", "Max Mana %", "%", 77},
    {"regen_life_per_level", "Replenish Life", "", 74},
    {"regen_mana_per_level", "Mana Regen %", "%", 27},
    {"ow_per_level", "Open Wounds %", "%", 135},
    {"ed_pct_per_level", "Enhanced Dmg %", "%", 17},
    {"ar_pct_per_level", "Attack Rating %", "%", 119},
    {"min_dmg_per_level", "Flat Min Dmg", "", 21},
    {"max_dmg_per_level", "Flat Max Dmg", "", 22},
    {"dmg_demon_per_level", "Dmg vs Demons %", "%", 121},
    {"dmg_undead_per_level", "Dmg vs Undead %", "%", 122},
    {"ar_demon_per_level", "AR vs Demons", "", 123},
    {"ar_undead_per_level", "AR vs Undead", "", 124},
    {"max_ds_per_level", "Max Deadly Strike %", "%", 210},
    {"ds_mult_per_level", "DS Multiplier %", "%", 257},
    {"cs_mult_per_level", "CS Multiplier %", "%", 256},
    {"cb_eff_per_level", "CB Efficiency %", "%", 268},
    {"loh_per_level", "Life on Hit", "", 424},
    {"vendor_prices_per_level", "Vendor Prices -%", "%", 87},
    {"light_radius_per_level", "Light Radius", "", 89},
}};

constexpr uint32_t kUnitTypePlayer = 0;
constexpr uint32_t kUnitTypeItem = 4;
constexpr uint32_t kItemFlagIdentified = 0x10;
constexpr uint32_t kItemFlagSocketed = 0x800;
constexpr uint32_t kItemFlagEthereal = 0x00400000;

#pragma pack(push, 1)
struct D2PropertyStrc {
    int32_t nProperty;
    int32_t nLayer;
    int32_t nMin;
    int32_t nMax;
};

struct D2ItemDropStrc {
    void* pUnit;             // +0x00
    uint32_t dwSeed;         // +0x04
    void* pGame;             // +0x08
    int32_t nItemLevel;      // +0x0C
    uint32_t dwUnk10;        // +0x10
    int32_t nId;             // +0x14 (D2ItemsTxt classId)
    int32_t nSpawnType;      // +0x18 (3 = ground)
    int32_t nX;              // +0x1C
    int32_t nY;              // +0x20
    void* pRoom;             // +0x24
    uint16_t wUnitInitFlags; // +0x28 (1)
    uint16_t wItemFormat;    // +0x2A (*(uint16_t*)(pGame + 0x78))
    int32_t bForce;          // +0x2C
    int32_t nQuality;        // +0x30 (1=Low,2=Normal,3=Sup,4=Magic,5=Set,6=Rare,7=Unique,8=Crafted)
    int32_t nQuantity;       // +0x34
    int32_t nMinDur;         // +0x38
    int32_t nMaxDur;         // +0x3C
    uint32_t dwUnk40;        // +0x40
    uint32_t dwItemFlags;    // +0x44 (0x10 = IFLAG_IDENTIFIED, 0x400000 = IFLAG_ETHEREAL)
    uint32_t dwSeed2;        // +0x48
    uint32_t dwSeed3;        // +0x4C
    uint8_t pad50[0x34];     // +0x50..0x83
};
#pragma pack(pop)

static_assert(sizeof(D2PropertyStrc) == 16, "D2PropertyStrc must be 16 bytes.");
static_assert(sizeof(D2ItemDropStrc) == 0x84, "D2ItemDropStrc must be 0x84 bytes.");

using ItemsAssignPropertyFn = void(__stdcall*)(void* pItem, D2PropertyStrc* pProperty, int bExpansion);
using InventoryGetCursorItemFn = void*(__stdcall*)(void* pInventory);
using GetUnitStatSignedFn = int(__stdcall*)(void* pUnit, int nStat, int nLayer);
using GetUnitBaseStatFn = int(__stdcall*)(void* pUnit, int nStat, int nLayer);
using SetUnitStatFn = void(__stdcall*)(void* pUnit, int nStat, int nValue, int nLayer);
using AddUnitStatFn = void(__stdcall*)(void* pUnit, int nStat, int nValue, int nLayer);
using GetPlayerDataFn = void*(__stdcall*)(void* pPlayer);
using AssignSkillFn = void*(__stdcall*)(void* pPlayer, int nSkillId);
using UnitsSetUpdateFlagFn = void(__stdcall*)(void* pPlayer, int flag);
using ItemsGetItemTypeFn = int(__stdcall*)(void* pItem);
using InventoryUpdateItemFn = void(__stdcall*)(void* pInventory, void* pItem);
using GameTickFn = void(__stdcall*)(void* pGame);
using CreateItemFn = void*(__stdcall*)(void* pGame, D2ItemDropStrc* pDrop, int nUnused);
using SyncInventoryFn = void(__stdcall*)(void* pGame, void* pPlayer, int flag);
using ResetStatsFn = void(__stdcall*)(void* pPlayer);
using SendQuestLogFn = void(__stdcall*)(void* pGame, void* pPlayer);

ItemsAssignPropertyFn g_fnAssignProperty = nullptr;
InventoryGetCursorItemFn g_fnGetCursorItem = nullptr;
GetUnitStatSignedFn g_fnGetUnitStat = nullptr;
GetUnitBaseStatFn g_fnGetUnitBaseStat = nullptr;
SetUnitStatFn g_fnSetUnitStat = nullptr;
AddUnitStatFn g_fnAddUnitStat = nullptr;
GetPlayerDataFn g_fnGetPlayerData = nullptr;
AssignSkillFn g_fnAssignSkill = nullptr;
UnitsSetUpdateFlagFn g_fnSetUpdateFlag = nullptr;
ItemsGetItemTypeFn g_fnGetItemType = nullptr;
InventoryUpdateItemFn g_fnInventoryUpdateItem = nullptr;
GameTickFn g_origGameTick = nullptr;
CreateItemFn g_fnCreateItem = nullptr;
SyncInventoryFn g_fnSyncInventory = nullptr;
void* g_fnSendItemPacket = nullptr;
ResetStatsFn g_fnResetStats = nullptr;
void* g_fnResetSkills = nullptr;
void* g_fnRespecFinish = nullptr;
void* g_fnSendStatPacket = nullptr;
void* g_fnSendSkillPacket = nullptr;
SendQuestLogFn g_fnSendQuestLog = nullptr;
using FnPd2CreatePortal = void*(__fastcall*)(void* pGame, void* pPlayer, int x, int y, int destLevelId, int objectId);
using FnPd2RegisterPortal = int(__fastcall*)(void* pGame, void* pPlayer, void* pPortalObj, int destLevelId, int flag);

void* g_fnTeleportToLevel = nullptr;
void* g_fnTeleportToXY = nullptr;
void* g_fnSpawnMonster = nullptr;
FnPd2CreatePortal g_fnPd2CreatePortal = nullptr;
FnPd2RegisterPortal g_fnPd2RegisterPortal = nullptr;

void CallTeleportToXY(void* fnAddr, void* pGame, void* pPlayer, int x, int y) {
    __asm {
        push 0
        push 0
        push pPlayer
        push pGame
        xor edx, edx
        mov eax, y
        mov ecx, x
        call fnAddr
    }
}

void CallTeleportToLevel(void* fnAddr, void* pPlayer, void* pGame, int destLevelId, int flag) {
    __asm {
        push edi
        push flag
        push pGame
        mov eax, pPlayer
        mov edi, destLevelId
        call fnAddr
        pop edi
    }
}

void* CallSpawnMonster(void* fnAddr, void* pGame, void* pRoom, int x, int y, int monId) {
    void* pMon = nullptr;
    __asm {
        push 0
        push 5
        push y
        push x
        push pRoom
        push pGame
        mov edx, 1
        mov ecx, monId
        call fnAddr
        mov pMon, eax
    }
    return pMon;
}

void CallResetSkills(void* fnAddr, void* pPlayer, void* pGame) {
    __asm {
        push pGame
        mov eax, pPlayer
        call fnAddr
    }
}

void CallRespecFinish(void* fnAddr, void* pPlayer) {
    __asm {
        mov eax, pPlayer
        call fnAddr
    }
}

void CallSendStatPacket(void* fnAddr, void* pClient, uint16_t statId, uint32_t value) {
    __asm {
        mov eax, pClient
        movzx edx, statId
        mov ecx, value
        call fnAddr
    }
}

void CallSendSkillPacket(void* fnAddr, void* pClient, void* pPlayer, uint32_t skillId, uint32_t level, uint32_t clearFlag) {
    __asm {
        push ebx
        push esi
        push clearFlag
        push level
        mov eax, pClient
        mov esi, pPlayer
        mov ebx, skillId
        call fnAddr
        pop esi
        pop ebx
    }
}

void SendItemUpdatePacket(void* fnAddr, void* pClient, void* pItem, uint32_t action) {
    __asm {
        push ebx
        push esi
        push 0
        push 0
        push action
        mov ebx, pClient
        mov esi, pItem
        call fnAddr
        pop esi
        pop ebx
    }
}

void* g_gameTickTarget = nullptr;
std::atomic<bool> g_installed{false};
std::atomic<bool> g_directSupported{false};
std::atomic<bool> g_itemRollSupported{false};
std::atomic<bool> g_respecSupported{false};
std::atomic<bool> g_portalsSupported{false};
std::atomic<bool> g_uberPortalsSupported{false};
std::atomic<bool> g_spawnBossSupported{false};

std::mutex g_mutex;

// Direct cursor-item corruption state
CursorItemState g_cursorState;
ULONGLONG g_lastTickMs = 0;
std::atomic<bool> g_cursorArmed{false};
DirectCorruptRequest g_cursorArmedRequest;
void* g_prevCursorItem = nullptr;
std::string g_lastDirectResult;
bool g_lastDirectResultIsError = false;

// Item roll / drop state
bool g_hasPendingItemRoll = false;
ItemRollRequest g_pendingItemRoll;
std::string g_lastItemRollResult;
bool g_lastItemRollIsError = false;

// Character editor state
CharacterSnapshot g_charSnapshot;
bool g_pendingRespec = false;
bool g_hasPendingStats = false;
CharacterStatsRequest g_pendingStats;
bool g_hasPendingSkills = false;
std::vector<std::pair<int, int>> g_pendingSkills;
bool g_hasPendingQuests = false;
int g_pendingQuestDiff = 0;
std::array<bool, 42> g_pendingQuestBits{};
bool g_hasPendingCompleteAll = false;
int g_pendingCompleteAllDiff = -1; // -1 = all 3 difficulties
bool g_hasPendingReward = false;
QuestRewardType g_pendingReward = QuestRewardType::DenSkill;
bool g_hasPendingRewardMask = false;
uint32_t g_pendingRewardMask = 0;
bool g_hasPendingWaypoints = false;
int g_pendingWpDiff = 0;
uint64_t g_pendingWpMask = 0;
PerLevelSettings g_perLevelSettings;
void* g_lastPerLevelPlayer = nullptr;
int g_lastPerLevelLvl = 0;
constexpr int32_t kStatPreventHeal = 117;
constexpr int32_t kStatCannotBeFrozen = 153;
std::array<int, kPerLevelModCount> g_appliedPerLevelBonus{};
int g_appliedCbf = 0;
int g_appliedPmh = 0;
std::string g_lastCharResult;
bool g_lastCharIsError = false;

// Teleports & boss spawner state
bool g_hasPendingTeleport = false;
int g_pendingTeleportLevel = 1;
int g_pendingTeleportPreTown = 0;
int g_pendingTeleportDelayTicks = 0;
int g_pendingTeleportNudgeX = 0;
int g_pendingTeleportNudgeY = 0;
int g_pendingTeleportNudgeHops = 0;
bool g_pendingTeleportToTargetXY = false;
int g_pendingTeleportTargetX = 0;
int g_pendingTeleportTargetY = 0;
int g_pendingTeleportTargetHops = 0;
int g_pendingTeleportPostSpawnId = -1;
int g_pendingTeleportPostSpawnX = 0;
int g_pendingTeleportPostSpawnY = 0;
std::string g_pendingTeleportLabel;
bool g_pendingUberPortal = false;
int g_pendingUberLevel = 0;
int g_pendingUberTier = 0;
int g_pendingUberHopsLeft = 0;
std::string g_pendingUberLabel;
bool g_hasPendingSpawnBoss = false;
int g_pendingSpawnBossId = -1;
std::string g_pendingSpawnBossLabel;
std::string g_lastPortalResult;
bool g_lastPortalIsError = false;

std::string FormatPtrHex(std::uintptr_t value) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << value;
    return oss.str();
}

void ReadItemMeta(void* pItem, bool& isItem, uint32_t& quality, uint32_t& flags) {
    isItem = false;
    quality = 0;
    flags = 0;
    if (!pItem) {
        return;
    }

    const auto* base = static_cast<const uint8_t*>(pItem);
    const uint32_t unitType = *reinterpret_cast<const uint32_t*>(base + 0x00);
    if (unitType != kUnitTypeItem) {
        return;
    }

    const auto* itemData = *reinterpret_cast<const uint8_t* const*>(base + 0x14);
    if (!itemData) {
        return;
    }

    isItem = true;
    quality = *reinterpret_cast<const uint32_t*>(itemData + 0x00);
    flags = *reinterpret_cast<const uint32_t*>(itemData + 0x18);
}

bool IsPlayerInTown(const uint8_t* playerBytes) {
    if (!playerBytes) return false;
    const auto* dynPath = *reinterpret_cast<const uint8_t* const*>(playerBytes + 0x2C);
    if (!dynPath) return false;
    const auto* pRoom = *reinterpret_cast<const uint8_t* const*>(dynPath + 0x1C);
    if (!pRoom) return false;
    const auto* pRoom2 = *reinterpret_cast<const uint8_t* const*>(pRoom + 0x10);
    if (!pRoom2) return false;
    const auto* pLevel = *reinterpret_cast<const uint8_t* const*>(pRoom2 + 0x58);
    if (!pLevel) return false;
    const uint32_t levelId = *reinterpret_cast<const uint32_t*>(pLevel + 0x1D0);
    return levelId == 1 || levelId == 40 || levelId == 75 || levelId == 103 || levelId == 109;
}

void __stdcall HookedGameTick(void* pGame) {
    if (g_origGameTick) {
        g_origGameTick(pGame);
    }

    if (!pGame || !g_fnGetCursorItem || !g_fnGetUnitStat || !g_fnAssignProperty) {
        return;
    }

    const auto* gameBytes = static_cast<const uint8_t*>(pGame);
    const auto* clientBytes = *reinterpret_cast<const uint8_t* const*>(gameBytes + 0x88);
    if (!clientBytes) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorState = {};
        g_charSnapshot = {};
        g_prevCursorItem = nullptr;
        g_lastTickMs = ::GetTickCount64();
        return;
    }

    void* pPlayer = *reinterpret_cast<void* const*>(clientBytes + 0x174);
    if (!pPlayer) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorState = {};
        g_charSnapshot = {};
        g_prevCursorItem = nullptr;
        g_lastPerLevelPlayer = nullptr;
        g_lastPerLevelLvl = 0;
        g_appliedPerLevelBonus = {};
        g_appliedCbf = 0;
        g_appliedPmh = 0;
        g_lastTickMs = ::GetTickCount64();
        return;
    }

    const auto* playerBytes = static_cast<const uint8_t*>(pPlayer);
    const uint32_t playerType = *reinterpret_cast<const uint32_t*>(playerBytes + 0x00);
    void* pInventory = *reinterpret_cast<void* const*>(playerBytes + 0x60);
    if (playerType != kUnitTypePlayer || !pInventory) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorState = {};
        g_charSnapshot = {};
        g_prevCursorItem = nullptr;
        g_lastTickMs = ::GetTickCount64();
        return;
    }

    auto readBaseStat = [&](int statId) -> int {
        if (g_fnGetUnitBaseStat) {
            return g_fnGetUnitBaseStat(pPlayer, statId, 0);
        }
        return g_fnGetUnitStat(pPlayer, statId, 0);
    };

    auto setAndSendStat = [&](int statId, uint32_t val) {
        if (g_fnSetUnitStat) {
            g_fnSetUnitStat(pPlayer, statId, static_cast<int>(val), 0);
        }
        if (g_fnSendStatPacket) {
            CallSendStatPacket(g_fnSendStatPacket, const_cast<uint8_t*>(clientBytes), static_cast<uint16_t>(statId), val);
        }
    };

    // Capture queued character actions
    bool doRespec = false;
    bool doStats = false;
    CharacterStatsRequest statsReq;
    bool doSkills = false;
    std::vector<std::pair<int, int>> skillsReq;
    bool doQuests = false;
    int questDiff = 0;
    std::array<bool, 42> questBits{};
    bool doCompleteAll = false;
    int completeAllDiff = -1;
    bool doReward = false;
    QuestRewardType rewardType = QuestRewardType::DenSkill;
    bool doRewardMask = false;
    uint32_t rewardMask = 0;
    bool doWaypoints = false;
    int wpDiff = 0;
    uint64_t wpMask = 0;
    bool doTeleport = false;
    int tpLevel = 1;
    int tpPreTown = 0;
    int tpDelayTicks = 0;
    int tpNudgeX = 0;
    int tpNudgeY = 0;
    int tpNudgeHops = 0;
    bool tpToTargetXY = false;
    int tpTargetX = 0;
    int tpTargetY = 0;
    int tpTargetHops = 0;
    int tpPostSpawnId = -1;
    int tpPostSpawnX = 0;
    int tpPostSpawnY = 0;
    std::string tpLabel;
    bool doUberPortal = false;
    int uberLevel = 0;
    int uberTier = 0;
    int uberHopsLeft = 0;
    std::string uberLabel;
    bool doSpawnBoss = false;
    int spawnBossId = -1;
    std::string spawnBossLabel;
    PerLevelSettings perLevelCfg;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        perLevelCfg = g_perLevelSettings;
        if (g_hasPendingTeleport) {
            doTeleport = true;
            tpLevel = g_pendingTeleportLevel;
            tpPreTown = g_pendingTeleportPreTown;
            tpDelayTicks = g_pendingTeleportDelayTicks;
            tpNudgeX = g_pendingTeleportNudgeX;
            tpNudgeY = g_pendingTeleportNudgeY;
            tpNudgeHops = g_pendingTeleportNudgeHops;
            tpToTargetXY = g_pendingTeleportToTargetXY;
            tpTargetX = g_pendingTeleportTargetX;
            tpTargetY = g_pendingTeleportTargetY;
            tpTargetHops = g_pendingTeleportTargetHops;
            tpPostSpawnId = g_pendingTeleportPostSpawnId;
            tpPostSpawnX = g_pendingTeleportPostSpawnX;
            tpPostSpawnY = g_pendingTeleportPostSpawnY;
            tpLabel = g_pendingTeleportLabel;
        }
        if (g_pendingUberPortal) {
            doUberPortal = true;
            uberLevel = g_pendingUberLevel;
            uberTier = g_pendingUberTier;
            uberHopsLeft = g_pendingUberHopsLeft;
            uberLabel = g_pendingUberLabel;
        }
        if (g_hasPendingSpawnBoss) {
            g_hasPendingSpawnBoss = false;
            doSpawnBoss = true;
            spawnBossId = g_pendingSpawnBossId;
            spawnBossLabel = g_pendingSpawnBossLabel;
        }
        if (g_pendingRespec) {
            g_pendingRespec = false;
            doRespec = true;
        }
        if (g_hasPendingStats) {
            g_hasPendingStats = false;
            doStats = true;
            statsReq = g_pendingStats;
        }
        if (g_hasPendingSkills) {
            g_hasPendingSkills = false;
            doSkills = true;
            skillsReq = std::move(g_pendingSkills);
            g_pendingSkills.clear();
        }
        if (g_hasPendingQuests) {
            g_hasPendingQuests = false;
            doQuests = true;
            questDiff = g_pendingQuestDiff;
            questBits = g_pendingQuestBits;
        }
        if (g_hasPendingCompleteAll) {
            g_hasPendingCompleteAll = false;
            doCompleteAll = true;
            completeAllDiff = g_pendingCompleteAllDiff;
        }
        if (g_hasPendingReward) {
            g_hasPendingReward = false;
            doReward = true;
            rewardType = g_pendingReward;
        }
        if (g_hasPendingRewardMask) {
            g_hasPendingRewardMask = false;
            doRewardMask = true;
            rewardMask = g_pendingRewardMask;
        }
        if (g_hasPendingWaypoints) {
            g_hasPendingWaypoints = false;
            doWaypoints = true;
            wpDiff = g_pendingWpDiff;
            wpMask = g_pendingWpMask;
        }
    }

    auto setCharResult = [](const std::string& msg, bool isError) {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_lastCharResult = msg;
            g_lastCharIsError = isError;
        }
        if (isError) {
            Logger::Instance().Warn("Character action failed: " + msg);
        } else {
            Logger::Instance().Info("Character: " + msg);
        }
    };

    const int currentDiff = static_cast<int>(*(gameBytes + 0x6D));
    uint8_t* pPlayerData = g_fnGetPlayerData
        ? static_cast<uint8_t*>(g_fnGetPlayerData(pPlayer))
        : *reinterpret_cast<uint8_t* const*>(playerBytes + 0x14);

    if (doRespec) {
        if (!g_fnResetStats || !g_fnResetSkills || !g_fnRespecFinish) {
            setCharResult("Respec function addresses not verified.", true);
        } else {
            g_fnResetStats(pPlayer);
            CallResetSkills(g_fnResetSkills, pPlayer, pGame);
            CallRespecFinish(g_fnRespecFinish, pPlayer);

            // Recompute exact expected stat & skill points for current level + completed quests + per-level rates
            const int curLvl = readBaseStat(kStatLevel);
            const int lvlsGained = (curLvl > 1) ? (curLvl - 1) : 0;
            int lamEsenCount = 0;
            int denCount = 0;
            int radamentCount = 0;
            int izualCount = 0;
            if (pPlayerData) {
                for (int d = 0; d < 3; ++d) {
                    auto* pQuestData = *reinterpret_cast<const uint8_t* const*>(pPlayerData + 0x10 + d * 4);
                    auto* buf = pQuestData ? *reinterpret_cast<const uint16_t* const*>(pQuestData + 0x00) : nullptr;
                    if (!buf) continue;
                    if (buf[1] & 0x0001u) ++denCount;
                    if (buf[9] & 0x0001u) ++radamentCount;
                    if (buf[17] & 0x0001u) ++lamEsenCount;
                    if (buf[25] & 0x0001u) ++izualCount;
                }
            }
            const int expectedStatPts =
                static_cast<int>(std::floor(lvlsGained * perLevelCfg.statsPerLevel + 1e-9)) + lamEsenCount * 5;
            const int expectedSkillPts =
                static_cast<int>(std::floor(lvlsGained * perLevelCfg.skillsPerLevel + 1e-9)) +
                denCount + radamentCount + izualCount * 2;
            setAndSendStat(kStatStatPts, static_cast<uint32_t>(expectedStatPts < 0 ? 0 : expectedStatPts));
            setAndSendStat(kStatNewSkills, static_cast<uint32_t>(expectedSkillPts < 0 ? 0 : expectedSkillPts));

            if (g_fnSetUpdateFlag) {
                g_fnSetUpdateFlag(pPlayer, 1);
            }
            setCharResult(
                "Character respec complete (" + std::to_string(expectedStatPts) + " stat pts, " +
                std::to_string(expectedSkillPts) + " skill pts).",
                false);
        }
    }

    if (doStats) {
        const int oldVit = readBaseStat(kStatVitality);
        const int oldEnr = readBaseStat(kStatEnergy);
        const int classId = static_cast<int>(*reinterpret_cast<const int32_t*>(playerBytes + 0x04));

        setAndSendStat(kStatStrength, static_cast<uint32_t>(statsReq.strength));
        setAndSendStat(kStatDexterity, static_cast<uint32_t>(statsReq.dexterity));
        setAndSendStat(kStatEnergy, static_cast<uint32_t>(statsReq.energy));
        setAndSendStat(kStatVitality, static_cast<uint32_t>(statsReq.vitality));

        // Apply CharStats.txt secondary stat effects for Vitality (Life, Stamina) and Energy (Mana)
        if (classId >= 0 && classId < 7) {
            struct AttrScaling { int lifePerVitQ; int stamPerVitQ; int manaPerEnrQ; };
            static constexpr std::array<AttrScaling, 7> kAttrScaling = {{
                {12, 4, 6}, // 0: Amazon     (3.0 life, 1.0 stam, 1.5 mana)
                { 8, 4, 8}, // 1: Sorceress  (2.0 life, 1.0 stam, 2.0 mana)
                { 8, 4, 8}, // 2: Necromancer(2.0 life, 1.0 stam, 2.0 mana)
                {12, 4, 6}, // 3: Paladin    (3.0 life, 1.0 stam, 1.5 mana)
                {16, 4, 4}, // 4: Barbarian  (4.0 life, 1.0 stam, 1.0 mana)
                { 8, 4, 8}, // 5: Druid      (2.0 life, 1.0 stam, 2.0 mana)
                {12, 5, 7}, // 6: Assassin   (3.0 life, 1.25 stam, 1.75 mana)
            }};
            const AttrScaling& sc = kAttrScaling[static_cast<std::size_t>(classId)];
            const int deltaVit = statsReq.vitality - oldVit;
            if (deltaVit != 0) {
                const int hpDelta = deltaVit * sc.lifePerVitQ * 64;
                const int stamDelta = deltaVit * sc.stamPerVitQ * 64;
                const int newMaxHp = std::max(256, readBaseStat(kStatMaxHp) + hpDelta);
                const int newHp = std::clamp(readBaseStat(kStatHitPoints) + hpDelta, 256, newMaxHp);
                setAndSendStat(kStatMaxHp, static_cast<uint32_t>(newMaxHp));
                setAndSendStat(kStatHitPoints, static_cast<uint32_t>(newHp));

                const int newMaxStam = std::max(256, readBaseStat(kStatMaxStamina) + stamDelta);
                const int newStam = std::clamp(readBaseStat(kStatStamina) + stamDelta, 0, newMaxStam);
                setAndSendStat(kStatMaxStamina, static_cast<uint32_t>(newMaxStam));
                setAndSendStat(kStatStamina, static_cast<uint32_t>(newStam));
            }
            const int deltaEnr = statsReq.energy - oldEnr;
            if (deltaEnr != 0) {
                const int manaDelta = deltaEnr * sc.manaPerEnrQ * 64;
                const int newMaxMana = std::max(256, readBaseStat(kStatMaxMana) + manaDelta);
                const int newMana = std::clamp(readBaseStat(kStatMana) + manaDelta, 0, newMaxMana);
                setAndSendStat(kStatMaxMana, static_cast<uint32_t>(newMaxMana));
                setAndSendStat(kStatMana, static_cast<uint32_t>(newMana));
            }
        }

        setAndSendStat(kStatLevel, static_cast<uint32_t>(statsReq.level));
        setAndSendStat(kStatExperience, statsReq.experience);
        if (statsReq.updateExpBounds && g_fnSetUnitStat) {
            g_fnSetUnitStat(pPlayer, kStatLastExp, static_cast<int>(statsReq.lastExp), 0);
            g_fnSetUnitStat(pPlayer, kStatNextExp, static_cast<int>(statsReq.nextExp), 0);
        }
        setAndSendStat(kStatStatPts, static_cast<uint32_t>(statsReq.statPoints));
        setAndSendStat(kStatNewSkills, static_cast<uint32_t>(statsReq.skillPoints));
        if (g_fnSetUpdateFlag) {
            g_fnSetUpdateFlag(pPlayer, 1);
        }
        setCharResult("Applied character stats.", false);
    }

    if (doSkills) {
        auto* pInfo = *reinterpret_cast<uint8_t* const*>(playerBytes + 0xA8);
        int updated = 0;
        int created = 0;

        auto findSkillNode = [&](int targetSkillId) -> uint8_t* {
            if (!pInfo) return nullptr;
            auto* pSkill = *reinterpret_cast<uint8_t* const*>(pInfo + 0x04);
            int guard = 0;
            while (pSkill && guard < 512) {
                ++guard;
                const int32_t itemId = *reinterpret_cast<const int32_t*>(pSkill + 0x34);
                auto* pSkillsTxt = *reinterpret_cast<const uint8_t* const*>(pSkill + 0x00);
                if (itemId == -1 && pSkillsTxt) {
                    const int sid = static_cast<int>(*reinterpret_cast<const int16_t*>(pSkillsTxt + 0x00));
                    if (sid == targetSkillId) {
                        return pSkill;
                    }
                }
                pSkill = *reinterpret_cast<uint8_t* const*>(pSkill + 0x04);
            }
            return nullptr;
        };

        for (const auto& kv : skillsReq) {
            const int skillId = kv.first;
            const int clamped = kv.second < 0 ? 0 : (kv.second > 99 ? 99 : kv.second);
            uint8_t* pSkill = findSkillNode(skillId);
            bool justCreated = false;
            if (!pSkill && clamped > 0 && g_fnAssignSkill) {
                pSkill = static_cast<uint8_t*>(g_fnAssignSkill(pPlayer, skillId));
                if (pSkill) {
                    // Refresh pInfo pointer in case it was just created
                    pInfo = *reinterpret_cast<uint8_t* const*>(playerBytes + 0xA8);
                    justCreated = true;
                    ++created;
                }
            }
            if (pSkill) {
                const int prevLvl = *reinterpret_cast<const int32_t*>(pSkill + 0x28);
                if (prevLvl != clamped || justCreated) {
                    *reinterpret_cast<int32_t*>(pSkill + 0x28) = clamped;
                    if (g_fnSendSkillPacket) {
                        CallSendSkillPacket(
                            g_fnSendSkillPacket,
                            const_cast<uint8_t*>(clientBytes),
                            pPlayer,
                            static_cast<uint32_t>(skillId),
                            static_cast<uint32_t>(clamped),
                            0);
                    }
                    ++updated;
                }
            }
        }
        if (g_fnSetUpdateFlag) {
            g_fnSetUpdateFlag(pPlayer, 1);
        }
        setCharResult(
            "Applied skill levels (" + std::to_string(updated) + " updated, " +
            std::to_string(created) + " added).",
            false);
    }

    auto raiseClientProgression = [&](int completedDiff) {
        auto* mutableClient = const_cast<uint8_t*>(clientBytes);
        uint16_t* pSaveFlags = reinterpret_cast<uint16_t*>(mutableClient + 0x0A);
        const uint16_t flags = *pSaveFlags;
        const uint16_t step = (flags & 0x0020u) ? 5u : 4u; // Expansion vs Classic
        uint16_t newProg = static_cast<uint16_t>((completedDiff + 1) * step);
        if (newProg > 15u) newProg = 15u;
        const uint16_t curProg = static_cast<uint16_t>((flags >> 8) & 0x1Fu);
        if (newProg > curProg) {
            *pSaveFlags = static_cast<uint16_t>((flags & 0xE0FFu) | (newProg << 8));
        }
    };

    if (doQuests && pPlayerData && questDiff >= 0 && questDiff <= 2) {
        auto* pQuestData = *reinterpret_cast<uint8_t* const*>(pPlayerData + 0x10 + questDiff * 4);
        auto* buf = pQuestData ? *reinterpret_cast<uint16_t* const*>(pQuestData + 0x00) : nullptr;
        if (!buf) {
            setCharResult("Quest buffer unavailable for selected difficulty.", true);
        } else {
            for (int q = 0; q < 42; ++q) {
                if (questBits[q]) {
                    buf[q] |= 0x0001u;
                } else {
                    buf[q] &= static_cast<uint16_t>(~0x0001u);
                }
            }
            // Keep act-transition flags aligned with act boss quests
            auto syncFlag = [&](int bossQ, int travelQ) {
                if (questBits[bossQ]) {
                    buf[travelQ] |= 0x0001u;
                } else {
                    buf[travelQ] &= static_cast<uint16_t>(~0x0001u);
                }
            };
            syncFlag(6, 7);   // Andariel -> Act 2
            syncFlag(14, 15); // Duriel -> Act 3
            syncFlag(22, 23); // Mephisto -> Act 4
            syncFlag(26, 28); // Diablo -> Act 5
            if (questBits[40]) {
                raiseClientProgression(questDiff);
            }
            if (questDiff == currentDiff && g_fnSendQuestLog) {
                g_fnSendQuestLog(pGame, pPlayer);
            }
            const char* diffNames[3] = {"Normal", "Nightmare", "Hell"};
            setCharResult(std::string("Updated quests for ") + diffNames[questDiff] + ".", false);
        }
    }

    if (doCompleteAll && pPlayerData) {
        static constexpr std::array<int, 31> kAllQuestIds = {
            1, 2, 3, 4, 5, 6, 7,
            9, 10, 11, 12, 13, 14, 15,
            17, 18, 19, 20, 21, 22, 23,
            25, 26, 27, 28,
            35, 36, 37, 38, 39, 40
        };
        const int startDiff = (completeAllDiff >= 0 && completeAllDiff <= 2) ? completeAllDiff : 0;
        const int endDiff = (completeAllDiff >= 0 && completeAllDiff <= 2) ? completeAllDiff : 2;
        for (int d = startDiff; d <= endDiff; ++d) {
            auto* pQuestData = *reinterpret_cast<uint8_t* const*>(pPlayerData + 0x10 + d * 4);
            auto* buf = pQuestData ? *reinterpret_cast<uint16_t* const*>(pQuestData + 0x00) : nullptr;
            if (!buf) continue;
            for (int qid : kAllQuestIds) {
                buf[qid] |= 0x0001u;
            }
            raiseClientProgression(d);
        }
        if (g_fnSendQuestLog) {
            g_fnSendQuestLog(pGame, pPlayer);
        }
        if (completeAllDiff < 0) {
            setCharResult("Completed all quests for Normal, Nightmare, and Hell.", false);
        } else {
            const char* diffNames[3] = {"Normal", "Nightmare", "Hell"};
            setCharResult(std::string("Completed all quests for ") + diffNames[completeAllDiff] + ".", false);
        }
    }

    if (doReward && g_fnAddUnitStat) {
        auto addAndSync = [&](int statId, int delta) {
            g_fnAddUnitStat(pPlayer, statId, delta, 0);
            if (g_fnSendStatPacket) {
                const uint32_t newVal = static_cast<uint32_t>(readBaseStat(statId));
                CallSendStatPacket(g_fnSendStatPacket, const_cast<uint8_t*>(clientBytes), static_cast<uint16_t>(statId), newVal);
            }
        };
        auto grantSkills = [&](int count) { addAndSync(kStatNewSkills, count); };
        auto grantStats = [&](int count) { addAndSync(kStatStatPts, count); };
        auto grantLife = [&](int amount) {
            g_fnAddUnitStat(pPlayer, kStatMaxHp, amount << 8, 0);
            g_fnAddUnitStat(pPlayer, kStatHitPoints, amount << 8, 0);
        };
        auto grantRes = [&](int amount) {
            addAndSync(kStatFireResist, amount);
            addAndSync(kStatLightResist, amount);
            addAndSync(kStatColdResist, amount);
            addAndSync(kStatPoisonResist, amount);
        };
        switch (rewardType) {
            case QuestRewardType::DenSkill:
                grantSkills(1);
                setCharResult("Granted Den of Evil reward (+1 Skill Point).", false);
                break;
            case QuestRewardType::RadamentSkill:
                grantSkills(1);
                setCharResult("Granted Radament reward (+1 Skill Point).", false);
                break;
            case QuestRewardType::GoldenBirdLife:
                grantLife(20);
                setCharResult("Granted Golden Bird reward (+20 Max Life).", false);
                break;
            case QuestRewardType::LamEsenStats:
                grantStats(5);
                setCharResult("Granted Lam Esen reward (+5 Stat Points).", false);
                break;
            case QuestRewardType::IzualSkills:
                grantSkills(2);
                setCharResult("Granted Izual reward (+2 Skill Points).", false);
                break;
            case QuestRewardType::AnyaResist:
                grantRes(10);
                setCharResult("Granted Anya reward (+10 All Resistances).", false);
                break;
            case QuestRewardType::AllOneDifficulty:
                grantSkills(4);
                grantStats(5);
                grantLife(20);
                grantRes(10);
                setCharResult("Granted 1 difficulty of quest rewards (+4 Skill, +5 Stat, +20 Life, +10 All Res).", false);
                break;
        }
        if (g_fnSetUpdateFlag) {
            g_fnSetUpdateFlag(pPlayer, 1);
        }
    }

    if (doRewardMask && g_fnAddUnitStat) {
        auto addAndSync = [&](int statId, int delta) {
            g_fnAddUnitStat(pPlayer, statId, delta, 0);
            if (g_fnSendStatPacket) {
                const uint32_t newVal = static_cast<uint32_t>(readBaseStat(statId));
                CallSendStatPacket(g_fnSendStatPacket, const_cast<uint8_t*>(clientBytes), static_cast<uint16_t>(statId), newVal);
            }
        };
        int skillAdded = 0;
        int statAdded = 0;
        int lifeAdded = 0;
        int resAdded = 0;
        if (rewardMask & (1u << 0)) { addAndSync(kStatNewSkills, 1); skillAdded += 1; }
        if (rewardMask & (1u << 1)) { addAndSync(kStatNewSkills, 1); skillAdded += 1; }
        if (rewardMask & (1u << 2)) {
            g_fnAddUnitStat(pPlayer, kStatMaxHp, 20 << 8, 0);
            g_fnAddUnitStat(pPlayer, kStatHitPoints, 20 << 8, 0);
            lifeAdded += 20;
        }
        if (rewardMask & (1u << 3)) { addAndSync(kStatStatPts, 5); statAdded += 5; }
        if (rewardMask & (1u << 4)) { addAndSync(kStatNewSkills, 2); skillAdded += 2; }
        if (rewardMask & (1u << 5)) {
            addAndSync(kStatFireResist, 10);
            addAndSync(kStatLightResist, 10);
            addAndSync(kStatColdResist, 10);
            addAndSync(kStatPoisonResist, 10);
            resAdded += 10;
        }
        if (g_fnSetUpdateFlag) {
            g_fnSetUpdateFlag(pPlayer, 1);
        }
        std::ostringstream oss;
        oss << "Granted quest rewards:";
        if (skillAdded > 0) oss << " +" << skillAdded << " Skill";
        if (statAdded > 0) oss << " +" << statAdded << " Stat";
        if (lifeAdded > 0) oss << " +" << lifeAdded << " Life";
        if (resAdded > 0) oss << " +" << resAdded << " All Res";
        setCharResult(oss.str(), false);
    }

    // Apply per-level bonuses (FRW, FCR, IAS, MF, GF, All Skills) and extra stat/skill points on level-up
    {
        const int curLvl = readBaseStat(kStatLevel);
        const int lvlsGained = (curLvl > 1) ? (curLvl - 1) : 0;
        if (pPlayer != g_lastPerLevelPlayer) {
            g_lastPerLevelPlayer = pPlayer;
            g_lastPerLevelLvl = curLvl;
            g_appliedPerLevelBonus = {};
            g_appliedCbf = 0;
            g_appliedPmh = 0;
        } else if (curLvl > g_lastPerLevelLvl && g_fnAddUnitStat) {
            const int oldLvls = (g_lastPerLevelLvl > 1) ? (g_lastPerLevelLvl - 1) : 0;
            const int levelDelta = curLvl - g_lastPerLevelLvl;
            const int desiredStats = static_cast<int>(std::floor(lvlsGained * perLevelCfg.statsPerLevel + 1e-9))
                                   - static_cast<int>(std::floor(oldLvls * perLevelCfg.statsPerLevel + 1e-9));
            const int desiredSkills = static_cast<int>(std::floor(lvlsGained * perLevelCfg.skillsPerLevel + 1e-9))
                                    - static_cast<int>(std::floor(oldLvls * perLevelCfg.skillsPerLevel + 1e-9));
            const int extraStats = desiredStats - levelDelta * 5;
            const int extraSkills = desiredSkills - levelDelta * 1;
            if (extraStats != 0) {
                g_fnAddUnitStat(pPlayer, kStatStatPts, extraStats, 0);
                if (g_fnSendStatPacket) {
                    CallSendStatPacket(g_fnSendStatPacket, const_cast<uint8_t*>(clientBytes),
                        static_cast<uint16_t>(kStatStatPts), static_cast<uint32_t>(readBaseStat(kStatStatPts)));
                }
            }
            if (extraSkills != 0) {
                g_fnAddUnitStat(pPlayer, kStatNewSkills, extraSkills, 0);
                if (g_fnSendStatPacket) {
                    CallSendStatPacket(g_fnSendStatPacket, const_cast<uint8_t*>(clientBytes),
                        static_cast<uint16_t>(kStatNewSkills), static_cast<uint32_t>(readBaseStat(kStatNewSkills)));
                }
            }
            g_lastPerLevelLvl = curLvl;
        } else {
            g_lastPerLevelLvl = curLvl;
        }

        if (g_fnAddUnitStat) {
            auto applyStatDelta = [&](int statId, int delta) {
                g_fnAddUnitStat(pPlayer, statId, delta, 0);
                if (g_fnSendStatPacket) {
                    CallSendStatPacket(g_fnSendStatPacket, const_cast<uint8_t*>(clientBytes),
                        static_cast<uint16_t>(statId),
                        static_cast<uint32_t>(readBaseStat(statId)));
                }
            };
            bool anyUpdated = false;
            for (std::size_t i = 0; i < kPerLevelModCount; ++i) {
                const int desired =
                    static_cast<int>(std::floor(lvlsGained * perLevelCfg.mods[i] + 1e-9)) +
                    perLevelCfg.flatBonuses[i];
                const int delta = desired - g_appliedPerLevelBonus[i];
                if (delta != 0) {
                    const int statId = kPerLevelModDefs[i].statId;
                    const int shift = kPerLevelModDefs[i].valShift;
                    const int scaledDelta = (shift > 0) ? (delta << shift) : delta;
                    if (statId == -1) {
                        applyStatDelta(kStatFireResist, scaledDelta);
                        applyStatDelta(kStatLightResist, scaledDelta);
                        applyStatDelta(kStatColdResist, scaledDelta);
                        applyStatDelta(kStatPoisonResist, scaledDelta);
                    } else {
                        applyStatDelta(statId, scaledDelta);
                    }
                    g_appliedPerLevelBonus[i] = desired;
                    anyUpdated = true;
                }
            }
            const int desiredCbf = perLevelCfg.cannotBeFrozen ? 1 : 0;
            if (desiredCbf != g_appliedCbf) {
                applyStatDelta(kStatCannotBeFrozen, desiredCbf - g_appliedCbf);
                g_appliedCbf = desiredCbf;
                anyUpdated = true;
            }
            const int desiredPmh = perLevelCfg.preventMonsterHeal ? 1 : 0;
            if (desiredPmh != g_appliedPmh) {
                applyStatDelta(kStatPreventHeal, desiredPmh - g_appliedPmh);
                g_appliedPmh = desiredPmh;
                anyUpdated = true;
            }
            if (anyUpdated && g_fnSetUpdateFlag) {
                g_fnSetUpdateFlag(pPlayer, 1);
            }
        }
    }

    if (doWaypoints && pPlayerData && wpDiff >= 0 && wpDiff <= 2) {
        auto* pWpData = *reinterpret_cast<uint8_t* const*>(pPlayerData + 0x1C + wpDiff * 4);
        if (!pWpData) {
            setCharResult("Waypoint buffer unavailable for selected difficulty.", true);
        } else {
            *reinterpret_cast<uint16_t*>(pWpData + 0x00) = 0x0102u;
            uint64_t masked = wpMask & ((1ULL << 39) - 1ULL);
            for (int b = 0; b < 5; ++b) {
                pWpData[2 + b] = static_cast<uint8_t>((masked >> (b * 8)) & 0xFFu);
            }
            const char* diffNames[3] = {"Normal", "Nightmare", "Hell"};
            setCharResult(std::string("Updated waypoints for ") + diffNames[wpDiff] + ".", false);
        }
    }

    auto setPortalResult = [](const std::string& msg, bool isError) {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_lastPortalResult = msg;
            g_lastPortalIsError = isError;
        }
        if (isError) {
            Logger::Instance().Warn("Portal action failed: " + msg);
        } else {
            Logger::Instance().Info("Portal: " + msg);
        }
    };

    if (doTeleport) {
        auto clearPendingTeleport = []() {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_hasPendingTeleport = false;
            g_pendingTeleportPreTown = 0;
            g_pendingTeleportDelayTicks = 0;
            g_pendingTeleportNudgeX = 0;
            g_pendingTeleportNudgeY = 0;
            g_pendingTeleportNudgeHops = 0;
            g_pendingTeleportToTargetXY = false;
            g_pendingTeleportTargetX = 0;
            g_pendingTeleportTargetY = 0;
            g_pendingTeleportTargetHops = 0;
            g_pendingTeleportPostSpawnId = -1;
            g_pendingTeleportPostSpawnX = 0;
            g_pendingTeleportPostSpawnY = 0;
        };

        if (!g_fnTeleportToLevel) {
            clearPendingTeleport();
            setPortalResult("Teleport function unavailable.", true);
        } else if (tpPreTown > 0) {
            CallTeleportToLevel(g_fnTeleportToLevel, pPlayer, pGame, tpPreTown, 0);
            std::lock_guard<std::mutex> lock(g_mutex);
            g_pendingTeleportPreTown = 0;
            g_pendingTeleportDelayTicks = 3;
        } else if (tpDelayTicks > 0) {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_pendingTeleportDelayTicks = tpDelayTicks - 1;
        } else if (tpLevel == 0 && tpToTargetXY) {
            const auto* dynPath = *reinterpret_cast<const uint8_t* const*>(playerBytes + 0x2C);
            void* pRoom = dynPath ? *reinterpret_cast<void* const*>(dynPath + 0x1C) : nullptr;
            if (!dynPath) {
                clearPendingTeleport();
                setPortalResult("Teleported to " + tpLabel + ".", false);
            } else {
                const int curX = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x02));
                const int curY = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x06));
                const int dx = tpTargetX - curX;
                const int dy = tpTargetY - curY;
                if ((dx * dx + dy * dy >= 100) && tpTargetHops > 0 && g_fnTeleportToXY) {
                    const int stepX = curX + std::clamp(dx, -35, 35);
                    const int stepY = curY + std::clamp(dy, -35, 35);
                    CallTeleportToXY(g_fnTeleportToXY, pGame, pPlayer, stepX, stepY);
                    std::lock_guard<std::mutex> lock(g_mutex);
                    g_pendingTeleportTargetHops = tpTargetHops - 1;
                } else {
                    clearPendingTeleport();
                    if (tpPostSpawnId >= 0 && g_fnSpawnMonster && pRoom) {
                        void* pMon = CallSpawnMonster(
                            g_fnSpawnMonster, pGame, pRoom, tpPostSpawnX, tpPostSpawnY, tpPostSpawnId);
                        if (pMon) {
                            setPortalResult("Teleported to " + tpLabel + " and spawned Diablo on the pentagram.", false);
                        } else {
                            setPortalResult("Teleported to " + tpLabel + " (Diablo spawn failed).", true);
                        }
                    } else {
                        setPortalResult("Teleported to " + tpLabel + ".", false);
                    }
                }
            }
        } else if (tpLevel == 0) {
            if ((tpNudgeX != 0 || tpNudgeY != 0) && g_fnTeleportToXY) {
                const auto* dynPath = *reinterpret_cast<const uint8_t* const*>(playerBytes + 0x2C);
                if (dynPath) {
                    const int curX = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x02));
                    const int curY = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x06));
                    CallTeleportToXY(g_fnTeleportToXY, pGame, pPlayer, curX + tpNudgeX, curY + tpNudgeY);
                }
            }
            if (tpNudgeHops > 1) {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_pendingTeleportNudgeHops = tpNudgeHops - 1;
                g_pendingTeleportDelayTicks = 2;
            } else {
                clearPendingTeleport();
                setPortalResult("Teleported to " + tpLabel + ".", false);
            }
        } else if (((tpNudgeX != 0 || tpNudgeY != 0) && tpNudgeHops > 0 || tpToTargetXY) && g_fnTeleportToXY) {
            CallTeleportToLevel(g_fnTeleportToLevel, pPlayer, pGame, tpLevel, 0);
            std::lock_guard<std::mutex> lock(g_mutex);
            g_pendingTeleportLevel = 0;
            g_pendingTeleportDelayTicks = 2;
        } else {
            clearPendingTeleport();
            CallTeleportToLevel(g_fnTeleportToLevel, pPlayer, pGame, tpLevel, 0);
            setPortalResult("Teleported to " + tpLabel + ".", false);
        }
    }

    if (doUberPortal) {
        auto clearPendingUber = []() {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_pendingUberPortal = false;
            g_pendingUberHopsLeft = 0;
        };
        if (!g_fnPd2CreatePortal || !g_fnPd2RegisterPortal) {
            clearPendingUber();
            setPortalResult("PD2 Uber portal functions unavailable.", true);
        } else {
            auto* dynPath = *reinterpret_cast<uint8_t* const*>(playerBytes + 0x2C);
            if (!dynPath) {
                clearPendingUber();
                setPortalResult("Could not determine player position.", true);
            } else {
                constexpr int kTargetX = 5075;
                constexpr int kTargetY = 5116;
                const int curX = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x02));
                const int curY = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x06));
                const int dx = kTargetX - curX;
                const int dy = kTargetY - curY;

                const bool inAct5 = (*(clientBytes + 0x1AC) == 4);
                if ((!inAct5 || std::abs(dx) > 250 || std::abs(dy) > 250) && g_fnTeleportToLevel && uberHopsLeft > 0) {
                    CallTeleportToLevel(g_fnTeleportToLevel, pPlayer, pGame, 109, 0);
                    std::lock_guard<std::mutex> lock(g_mutex);
                    g_pendingUberHopsLeft = uberHopsLeft - 1;
                } else if ((dx * dx + dy * dy >= 100) && g_fnTeleportToXY && uberHopsLeft > 0) {
                    const int stepX = curX + std::clamp(dx, -35, 35);
                    const int stepY = curY + std::clamp(dy, -35, 35);
                    CallTeleportToXY(g_fnTeleportToXY, pGame, pPlayer, stepX, stepY);
                    std::lock_guard<std::mutex> lock(g_mutex);
                    g_pendingUberHopsLeft = uberHopsLeft - 1;
                } else {
                    clearPendingUber();
                    const uint16_t origX = *reinterpret_cast<const uint16_t*>(dynPath + 0x02);
                    const uint16_t origY = *reinterpret_cast<const uint16_t*>(dynPath + 0x06);

                    auto* gameMut = static_cast<uint8_t*>(pGame);
                    const int clampedTier = (uberTier < 0) ? 0 : (uberTier > 2 ? 2 : uberTier);
                    const bool isTiered = (uberLevel == 137 || uberLevel == 161 || uberLevel == 188);
                    const int preCount = g_fnPd2RegisterPortal(pGame, pPlayer, nullptr, uberLevel, 0);
                    if (isTiered) {
                        gameMut[0x2628] = static_cast<uint8_t>(preCount);
                        gameMut[0x2629] = static_cast<uint8_t>(clampedTier);
                    }
                    void* pPortal = g_fnPd2CreatePortal(
                        pGame, pPlayer, static_cast<int>(origX), static_cast<int>(origY), uberLevel, 0x24B);
                    const int count = g_fnPd2RegisterPortal(pGame, pPlayer, pPortal, uberLevel, 1);
                    gameMut[0x2628] = static_cast<uint8_t>(count);
                    if (count < 1) {
                        *reinterpret_cast<uint32_t*>(gameMut + 0x2628) = 0;
                        setPortalResult(
                            "Failed to open " + uberLabel + " portal (stand near the blood fountain in Harrogath).",
                            true);
                    } else {
                        switch (uberLevel) {
                            case 185:
                                *reinterpret_cast<uint32_t*>(gameMut + 0x1DF4) = 0x29u;
                                *reinterpret_cast<uint32_t*>(gameMut + 0x2628) = 0u;
                                break;
                            case 137:
                                *reinterpret_cast<uint32_t*>(gameMut + 0x1DF4) = 0x2Au;
                                *reinterpret_cast<uint16_t*>(gameMut + 0x262A) = 0u;
                                break;
                            case 161:
                                *reinterpret_cast<uint32_t*>(gameMut + 0x1DF4) = 0x2Bu;
                                *reinterpret_cast<uint16_t*>(gameMut + 0x262A) = 0u;
                                break;
                            case 168:
                                *reinterpret_cast<uint32_t*>(gameMut + 0x1DF4) = 0x2Cu;
                                *reinterpret_cast<uint32_t*>(gameMut + 0x2628) = 0u;
                                break;
                            case 188:
                                *reinterpret_cast<uint32_t*>(gameMut + 0x1DF4) = 0x2Du;
                                *reinterpret_cast<uint16_t*>(gameMut + 0x262A) = 0u;
                                break;
                            default:
                                break;
                        }
                        setPortalResult("Opened " + uberLabel + " portal.", false);
                    }
                }
            }
        }
    }

    if (doSpawnBoss) {
        if (!g_fnSpawnMonster) {
            setPortalResult("SpawnMonster function unavailable.", true);
        } else if (IsPlayerInTown(playerBytes)) {
            setPortalResult("Cannot spawn bosses in town.", true);
        } else {
            const auto* dynPath = *reinterpret_cast<const uint8_t* const*>(playerBytes + 0x2C);
            void* pRoom = dynPath ? *reinterpret_cast<void* const*>(dynPath + 0x1C) : nullptr;
            if (!dynPath || !pRoom) {
                setPortalResult("Could not determine player position/room.", true);
            } else {
                const int px = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x02));
                const int py = static_cast<int>(*reinterpret_cast<const uint16_t*>(dynPath + 0x06));
                void* pMon = CallSpawnMonster(g_fnSpawnMonster, pGame, pRoom, px + 6, py + 4, spawnBossId);
                if (pMon) {
                    setPortalResult("Spawned " + spawnBossLabel + " nearby.", false);
                } else {
                    setPortalResult("Failed to spawn " + spawnBossLabel + " (try a more open area).", true);
                }
            }
        }
    }

    // Build live character snapshot
    CharacterSnapshot snap;
    snap.inGame = true;
    snap.classId = static_cast<int>(*reinterpret_cast<const uint32_t*>(playerBytes + 0x04));
    snap.currentDifficulty = (currentDiff >= 0 && currentDiff <= 2) ? currentDiff : 0;
    snap.currentAct = static_cast<int>(*(clientBytes + 0x1AC));
    snap.inTown = IsPlayerInTown(playerBytes);
    snap.strength = readBaseStat(kStatStrength);
    snap.dexterity = readBaseStat(kStatDexterity);
    snap.energy = readBaseStat(kStatEnergy);
    snap.vitality = readBaseStat(kStatVitality);
    snap.level = readBaseStat(kStatLevel);
    snap.experience = static_cast<uint32_t>(readBaseStat(kStatExperience));
    snap.statPoints = readBaseStat(kStatStatPts);
    snap.skillPoints = readBaseStat(kStatNewSkills);

    if (auto* pInfo = *reinterpret_cast<const uint8_t* const*>(playerBytes + 0xA8)) {
        auto* pSkill = *reinterpret_cast<const uint8_t* const*>(pInfo + 0x04);
        int guard = 0;
        while (pSkill && guard < 512) {
            ++guard;
            const int32_t itemId = *reinterpret_cast<const int32_t*>(pSkill + 0x34);
            auto* pSkillsTxt = *reinterpret_cast<const uint8_t* const*>(pSkill + 0x00);
            if (itemId == -1 && pSkillsTxt) {
                const int skillId = static_cast<int>(*reinterpret_cast<const int16_t*>(pSkillsTxt + 0x00));
                const int baseLvl = *reinterpret_cast<const int32_t*>(pSkill + 0x28);
                snap.skills.emplace_back(skillId, baseLvl);
            }
            pSkill = *reinterpret_cast<const uint8_t* const*>(pSkill + 0x04);
        }
    }

    if (pPlayerData) {
        for (int d = 0; d < 3; ++d) {
            auto* pQuestData = *reinterpret_cast<const uint8_t* const*>(pPlayerData + 0x10 + d * 4);
            auto* buf = pQuestData ? *reinterpret_cast<const uint16_t* const*>(pQuestData + 0x00) : nullptr;
            if (buf) {
                for (int q = 0; q < 42; ++q) {
                    snap.quests[d][q] = (buf[q] & 0x0001u) != 0;
                }
            }
            auto* pWpData = *reinterpret_cast<const uint8_t* const*>(pPlayerData + 0x1C + d * 4);
            if (pWpData) {
                uint64_t mask = 0;
                for (int b = 0; b < 5; ++b) {
                    mask |= static_cast<uint64_t>(pWpData[2 + b]) << (b * 8);
                }
                snap.waypoints[d] = mask & ((1ULL << 39) - 1ULL);
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_charSnapshot = std::move(snap);
    }

    void* pCursorItem = g_fnGetCursorItem(pInventory);

    CursorItemState state;
    state.inGame = true;
    state.hasCursorItem = (pCursorItem != nullptr);

    uint32_t itemQuality = 0;
    uint32_t itemFlags = 0;
    if (pCursorItem) {
        bool isItem = false;
        ReadItemMeta(pCursorItem, isItem, itemQuality, itemFlags);
        if (!isItem) {
            state.hasCursorItem = false;
            pCursorItem = nullptr;
        } else {
            const int corrupted = g_fnGetUnitStat(pCursorItem, kStatCorrupted, 0);
            const int corruptor = g_fnGetUnitStat(pCursorItem, kStatCorruptor, 0);
            const int desecrated = g_fnGetUnitStat(pCursorItem, kStatDesecrated, 0);
            const int desecrator = g_fnGetUnitStat(pCursorItem, kStatDesecrator, 0);
            state.isLocked = (corrupted != 0 || corruptor >= 1001);
            state.isDesecrated = (desecrated != 0 || desecrator >= 1001);
            state.isSocketed = (itemFlags & kItemFlagSocketed) != 0;
        }
    }

    bool hasRequest = false;
    DirectCorruptRequest req;
    bool hasItemRoll = false;
    ItemRollRequest itemRollReq;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const bool itemChangedToNew = (pCursorItem != nullptr && pCursorItem != g_prevCursorItem);
        g_cursorState = state;
        g_lastTickMs = ::GetTickCount64();

        if (g_hasPendingItemRoll) {
            g_hasPendingItemRoll = false;
            hasItemRoll = true;
            itemRollReq = g_pendingItemRoll;
        }

        if (g_cursorArmed.load(std::memory_order_relaxed) && itemChangedToNew) {
            g_cursorArmed.store(false, std::memory_order_release);
            hasRequest = true;
            req = g_cursorArmedRequest;
            g_cursorArmedRequest = {};
        }

        g_prevCursorItem = pCursorItem;
    }

    if (hasItemRoll) {
        auto setRollResult = [](const std::string& msg, bool isError) {
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_lastItemRollResult = msg;
                g_lastItemRollIsError = isError;
            }
            if (isError) {
                Logger::Instance().Warn("Item roll failed: " + msg);
            } else {
                Logger::Instance().Info(msg);
            }
        };

        if (!g_fnCreateItem) {
            setRollResult("Item creation hook is unavailable.", true);
        } else if (itemRollReq.classId < 0) {
            setRollResult("Invalid base item class ID.", true);
        } else {
            const auto* dynamicPath = *reinterpret_cast<const uint8_t* const*>(playerBytes + 0x2C);
            void* pRoom = dynamicPath ? *reinterpret_cast<void* const*>(dynamicPath + 0x1C) : nullptr;
            if (!dynamicPath || !pRoom) {
                setRollResult("Could not determine player position/room for item drop.", true);
            } else {
                const int32_t dropX = static_cast<int32_t>(*reinterpret_cast<const uint16_t*>(dynamicPath + 0x02));
                const int32_t dropY = static_cast<int32_t>(*reinterpret_cast<const uint16_t*>(dynamicPath + 0x06));
                const uint16_t itemFormat = *reinterpret_cast<const uint16_t*>(gameBytes + 0x78);

                D2ItemDropStrc drop{};
                drop.pUnit = pPlayer;
                drop.pGame = pGame;
                drop.nItemLevel = (itemRollReq.itemLevel > 0) ? itemRollReq.itemLevel : 85;
                drop.nId = itemRollReq.classId;
                drop.nSpawnType = 3; // ground drop
                drop.nX = dropX;
                drop.nY = dropY;
                drop.pRoom = pRoom;
                drop.wUnitInitFlags = 1;
                drop.wItemFormat = itemFormat;
                drop.bForce = 0;
                drop.nQuantity = (itemRollReq.quantity > 0) ? itemRollReq.quantity : 0;
                // In cheat-override mode, spawn as Normal (2) so no random affixes are added,
                // then promote quality/identified flag and attach exact chosen mods.
                drop.nQuality = itemRollReq.cheatOverrideAffixes ? 2 : itemRollReq.quality;
                drop.dwItemFlags = (itemRollReq.identified ? kItemFlagIdentified : 0) |
                                   (itemRollReq.ethereal ? kItemFlagEthereal : 0);

                void* pNewItem = g_fnCreateItem(pGame, &drop, 0);
                if (!pNewItem) {
                    setRollResult("D2GAME_ITEMS_CreateItem returned null for '" + itemRollReq.summary + "'.", true);
                } else {
                    auto* itemBytes = static_cast<uint8_t*>(pNewItem);
                    auto* itemData = *reinterpret_cast<uint8_t**>(itemBytes + 0x14);
                    if (itemData) {
                        if (itemRollReq.cheatOverrideAffixes) {
                            *reinterpret_cast<uint32_t*>(itemData + 0x00) = static_cast<uint32_t>(itemRollReq.quality);
                        }
                        if (itemRollReq.fileIndex >= 0) {
                            *reinterpret_cast<int32_t*>(itemData + 0x28) = itemRollReq.fileIndex;
                        }
                        if (itemRollReq.identified) {
                            *reinterpret_cast<uint32_t*>(itemData + 0x18) |= kItemFlagIdentified;
                        }
                        if (itemRollReq.ethereal) {
                            *reinterpret_cast<uint32_t*>(itemData + 0x18) |= kItemFlagEthereal;
                        }
                    }

                    if (itemRollReq.quantity > 1 && g_fnSetUnitStat) {
                        g_fnSetUnitStat(pNewItem, kStatQuantity, itemRollReq.quantity, 0);
                    }

                    if (itemRollReq.sockets > 0) {
                        D2PropertyStrc sockProp{};
                        sockProp.nProperty = kPropSock;
                        sockProp.nLayer = 0;
                        sockProp.nMin = itemRollReq.sockets;
                        sockProp.nMax = itemRollReq.sockets;
                        g_fnAssignProperty(pNewItem, &sockProp, 1);
                    }

                    for (const auto& mod : itemRollReq.extraMods) {
                        if (mod.propId < 0) {
                            continue;
                        }
                        D2PropertyStrc prop{};
                        prop.nProperty = mod.propId;
                        prop.nLayer = mod.param;
                        prop.nMin = mod.rawValue;
                        prop.nMax = mod.useDistinctMinMax ? mod.rawMax : mod.rawValue;
                        g_fnAssignProperty(pNewItem, &prop, 1);
                    }

                    setRollResult("Dropped: " + itemRollReq.summary, false);
                }
            }
        }
    }

    if (!hasRequest) {
        return;
    }

    auto setResult = [](const std::string& msg, bool isError) {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_lastDirectResult = msg;
            g_lastDirectResultIsError = isError;
        }
        if (isError) {
            Logger::Instance().Warn("Direct corrupt aborted: " + msg);
        } else {
            Logger::Instance().Info(msg);
        }
    };

    if (!pCursorItem) {
        setResult("No item on cursor. Pick up an item onto your mouse cursor first.", true);
        return;
    }
    if (!req.isDesecration && state.isLocked) {
        setResult("Clicked item is already corrupted (locked). Cursor disarmed.", true);
        return;
    }
    if (req.isDesecration && state.isDesecrated) {
        setResult("Clicked item is already desecrated (locked). Cursor disarmed.", true);
        return;
    }
    if (req.isSockets && state.isSocketed) {
        setResult("Clicked item already has sockets. Cursor disarmed.", true);
        return;
    }
    if (!req.allowBaseMismatch && !req.allowedItemTypeIds.empty() && g_fnGetItemType) {
        const int itemType = g_fnGetItemType(pCursorItem);
        bool matchesType = false;
        for (int typeId : req.allowedItemTypeIds) {
            if (itemType == typeId) {
                matchesType = true;
                break;
            }
        }
        if (matchesType && req.requireUnique && itemQuality != 7) {
            matchesType = false;
        }
        if (!matchesType) {
            setResult(
                "Error: Item (type " + std::to_string(itemType) + ") does not match pool '" + req.poolName + "'. Cursor disarmed.",
                true);
            return;
        }
    }

    for (const auto& roll : req.rolls) {
        if (roll.propId < 0) {
            continue;
        }
        D2PropertyStrc prop{};
        prop.nProperty = roll.propId;
        prop.nLayer = 0;
        prop.nMin = roll.rawValue;
        prop.nMax = roll.rawValue;
        g_fnAssignProperty(pCursorItem, &prop, 1);
    }

    if (req.lockCorruption) {
        D2PropertyStrc markProp{};
        markProp.nProperty = req.isDesecration ? kPropDesecrate : kPropCorrupt;
        markProp.nLayer = 0;
        markProp.nMin = (req.corruptId > 0) ? req.corruptId : 1;
        markProp.nMax = markProp.nMin;
        g_fnAssignProperty(pCursorItem, &markProp, 1);

        D2PropertyStrc numProp{};
        numProp.nProperty = req.isDesecration ? kPropDesecrateNum : kPropCorruptNum;
        numProp.nLayer = 0;
        numProp.nMin = 1001;
        numProp.nMax = 1001;
        g_fnAssignProperty(pCursorItem, &numProp, 1);
    }

    if (g_fnSendItemPacket) {
        SendItemUpdatePacket(
            g_fnSendItemPacket,
            const_cast<uint8_t*>(clientBytes),
            pCursorItem,
            kItemActionCursorUpdate);
    }
    if (g_fnSetUpdateFlag) {
        g_fnSetUpdateFlag(pPlayer, 1);
    }
    if (g_fnInventoryUpdateItem) {
        g_fnInventoryUpdateItem(pInventory, pCursorItem);
    }
    if (g_fnSyncInventory) {
        g_fnSyncInventory(pGame, pPlayer, 1);
    }

    std::ostringstream oss;
    oss << (req.isDesecration ? "Applied Desecration: " : "Applied: ") << req.summary
        << (req.lockCorruption ? " [Locked]" : " [Unlocked]");
    setResult(oss.str(), false);

    if (req.lockCorruption) {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (req.isDesecration) {
            g_cursorState.isDesecrated = true;
        } else {
            g_cursorState.isLocked = true;
        }
    }
}

template <std::size_t N>
bool VerifyPrologue(const void* addr, const std::array<uint8_t, N>& expected) {
    if (!addr) {
        return false;
    }
    return std::memcmp(addr, expected.data(), N) == 0;
}

} // namespace

bool Install() {
    if (g_installed.load(std::memory_order_acquire)) {
        return true;
    }

    HMODULE d2common = ::GetModuleHandleA("D2Common.dll");
    if (!d2common) {
        Logger::Instance().Error("CorruptionHook: D2Common.dll is not loaded.");
        return false;
    }

    g_fnAssignProperty = reinterpret_cast<ItemsAssignPropertyFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdItemsAssignProperty)));
    g_fnGetCursorItem = reinterpret_cast<InventoryGetCursorItemFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdInventoryGetCursorItem)));
    g_fnGetUnitStat = reinterpret_cast<GetUnitStatSignedFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdGetUnitStatSigned)));
    g_fnGetUnitBaseStat = reinterpret_cast<GetUnitBaseStatFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdGetUnitBaseStat)));
    g_fnSetUnitStat = reinterpret_cast<SetUnitStatFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdSetUnitStat)));
    g_fnAddUnitStat = reinterpret_cast<AddUnitStatFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdAddUnitStat)));
    g_fnGetPlayerData = reinterpret_cast<GetPlayerDataFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdGetPlayerData)));
    g_fnAssignSkill = reinterpret_cast<AssignSkillFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdAssignSkill)));
    g_fnSetUpdateFlag = reinterpret_cast<UnitsSetUpdateFlagFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdUnitsSetUpdateFlag)));
    g_fnGetItemType = reinterpret_cast<ItemsGetItemTypeFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdItemsGetItemType)));
    g_fnInventoryUpdateItem = reinterpret_cast<InventoryUpdateItemFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdInventoryUpdateItem)));

    if (!g_fnAssignProperty || !g_fnGetCursorItem || !g_fnGetUnitStat) {
        Logger::Instance().Error("CorruptionHook: Failed to resolve required D2Common.dll ordinals.");
        return false;
    }

    HMODULE d2game = ::GetModuleHandleA("D2Game.dll");
    if (!d2game) {
        Logger::Instance().Error("CorruptionHook: D2Game.dll is not loaded.");
        return false;
    }

    const auto gameBase = reinterpret_cast<std::uintptr_t>(d2game);
    void* tickAddr = reinterpret_cast<void*>(gameBase + kRvaGameTick);
    void* syncAddr = reinterpret_cast<void*>(gameBase + kRvaSyncInventory);
    void* sendPktAddr = reinterpret_cast<void*>(gameBase + kRvaSendItemPacket);
    void* createItemAddr = reinterpret_cast<void*>(gameBase + kRvaCreateItem);

    if (!VerifyPrologue(tickAddr, kGameTickPrologue) ||
        !VerifyPrologue(syncAddr, kSyncInventoryPrologue)) {
        Logger::Instance().Error("CorruptionHook: D2Game.dll prologue mismatch.");
        return false;
    }

    g_fnSyncInventory = reinterpret_cast<SyncInventoryFn>(syncAddr);
    if (VerifyPrologue(sendPktAddr, kSendItemPacketPrologue)) {
        g_fnSendItemPacket = sendPktAddr;
        Logger::Instance().Info(
            "Verified D2Game.dll+0x08D3D0 (Send0x9C_Item) @ " +
            FormatPtrHex(reinterpret_cast<std::uintptr_t>(sendPktAddr)) + ".");
    }
    if (VerifyPrologue(createItemAddr, kCreateItemPrologue)) {
        g_fnCreateItem = reinterpret_cast<CreateItemFn>(createItemAddr);
        g_itemRollSupported.store(true, std::memory_order_release);
        Logger::Instance().Info(
            "Verified D2Game.dll+0x011490 (CreateItem) @ " +
            FormatPtrHex(reinterpret_cast<std::uintptr_t>(createItemAddr)) + ".");
    }

    void* resetStatsAddr = reinterpret_cast<void*>(gameBase + kRvaResetStats);
    void* resetSkillsAddr = reinterpret_cast<void*>(gameBase + kRvaResetSkills);
    void* respecFinishAddr = reinterpret_cast<void*>(gameBase + kRvaRespecFinish);
    if (VerifyPrologue(resetStatsAddr, kResetStatsPrologue) &&
        VerifyPrologue(resetSkillsAddr, kResetSkillsPrologue) &&
        VerifyPrologue(respecFinishAddr, kRespecFinishPrologue)) {
        g_fnResetStats = reinterpret_cast<ResetStatsFn>(resetStatsAddr);
        g_fnResetSkills = resetSkillsAddr;
        g_fnRespecFinish = respecFinishAddr;
        g_respecSupported.store(true, std::memory_order_release);
        Logger::Instance().Info("Verified D2Game.dll respec sequence (0x0D29F0 / 0x0A1280 / 0x0EAF80).");
    } else {
        Logger::Instance().Warn("CorruptionHook: Respec prologue mismatch; respec button disabled.");
    }

    void* sendStatAddr = reinterpret_cast<void*>(gameBase + kRvaSendStatPacket);
    if (VerifyPrologue(sendStatAddr, kSendStatPacketPrologue)) {
        g_fnSendStatPacket = sendStatAddr;
        Logger::Instance().Info("Verified D2Game.dll+0x08BD00 (SendStatPacket).");
    }
    void* sendSkillAddr = reinterpret_cast<void*>(gameBase + kRvaSendSkillPacket);
    if (VerifyPrologue(sendSkillAddr, kSendSkillPacketPrologue)) {
        g_fnSendSkillPacket = sendSkillAddr;
        Logger::Instance().Info("Verified D2Game.dll+0x08D5F0 (SendSkillPacket).");
    }
    void* sendQuestAddr = reinterpret_cast<void*>(gameBase + kRvaSendQuestLog);
    if (VerifyPrologue(sendQuestAddr, kSendQuestLogPrologue)) {
        g_fnSendQuestLog = reinterpret_cast<SendQuestLogFn>(sendQuestAddr);
        Logger::Instance().Info("Verified D2Game.dll+0x035640 (SendQuestLog).");
    }

    void* teleportAddr = reinterpret_cast<void*>(gameBase + kRvaTeleportToLevel);
    if (VerifyPrologue(teleportAddr, kTeleportToLevelPrologue)) {
        g_fnTeleportToLevel = teleportAddr;
        g_portalsSupported.store(true, std::memory_order_release);
        Logger::Instance().Info("Verified D2Game.dll+0x09E170 (TeleportToLevel).");
    } else {
        Logger::Instance().Warn("CorruptionHook: TeleportToLevel prologue mismatch; Portals tab disabled.");
    }

    void* teleportXYAddr = reinterpret_cast<void*>(gameBase + kRvaTeleportToXY);
    if (VerifyPrologue(teleportXYAddr, kTeleportToXYPrologue)) {
        g_fnTeleportToXY = teleportXYAddr;
        Logger::Instance().Info("Verified D2Game.dll+0x0E19C0 (TeleportToXY).");
    } else {
        Logger::Instance().Warn("CorruptionHook: TeleportToXY prologue mismatch.");
    }

    void* spawnMonAddr = reinterpret_cast<void*>(gameBase + kRvaSpawnMonster);
    if (VerifyPrologue(spawnMonAddr, kSpawnMonsterPrologue)) {
        g_fnSpawnMonster = spawnMonAddr;
        g_spawnBossSupported.store(true, std::memory_order_release);
        Logger::Instance().Info("Verified D2Game.dll+0x0EF650 (SpawnMonster).");
    } else {
        Logger::Instance().Warn("CorruptionHook: SpawnMonster prologue mismatch; boss spawn disabled.");
    }

    if (HMODULE hPd2 = ::GetModuleHandleA("ProjectDiablo.dll")) {
        const auto pd2Base = reinterpret_cast<std::uintptr_t>(hPd2);
        void* createPortalAddr = reinterpret_cast<void*>(pd2Base + kPd2RvaCreatePortal);
        void* registerPortalAddr = reinterpret_cast<void*>(pd2Base + kPd2RvaRegisterPortal);
        if (VerifyPrologue(createPortalAddr, kPd2CreatePortalPrologue) &&
            VerifyPrologue(registerPortalAddr, kPd2RegisterPortalPrologue)) {
            g_fnPd2CreatePortal = reinterpret_cast<FnPd2CreatePortal>(createPortalAddr);
            g_fnPd2RegisterPortal = reinterpret_cast<FnPd2RegisterPortal>(registerPortalAddr);
            g_uberPortalsSupported.store(true, std::memory_order_release);
            Logger::Instance().Info("Verified ProjectDiablo.dll Uber portal functions (+0x38A370, +0x38A6F0).");
        } else {
            Logger::Instance().Warn("CorruptionHook: ProjectDiablo.dll Uber portal prologue mismatch; native Uber portals disabled.");
        }
    } else {
        Logger::Instance().Warn("CorruptionHook: ProjectDiablo.dll not loaded; native Uber portals disabled.");
    }

    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        Logger::Instance().Error(
            std::string("CorruptionHook: MH_Initialize() failed: ") + MH_StatusToString(status));
        return false;
    }

    status = MH_CreateHook(
        tickAddr,
        reinterpret_cast<void*>(&HookedGameTick),
        reinterpret_cast<void**>(&g_origGameTick));
    if (status != MH_OK) {
        Logger::Instance().Error(
            std::string("CorruptionHook: MH_CreateHook(D2Game+0x02CA20) failed: ") +
            MH_StatusToString(status));
        return false;
    }

    status = MH_EnableHook(tickAddr);
    if (status != MH_OK) {
        Logger::Instance().Error(
            std::string("CorruptionHook: MH_EnableHook(D2Game+0x02CA20) failed: ") +
            MH_StatusToString(status));
        MH_RemoveHook(tickAddr);
        return false;
    }

    g_gameTickTarget = tickAddr;
    g_installed.store(true, std::memory_order_release);
    g_directSupported.store(true, std::memory_order_release);
    Logger::Instance().Info(
        "Hooked D2Game.dll+0x02CA20 (GAME_ProcessPackets) @ " +
        FormatPtrHex(reinterpret_cast<std::uintptr_t>(tickAddr)) + ".");
    return true;
}

void Uninstall(bool processTerminating) {
    g_cursorArmed.store(false, std::memory_order_release);
    g_directSupported.store(false, std::memory_order_release);
    g_itemRollSupported.store(false, std::memory_order_release);
    g_respecSupported.store(false, std::memory_order_release);
    g_portalsSupported.store(false, std::memory_order_release);
    g_uberPortalsSupported.store(false, std::memory_order_release);
    g_spawnBossSupported.store(false, std::memory_order_release);

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_hasPendingItemRoll = false;
        g_pendingItemRoll = {};
        g_cursorArmedRequest = {};
        g_prevCursorItem = nullptr;
        g_cursorState = {};
        g_charSnapshot = {};
        g_pendingRespec = false;
        g_hasPendingStats = false;
        g_hasPendingSkills = false;
        g_pendingSkills.clear();
        g_hasPendingQuests = false;
        g_hasPendingCompleteAll = false;
        g_hasPendingReward = false;
        g_hasPendingRewardMask = false;
        g_hasPendingWaypoints = false;
        g_lastPerLevelPlayer = nullptr;
        g_lastPerLevelLvl = 0;
        g_appliedPerLevelBonus = {};
        g_appliedCbf = 0;
        g_appliedPmh = 0;
        g_hasPendingTeleport = false;
        g_pendingTeleportPreTown = 0;
        g_pendingTeleportDelayTicks = 0;
        g_pendingTeleportNudgeX = 0;
        g_pendingTeleportNudgeY = 0;
        g_pendingTeleportNudgeHops = 0;
        g_pendingTeleportToTargetXY = false;
        g_pendingTeleportTargetX = 0;
        g_pendingTeleportTargetY = 0;
        g_pendingTeleportTargetHops = 0;
        g_pendingTeleportPostSpawnId = -1;
        g_pendingTeleportPostSpawnX = 0;
        g_pendingTeleportPostSpawnY = 0;
        g_pendingUberPortal = false;
        g_pendingUberHopsLeft = 0;
        g_hasPendingSpawnBoss = false;
    }

    if (!processTerminating && g_installed.load(std::memory_order_acquire) && g_gameTickTarget) {
        MH_DisableHook(g_gameTickTarget);
        MH_RemoveHook(g_gameTickTarget);
        Logger::Instance().Info("CorruptionHook uninstalled cleanly.");
    }

    g_installed.store(false, std::memory_order_release);
    g_gameTickTarget = nullptr;
    g_origGameTick = nullptr;
    g_fnAssignProperty = nullptr;
    g_fnGetCursorItem = nullptr;
    g_fnGetUnitStat = nullptr;
    g_fnGetUnitBaseStat = nullptr;
    g_fnSetUnitStat = nullptr;
    g_fnAddUnitStat = nullptr;
    g_fnGetPlayerData = nullptr;
    g_fnAssignSkill = nullptr;
    g_fnSetUpdateFlag = nullptr;
    g_fnGetItemType = nullptr;
    g_fnInventoryUpdateItem = nullptr;
    g_fnSyncInventory = nullptr;
    g_fnSendItemPacket = nullptr;
    g_fnCreateItem = nullptr;
    g_fnResetStats = nullptr;
    g_fnResetSkills = nullptr;
    g_fnRespecFinish = nullptr;
    g_fnSendStatPacket = nullptr;
    g_fnSendSkillPacket = nullptr;
    g_fnSendQuestLog = nullptr;
    g_fnTeleportToLevel = nullptr;
    g_fnTeleportToXY = nullptr;
    g_fnSpawnMonster = nullptr;
    g_fnPd2CreatePortal = nullptr;
    g_fnPd2RegisterPortal = nullptr;
}

bool IsDirectSupported() {
    return g_directSupported.load(std::memory_order_acquire);
}

bool ArmCursor(const DirectCorruptRequest& request) {
    if (!g_directSupported.load(std::memory_order_acquire)) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorArmedRequest = request;
        g_cursorArmed.store(true, std::memory_order_release);
        g_lastDirectResult = "Cursor armed: " + request.summary +
            (request.lockCorruption ? " [Lock]" : " [Unlock]");
        g_lastDirectResultIsError = false;
    }

    Logger::Instance().Info(
        "Cursor armed: '" + request.summary + "'" +
        (request.lockCorruption ? " [Lock]" : " [Unlock]") + ".");
    return true;
}

void DisarmCursor() {
    bool wasArmed = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        wasArmed = g_cursorArmed.exchange(false, std::memory_order_release);
        g_cursorArmedRequest = {};
        if (wasArmed) {
            g_lastDirectResult = "Cursor disarmed.";
            g_lastDirectResultIsError = false;
        }
    }
    if (wasArmed) {
        Logger::Instance().Info("Cursor disarmed.");
    }
}

bool IsCursorArmed() {
    return g_cursorArmed.load(std::memory_order_acquire);
}

std::string GetCursorArmedSummary() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_cursorArmed.load(std::memory_order_relaxed) ? g_cursorArmedRequest.summary : std::string();
}

std::string GetCursorArmedStatsSummary() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_cursorArmed.load(std::memory_order_relaxed)) {
        return std::string();
    }
    return !g_cursorArmedRequest.statsSummary.empty()
        ? g_cursorArmedRequest.statsSummary
        : g_cursorArmedRequest.summary;
}

bool IsCursorArmedDesecration() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_cursorArmed.load(std::memory_order_relaxed) && g_cursorArmedRequest.isDesecration;
}

std::string GetCursorArmedPoolName() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_cursorArmed.load(std::memory_order_relaxed) ? g_cursorArmedRequest.poolName : std::string();
}

CursorItemState GetCursorItemState() {
    std::lock_guard<std::mutex> lock(g_mutex);
    const ULONGLONG now = ::GetTickCount64();
    if (g_lastTickMs == 0 || (now - g_lastTickMs) > 500) {
        return {};
    }
    return g_cursorState;
}

std::string GetLastDirectResult() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastDirectResult;
}

bool IsLastDirectResultError() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastDirectResultIsError;
}

bool IsItemRollSupported() {
    return g_itemRollSupported.load(std::memory_order_acquire) &&
           g_directSupported.load(std::memory_order_acquire);
}

bool QueueItemRoll(const ItemRollRequest& request) {
    if (!IsItemRollSupported()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingItemRoll = request;
    g_hasPendingItemRoll = true;
    g_lastItemRollResult = "Rolling: " + request.summary + "...";
    g_lastItemRollIsError = false;
    return true;
}

std::string GetLastItemRollResult() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastItemRollResult;
}

bool IsLastItemRollError() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastItemRollIsError;
}

bool IsRespecSupported() {
    return g_respecSupported.load(std::memory_order_acquire) &&
           g_directSupported.load(std::memory_order_acquire);
}

CharacterSnapshot GetCharacterSnapshot() {
    std::lock_guard<std::mutex> lock(g_mutex);
    const ULONGLONG now = ::GetTickCount64();
    if (g_lastTickMs == 0 || (now - g_lastTickMs) > 500) {
        return {};
    }
    return g_charSnapshot;
}

bool QueueRespec() {
    if (!IsRespecSupported()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingRespec = true;
    g_lastCharResult = "Respec queued...";
    g_lastCharIsError = false;
    return true;
}

bool QueueApplyStats(const CharacterStatsRequest& request) {
    if (!g_directSupported.load(std::memory_order_acquire)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingStats = request;
    g_hasPendingStats = true;
    g_lastCharResult = "Applying stats...";
    g_lastCharIsError = false;
    return true;
}

bool QueueApplySkills(const std::vector<std::pair<int, int>>& skills) {
    if (!g_directSupported.load(std::memory_order_acquire)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingSkills = skills;
    g_hasPendingSkills = true;
    g_lastCharResult = "Applying skill levels...";
    g_lastCharIsError = false;
    return true;
}

bool QueueApplyQuests(int difficulty, const std::array<bool, 42>& completed) {
    if (!g_directSupported.load(std::memory_order_acquire) || difficulty < 0 || difficulty > 2) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingQuestDiff = difficulty;
    g_pendingQuestBits = completed;
    g_hasPendingQuests = true;
    g_lastCharResult = "Updating quests...";
    g_lastCharIsError = false;
    return true;
}

bool QueueCompleteAllQuests(int difficulty) {
    if (!g_directSupported.load(std::memory_order_acquire) || difficulty < -1 || difficulty > 2) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingCompleteAllDiff = difficulty;
    g_hasPendingCompleteAll = true;
    g_lastCharResult = (difficulty < 0)
        ? "Completing all quests (all difficulties)..."
        : "Completing all quests for selected difficulty...";
    g_lastCharIsError = false;
    return true;
}

bool QueueGrantQuestReward(QuestRewardType reward) {
    if (!g_directSupported.load(std::memory_order_acquire)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingReward = reward;
    g_hasPendingReward = true;
    g_lastCharResult = "Granting quest reward...";
    g_lastCharIsError = false;
    return true;
}

bool QueueGrantQuestRewardsMask(uint32_t mask) {
    if (!g_directSupported.load(std::memory_order_acquire) || mask == 0) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingRewardMask = mask;
    g_hasPendingRewardMask = true;
    g_lastCharResult = "Granting eligible quest rewards...";
    g_lastCharIsError = false;
    return true;
}

const std::array<PerLevelModDef, kPerLevelModCount>& GetPerLevelModDefs() {
    return kPerLevelModDefs;
}

void SetPerLevelSettings(const PerLevelSettings& settings) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_perLevelSettings = settings;
}

PerLevelSettings GetPerLevelSettings() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_perLevelSettings;
}

bool QueueApplyWaypoints(int difficulty, uint64_t mask) {
    if (!g_directSupported.load(std::memory_order_acquire) || difficulty < 0 || difficulty > 2) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingWpDiff = difficulty;
    g_pendingWpMask = mask;
    g_hasPendingWaypoints = true;
    g_lastCharResult = "Updating waypoints...";
    g_lastCharIsError = false;
    return true;
}

std::string GetLastCharacterResult() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastCharResult;
}

bool IsLastCharacterError() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastCharIsError;
}

bool IsPortalsSupported() {
    return g_portalsSupported.load(std::memory_order_acquire) &&
           g_directSupported.load(std::memory_order_acquire);
}

bool IsUberPortalsSupported() {
    return g_uberPortalsSupported.load(std::memory_order_acquire) &&
           g_directSupported.load(std::memory_order_acquire);
}

bool IsSpawnBossSupported() {
    return g_spawnBossSupported.load(std::memory_order_acquire) &&
           g_directSupported.load(std::memory_order_acquire);
}

bool QueueTeleportToTown(int townLevelId, const std::string& label, int preTownLevelId) {
    if (!IsPortalsSupported()) return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingTeleportLevel = townLevelId;
    g_pendingTeleportPreTown = preTownLevelId;
    g_pendingTeleportDelayTicks = 0;
    g_pendingTeleportNudgeX = (townLevelId == 37) ? -25 : 0;
    g_pendingTeleportNudgeY = (townLevelId == 37) ? -25 : 0;
    g_pendingTeleportNudgeHops = (townLevelId == 37) ? 2 : 0;
    if (townLevelId == 108) {
        g_pendingTeleportToTargetXY = true;
        g_pendingTeleportTargetX = 7792;
        g_pendingTeleportTargetY = 5312;
        g_pendingTeleportTargetHops = 12;
        g_pendingTeleportPostSpawnId = 243;
        g_pendingTeleportPostSpawnX = 7792;
        g_pendingTeleportPostSpawnY = 5292;
    } else {
        g_pendingTeleportToTargetXY = false;
        g_pendingTeleportTargetX = 0;
        g_pendingTeleportTargetY = 0;
        g_pendingTeleportTargetHops = 0;
        g_pendingTeleportPostSpawnId = -1;
        g_pendingTeleportPostSpawnX = 0;
        g_pendingTeleportPostSpawnY = 0;
    }
    g_pendingTeleportLabel = label;
    g_hasPendingTeleport = true;
    g_lastPortalResult = "Teleporting to " + label + "...";
    g_lastPortalIsError = false;
    return true;
}

bool QueueOpenUberPortal(int destLevelId, int tier, const std::string& label) {
    if (!IsUberPortalsSupported()) return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingUberLevel = destLevelId;
    g_pendingUberTier = tier;
    g_pendingUberHopsLeft = 8;
    g_pendingUberLabel = label;
    g_pendingUberPortal = true;
    g_lastPortalResult = "Opening " + label + " portal...";
    g_lastPortalIsError = false;
    return true;
}

bool QueueSpawnBoss(int monsterId, const std::string& label) {
    if (!IsSpawnBossSupported()) return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pendingSpawnBossId = monsterId;
    g_pendingSpawnBossLabel = label;
    g_hasPendingSpawnBoss = true;
    g_lastPortalResult = "Spawning " + label + "...";
    g_lastPortalIsError = false;
    return true;
}

std::string GetLastPortalResult() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastPortalResult;
}

bool IsLastPortalError() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastPortalIsError;
}

bool IsInstalled() {
    return g_installed.load(std::memory_order_acquire);
}

} // namespace pd2dev::CorruptionHook
