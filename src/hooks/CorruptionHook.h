#pragma once

#include <string>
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
    bool isSocketed = false;
};

struct DirectCorruptRequest {
    std::string summary;
    std::string statsSummary;
    std::string poolName;
    std::vector<int> allowedItemTypeIds;
    bool requireUnique = false;
    bool allowBaseMismatch = false;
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
CursorItemState GetCursorItemState();
std::string GetLastDirectResult();
bool IsLastDirectResultError();

// Item creator / roller (executed safely on the D2Game server tick thread).
bool IsItemRollSupported();
bool QueueItemRoll(const ItemRollRequest& request);
std::string GetLastItemRollResult();
bool IsLastItemRollError();

bool IsInstalled();

} // namespace pd2dev::CorruptionHook
