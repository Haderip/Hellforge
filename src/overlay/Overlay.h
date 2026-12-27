#pragma once

#include "config/CorruptionConfig.h"
#include "config/ItemCreatorConfig.h"
#include "config/ItemSpawnerConfig.h"
#include "config/CharacterConfig.h"
#include "hooks/CorruptionHook.h"
#include "overlay/HellforgeTheme.h"
#include "overlay/SpriteLoader.h"

#include <Windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

struct ImGuiContext;

namespace pd2dev {

class Overlay {
public:
    void Configure(
        const std::filesystem::path& corruptionConfigPath,
        const CorruptionLoadResult& corruptionResult);
    void ConfigureItemCreator(
        const std::filesystem::path& itemCreatorConfigPath,
        const ItemCreatorLoadResult& itemCreatorResult);
    void ConfigureItemSpawner(const ItemSpawnerLoadResult& itemSpawnerResult);
    void ConfigureCharacter(const CharacterLoadResult& characterResult);

    // Must be called on the OpenGL render thread from the hooked wglSwapBuffers.
    void OnSwapBuffers(HDC hdc);

    // Must be called on the window thread from the subclassed WndProc.
    // Returns true if the message was consumed by the overlay.
    bool OnWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // Releases ImGui OpenGL3/Win32 backend resources and destroys the context.
    void ShutdownImGuiForContext();

    bool IsVisible() const { return m_visible.load(std::memory_order_acquire); }

private:
    bool InitImGuiForContext(HWND hwnd, HGLRC glCtx);
    void ReloadCorruptionConfig();
    void SyncSelectedOutcomeRolls();
    void ClampRollValuesToActiveRange();
    void RebuildEligibleAffixes();
    void RenderRollItemTab();
    void SyncSpawnerModValues();
    void RenderItemSpawnerTab();
    void SyncCharacterFromSnapshot(bool forceAll);
    void LoadPerLevelSettings();
    void SavePerLevelSettings() const;
    void RenderCharacterTab();
    void RenderPortalsTab();
    void RenderArmedCursorIndicator();
    void RenderDevInspectorWindow();

    std::atomic<bool> m_visible{false};
    bool m_glInitialized = false;
    bool m_loggedFirstFrame = false;

    HWND m_hwnd = nullptr;
    HGLRC m_glContext = nullptr;
    ImGuiContext* m_imguiCtx = nullptr;

    std::filesystem::path m_corruptionConfigPath;
    CorruptionConfigData m_corruptionCfg;
    bool m_hasCorruptionCfg = false;
    std::string m_corruptionStatusMsg;
    int m_selectedPoolIndex = 0;
    int m_selectedOutcomeIndex = 0;
    int m_corruptSubTab = 0; // 0 = Corruption, 1 = Desecration
    int m_selectedDesecrationIdx = 0;
    std::vector<int> m_desecrationRollValues;
    char m_outcomeFilter[64]{};
    bool m_cheatMode = false;
    int m_activeTab = 0; // 0 = Corruption/Desecration, 1 = Roll Item, 2 = Item Spawner, 3 = Character, 4 = Portals
    bool m_lockCorruption = true;
    bool m_unlockValues = false;
    bool m_allowBaseMismatch = false;
    std::vector<int> m_rollValues;

    // Roll Item (Item Creator) state
    struct AffixSlotSelection {
        int listIndex = 0; // index into eligible prefixes/suffixes
        std::array<int, 3> modValues{0, 0, 0};
        std::array<int, 3> modValues2{0, 0, 0}; // skill level for CTC mods
        bool isCustomCtc = false;
        int ctcTriggerIdx = 0;
        int ctcSkillIdx = 0;
        int ctcChance = 15;
        int ctcLevel = 15;
    };

    std::filesystem::path m_itemCreatorConfigPath;
    ItemCreatorConfigData m_itemCreatorCfg;
    bool m_hasItemCreatorCfg = false;
    std::string m_itemCreatorStatusMsg;
    std::vector<std::string> m_craftTypeNames;
    int m_rollCategoryIdx = 0;
    int m_rollBaseIdx = 0;
    int m_rollRarityIdx = 3; // 0=Low, 1=Normal, 2=Superior, 3=Magic, 4=Rare, 5=Crafted
    int m_rollCraftTypeIdx = 0;
    bool m_rollEthereal = false;
    bool m_selectSockets = false;
    int m_socketCount = 0;
    bool m_selectAffixAmount = false;
    bool m_unlockAffixCount = false;
    bool m_selectAffixes = false;
    bool m_selectRolls = false;
    int m_prefixCount = 1;
    int m_suffixCount = 1;
    std::vector<const AffixDef*> m_eligiblePrefixes;
    std::vector<const AffixDef*> m_eligibleSuffixes;
    std::array<AffixSlotSelection, 12> m_prefixSlots{};
    std::array<AffixSlotSelection, 12> m_suffixSlots{};
    std::array<int, 5> m_craftModValues{};

    // Item Spawner state
    ItemSpawnerConfigData m_spawnerCfg;
    bool m_hasSpawnerCfg = false;
    std::string m_spawnerStatusMsg;
    int m_spawnerGroupIdx = 0; // 0=Gems/Inf, 1=Runes, 2=Misc, 3=Maps, 4=Uber, 5=Uniques, 6=Sets
    int m_spawnerSubFilterIdx = 0; // 0 = All, 1+ = unique category or set name
    int m_spawnerSelectedIdx = 0;
    char m_spawnerFilter[64]{};
    bool m_spawnerFullStack = false;
    bool m_spawnerFacetLevelUp = false;
    bool m_spawnerSelectRolls = false;
    bool m_spawnerUnlockValues = false;
    std::vector<int> m_spawnerModValues;
    std::vector<int> m_spawnerModValues2;

    // Character tab state
    CharacterConfigData m_charCfg;
    bool m_hasCharCfg = false;
    std::string m_charCfgStatusMsg;
    int m_charSubTab = 0; // 0 = Stats, 1 = Quests, 2 = Waypoints
    bool m_charSyncedOnce = false;
    int m_charStr = 0;
    int m_charDex = 0;
    int m_charEnr = 0;
    int m_charVit = 0;
    int m_charLevel = 1;
    uint64_t m_charExp = 0;
    int m_charStatPts = 0;
    int m_charSkillPts = 0;
    std::map<int, int> m_charSkillEdits;
    int m_charQuestDiff = 0;
    std::array<std::array<bool, 42>, 3> m_charQuests{};
    std::array<int, 6> m_questRewardRedeems{};
    bool m_unlockQuestRewards = false;
    int m_charWpDiff = 0;
    std::array<uint64_t, 3> m_charWaypoints{};
    CorruptionHook::CharacterSnapshot m_lastCharSnap;
    CorruptionHook::PerLevelSettings m_perLevelCfg;
    std::filesystem::path m_perLevelSettingsPath;
    int m_uberTier = 0;

    SpriteLoader m_spriteLoader;
    HellforgeTheme m_theme;
};

} // namespace pd2dev
