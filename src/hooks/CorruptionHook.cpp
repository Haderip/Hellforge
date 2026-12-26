#include "hooks/CorruptionHook.h"
#include "core/Logger.h"

#include <Windows.h>
#include <MinHook.h>

#include <array>
#include <atomic>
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
constexpr int32_t kOrdInventoryUpdateItem = 10050;
constexpr int32_t kOrdUnitsSetUpdateFlag = 10201;
constexpr int32_t kOrdSetUnitStat = 10887;
constexpr int32_t kOrdItemsAssignProperty = 10914;
constexpr int32_t kOrdGetUnitStatSigned = 10973;
constexpr int32_t kOrdInventoryGetCursorItem = 11017;
constexpr int32_t kOrdItemsGetItemType = 11088;

// Verified D2Game.dll RVAs and prologues (timestamp 0x4B95C6B2)
constexpr std::uintptr_t kRvaCreateItem = 0x011490;
constexpr std::uintptr_t kRvaGameTick = 0x02CA20;
constexpr std::uintptr_t kRvaSyncInventory = 0x0D51A0;
constexpr std::uintptr_t kRvaSendItemPacket = 0x08D3D0;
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
constexpr uint32_t kItemActionCursorUpdate = 0x12;

// Verified property & stat IDs
constexpr int32_t kPropSock = 133;
constexpr int32_t kPropCorrupt = 270;
constexpr int32_t kPropCorruptNum = 271;
constexpr int32_t kStatQuantity = 70;
constexpr int32_t kStatCorrupted = 360;
constexpr int32_t kStatCorruptor = 361;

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
using SetUnitStatFn = void(__stdcall*)(void* pUnit, int nStat, int nValue, int nLayer);
using UnitsSetUpdateFlagFn = void(__stdcall*)(void* pPlayer, int flag);
using ItemsGetItemTypeFn = int(__stdcall*)(void* pItem);
using InventoryUpdateItemFn = void(__stdcall*)(void* pInventory, void* pItem);
using GameTickFn = void(__stdcall*)(void* pGame);
using CreateItemFn = void*(__stdcall*)(void* pGame, D2ItemDropStrc* pDrop, int nUnused);
using SyncInventoryFn = void(__stdcall*)(void* pGame, void* pPlayer, int flag);

ItemsAssignPropertyFn g_fnAssignProperty = nullptr;
InventoryGetCursorItemFn g_fnGetCursorItem = nullptr;
GetUnitStatSignedFn g_fnGetUnitStat = nullptr;
SetUnitStatFn g_fnSetUnitStat = nullptr;
UnitsSetUpdateFlagFn g_fnSetUpdateFlag = nullptr;
ItemsGetItemTypeFn g_fnGetItemType = nullptr;
InventoryUpdateItemFn g_fnInventoryUpdateItem = nullptr;
GameTickFn g_origGameTick = nullptr;
CreateItemFn g_fnCreateItem = nullptr;
SyncInventoryFn g_fnSyncInventory = nullptr;
void* g_fnSendItemPacket = nullptr;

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
        g_prevCursorItem = nullptr;
        g_lastTickMs = ::GetTickCount64();
        return;
    }

    void* pPlayer = *reinterpret_cast<void* const*>(clientBytes + 0x174);
    if (!pPlayer) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorState = {};
        g_prevCursorItem = nullptr;
        g_lastTickMs = ::GetTickCount64();
        return;
    }

    const auto* playerBytes = static_cast<const uint8_t*>(pPlayer);
    const uint32_t playerType = *reinterpret_cast<const uint32_t*>(playerBytes + 0x00);
    void* pInventory = *reinterpret_cast<void* const*>(playerBytes + 0x60);
    if (playerType != kUnitTypePlayer || !pInventory) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorState = {};
        g_prevCursorItem = nullptr;
        g_lastTickMs = ::GetTickCount64();
        return;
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
            state.isLocked = (corrupted != 0 || corruptor >= 1001);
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
    if (state.isLocked) {
        setResult("Clicked item is already corrupted (locked). Cursor disarmed.", true);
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
        D2PropertyStrc corruptProp{};
        corruptProp.nProperty = kPropCorrupt;
        corruptProp.nLayer = 0;
        corruptProp.nMin = (req.corruptId > 0) ? req.corruptId : 1;
        corruptProp.nMax = corruptProp.nMin;
        g_fnAssignProperty(pCursorItem, &corruptProp, 1);

        D2PropertyStrc corruptNumProp{};
        corruptNumProp.nProperty = kPropCorruptNum;
        corruptNumProp.nLayer = 0;
        corruptNumProp.nMin = 1001;
        corruptNumProp.nMax = 1001;
        g_fnAssignProperty(pCursorItem, &corruptNumProp, 1);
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
    oss << "Applied: " << req.summary
        << (req.lockCorruption ? " [Locked]" : " [Unlocked]");
    setResult(oss.str(), false);

    if (req.lockCorruption) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cursorState.isLocked = true;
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
    g_fnSetUnitStat = reinterpret_cast<SetUnitStatFn>(
        ::GetProcAddress(d2common, MAKEINTRESOURCEA(kOrdSetUnitStat)));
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

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_hasPendingItemRoll = false;
        g_pendingItemRoll = {};
        g_cursorArmedRequest = {};
        g_prevCursorItem = nullptr;
        g_cursorState = {};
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
    g_fnSetUnitStat = nullptr;
    g_fnSetUpdateFlag = nullptr;
    g_fnGetItemType = nullptr;
    g_fnInventoryUpdateItem = nullptr;
    g_fnSyncInventory = nullptr;
    g_fnSendItemPacket = nullptr;
    g_fnCreateItem = nullptr;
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

bool IsInstalled() {
    return g_installed.load(std::memory_order_acquire);
}

} // namespace pd2dev::CorruptionHook
