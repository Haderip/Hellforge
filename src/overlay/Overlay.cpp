#include "overlay/Overlay.h"
#include "core/Logger.h"
#include "hooks/CorruptionHook.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_win32.h>
#include <nlohmann/json.hpp>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace pd2dev {

namespace {

std::string FormatHandleHex(const void* handle) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0')
        << reinterpret_cast<std::uintptr_t>(handle);
    return oss.str();
}

std::string FormatRollsSummary(const std::vector<CorruptionRoll>& rolls) {
    if (rolls.empty()) {
        return "None";
    }

    std::ostringstream oss;
    for (std::size_t i = 0; i < rolls.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        const auto& r = rolls[i];
        if (r.minVal == r.maxVal) {
            oss << r.minVal << r.unit << ' ' << r.stat;
        } else {
            oss << r.minVal << '-' << r.maxVal << r.unit << ' ' << r.stat;
        }
    }
    return oss.str();
}

bool ContainsCaseInsensitive(const std::string& haystack, const char* needle) {
    if (!needle || needle[0] == '\0') {
        return true;
    }

    std::string lowerHay;
    lowerHay.reserve(haystack.size());
    for (char c : haystack) {
        lowerHay.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }

    std::string lowerNeedle;
    for (const char* p = needle; *p != '\0'; ++p) {
        lowerNeedle.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    }

    return lowerHay.find(lowerNeedle) != std::string::npos;
}

} // namespace

void Overlay::Configure(
    const std::filesystem::path& corruptionConfigPath,
    const CorruptionLoadResult& corruptionResult) {
    m_corruptionConfigPath = corruptionConfigPath;

    m_hasCorruptionCfg = corruptionResult.ok;
    if (corruptionResult.ok) {
        m_corruptionCfg = corruptionResult.data;
        m_corruptionStatusMsg = "Loaded successfully.";
    } else {
        m_corruptionCfg = {};
        m_corruptionStatusMsg = corruptionResult.error;
    }

    m_selectedPoolIndex = 0;
    m_selectedOutcomeIndex = 0;
    SyncSelectedOutcomeRolls();
}

void Overlay::ConfigureItemCreator(
    const std::filesystem::path& itemCreatorConfigPath,
    const ItemCreatorLoadResult& itemCreatorResult) {
    m_itemCreatorConfigPath = itemCreatorConfigPath;
    if (itemCreatorConfigPath.has_parent_path()) {
        // configDir is parent of item_creator.json; gameDir is parent of configDir
        const std::filesystem::path configDir = itemCreatorConfigPath.parent_path();
        if (configDir.has_parent_path()) {
            const std::filesystem::path gameDir = configDir.parent_path();
            m_spriteLoader.SetGameDirectory(gameDir);
            m_theme.SetAssetDirectory(gameDir / "assets");
        }
    }
    m_hasItemCreatorCfg = itemCreatorResult.ok;
    if (itemCreatorResult.ok) {
        m_itemCreatorCfg = itemCreatorResult.data;
        m_craftTypeNames = GetCraftTypeNames(m_itemCreatorCfg);
        m_itemCreatorStatusMsg = "Loaded successfully.";
    } else {
        m_itemCreatorCfg = {};
        m_craftTypeNames.clear();
        m_itemCreatorStatusMsg = itemCreatorResult.error;
    }

    m_rollCategoryIdx = 0;
    m_rollBaseIdx = 0;
    m_rollRarityIdx = 3; // Magic
    m_rollCraftTypeIdx = 0;
    RebuildEligibleAffixes();
}

void Overlay::ConfigureItemSpawner(const ItemSpawnerLoadResult& itemSpawnerResult) {
    m_hasSpawnerCfg = itemSpawnerResult.ok;
    if (itemSpawnerResult.ok) {
        m_spawnerCfg = itemSpawnerResult.data;
        m_spawnerStatusMsg = "Loaded successfully.";
    } else {
        m_spawnerCfg = {};
        m_spawnerStatusMsg = itemSpawnerResult.error;
    }
    m_spawnerGroupIdx = 0;
    m_spawnerSubFilterIdx = 0;
    m_spawnerSelectedIdx = 0;
    SyncSpawnerModValues();
}

void Overlay::ConfigureCharacter(const CharacterLoadResult& characterResult) {
    m_hasCharCfg = characterResult.ok;
    if (characterResult.ok) {
        m_charCfg = characterResult.data;
        m_charCfgStatusMsg = "Loaded successfully.";
    } else {
        m_charCfg = {};
        m_charCfgStatusMsg = characterResult.error;
    }
    m_charSyncedOnce = false;
    m_charSkillEdits.clear();
    if (m_corruptionConfigPath.has_parent_path()) {
        m_perLevelSettingsPath = m_corruptionConfigPath.parent_path() / "per_level_settings.json";
    }
    LoadPerLevelSettings();
}

void Overlay::LoadPerLevelSettings() {
    m_perLevelCfg = {};
    if (!m_perLevelSettingsPath.empty()) {
        std::ifstream file(m_perLevelSettingsPath, std::ios::in);
        if (file.is_open()) {
            try {
                nlohmann::json j;
                file >> j;
                if (j.is_object()) {
                    m_perLevelCfg.statsPerLevel = j.value("stats_per_level", 5.0);
                    m_perLevelCfg.skillsPerLevel = j.value("skills_per_level", 1.0);
                    const auto& defs = CorruptionHook::GetPerLevelModDefs();
                    for (std::size_t i = 0; i < defs.size(); ++i) {
                        m_perLevelCfg.mods[i] = j.value(defs[i].key, 0.0);
                    }
                    if (j.contains("flat_bonuses") && j["flat_bonuses"].is_object()) {
                        const auto& fb = j["flat_bonuses"];
                        for (std::size_t i = 0; i < defs.size(); ++i) {
                            m_perLevelCfg.flatBonuses[i] = fb.value(defs[i].key, 0);
                        }
                    }
                    m_perLevelCfg.cannotBeFrozen = j.value("cannot_be_frozen", false);
                    m_perLevelCfg.preventMonsterHeal = j.value("prevent_monster_heal", false);
                }
            } catch (const std::exception& ex) {
                Logger::Instance().Warn(std::string("Failed to parse per_level_settings.json: ") + ex.what());
            }
        }
    }
    CorruptionHook::SetPerLevelSettings(m_perLevelCfg);
}

void Overlay::SavePerLevelSettings() const {
    if (m_perLevelSettingsPath.empty()) {
        return;
    }
    try {
        nlohmann::json j = {
            {"stats_per_level", m_perLevelCfg.statsPerLevel},
            {"skills_per_level", m_perLevelCfg.skillsPerLevel},
        };
        nlohmann::json fb = nlohmann::json::object();
        const auto& defs = CorruptionHook::GetPerLevelModDefs();
        for (std::size_t i = 0; i < defs.size(); ++i) {
            j[defs[i].key] = m_perLevelCfg.mods[i];
            if (m_perLevelCfg.flatBonuses[i] != 0) {
                fb[defs[i].key] = m_perLevelCfg.flatBonuses[i];
            }
        }
        j["flat_bonuses"] = fb;
        j["cannot_be_frozen"] = m_perLevelCfg.cannotBeFrozen;
        j["prevent_monster_heal"] = m_perLevelCfg.preventMonsterHeal;
        std::ofstream file(m_perLevelSettingsPath, std::ios::out | std::ios::trunc);
        if (file.is_open()) {
            file << j.dump(2) << "\n";
        }
    } catch (const std::exception& ex) {
        Logger::Instance().Warn(std::string("Failed to save per_level_settings.json: ") + ex.what());
    }
}

void Overlay::SyncSpawnerModValues() {
    m_spawnerModValues.clear();
    m_spawnerModValues2.clear();
    if (!m_hasSpawnerCfg) {
        return;
    }
    if (m_spawnerGroupIdx != 5 && m_spawnerGroupIdx != 6) {
        return;
    }
    const auto& list = (m_spawnerGroupIdx == 5) ? m_spawnerCfg.uniques : m_spawnerCfg.sets;
    if (list.empty()) {
        return;
    }
    if (m_spawnerSelectedIdx < 0 || m_spawnerSelectedIdx >= static_cast<int>(list.size())) {
        m_spawnerSelectedIdx = 0;
    }
    const auto& item = list[static_cast<std::size_t>(m_spawnerSelectedIdx)];
    const bool useAlt = (m_spawnerFacetLevelUp && item.altFileIndex >= 0 && !item.altMods.empty());
    const auto& activeMods = useAlt ? item.altMods : item.mods;
    m_spawnerModValues.reserve(activeMods.size());
    m_spawnerModValues2.reserve(activeMods.size());
    for (const auto& m : activeMods) {
        if (m.isCtc || m.isCharged) {
            m_spawnerModValues.push_back(m.minVal);
            m_spawnerModValues2.push_back(m.maxVal);
        } else {
            m_spawnerModValues.push_back(m.maxVal);
            m_spawnerModValues2.push_back(0);
        }
    }
}

void Overlay::RebuildEligibleAffixes() {
    m_eligiblePrefixes.clear();
    m_eligibleSuffixes.clear();
    if (!m_hasItemCreatorCfg || m_itemCreatorCfg.categories.empty()) {
        return;
    }
    if (m_rollCategoryIdx < 0 || m_rollCategoryIdx >= static_cast<int>(m_itemCreatorCfg.categories.size())) {
        m_rollCategoryIdx = 0;
    }
    const auto& cat = m_itemCreatorCfg.categories[static_cast<std::size_t>(m_rollCategoryIdx)];
    if (cat.items.empty()) {
        m_rollBaseIdx = 0;
        return;
    }
    if (m_rollBaseIdx < 0 || m_rollBaseIdx >= static_cast<int>(cat.items.size())) {
        m_rollBaseIdx = 0;
    }
    const auto& item = cat.items[static_cast<std::size_t>(m_rollBaseIdx)];
    const bool forRareOrCrafted = (m_rollRarityIdx == 4 || m_rollRarityIdx == 5);

    for (const auto& p : m_itemCreatorCfg.prefixes) {
        if (IsAffixEligibleForItem(p, item, forRareOrCrafted)) {
            m_eligiblePrefixes.push_back(&p);
        }
    }
    for (const auto& s : m_itemCreatorCfg.suffixes) {
        bool hasCtc = false;
        for (const auto& m : s.mods) {
            if (m.isCtc) {
                hasCtc = true;
                break;
            }
        }
        if (hasCtc) {
            continue;
        }
        if (IsAffixEligibleForItem(s, item, forRareOrCrafted)) {
            m_eligibleSuffixes.push_back(&s);
        }
    }

    auto syncSlots = [](std::array<AffixSlotSelection, 12>& slots, const std::vector<const AffixDef*>& list) {
        for (auto& slot : slots) {
            if (list.empty()) {
                slot.listIndex = 0;
                slot.modValues = {0, 0, 0};
                slot.modValues2 = {0, 0, 0};
                continue;
            }
            if (slot.listIndex < 0 || slot.listIndex >= static_cast<int>(list.size())) {
                slot.listIndex = 0;
            }
            const auto* aff = list[static_cast<std::size_t>(slot.listIndex)];
            for (std::size_t m = 0; m < 3; ++m) {
                if (m < aff->mods.size()) {
                    const auto& mod = aff->mods[m];
                    if (mod.isCtc) {
                        slot.modValues[m] = mod.minVal;  // % chance
                        slot.modValues2[m] = mod.maxVal; // skill level
                    } else if (mod.isCharged) {
                        slot.modValues[m] = mod.minVal;
                        slot.modValues2[m] = mod.maxVal;
                    } else {
                        slot.modValues[m] = mod.maxVal;
                        slot.modValues2[m] = 0;
                    }
                } else {
                    slot.modValues[m] = 0;
                    slot.modValues2[m] = 0;
                }
            }
        }
    };
    syncSlots(m_prefixSlots, m_eligiblePrefixes);
    syncSlots(m_suffixSlots, m_eligibleSuffixes);

    m_craftModValues = {0, 0, 0, 0, 0};
    if (!m_craftTypeNames.empty()) {
        if (m_rollCraftTypeIdx < 0 || m_rollCraftTypeIdx >= static_cast<int>(m_craftTypeNames.size())) {
            m_rollCraftTypeIdx = 0;
        }
        const auto* rec = FindCraftRecipeForItem(
            m_itemCreatorCfg,
            m_craftTypeNames[static_cast<std::size_t>(m_rollCraftTypeIdx)],
            item);
        if (rec) {
            for (std::size_t i = 0; i < rec->mods.size() && i < 5; ++i) {
                m_craftModValues[i] = rec->mods[i].maxVal;
            }
        }
    }
}

bool Overlay::InitImGuiForContext(HWND hwnd, HGLRC glCtx) {
    IMGUI_CHECKVERSION();
    m_imguiCtx = ImGui::CreateContext();
    if (!m_imguiCtx) {
        Logger::Instance().Error("ImGui::CreateContext() returned null.");
        return false;
    }
    ImGui::SetCurrentContext(m_imguiCtx);

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    m_theme.Init(io);

    if (!ImGui_ImplWin32_InitForOpenGL(hwnd)) {
        Logger::Instance().Error("ImGui_ImplWin32_InitForOpenGL() failed.");
        ImGui::DestroyContext(m_imguiCtx);
        m_imguiCtx = nullptr;
        return false;
    }

    if (!ImGui_ImplOpenGL3_Init("#version 130")) {
        Logger::Instance().Error("ImGui_ImplOpenGL3_Init(\"#version 130\") failed.");
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(m_imguiCtx);
        m_imguiCtx = nullptr;
        return false;
    }

    m_hwnd = hwnd;
    m_glContext = glCtx;
    m_glInitialized = true;
    m_loggedFirstFrame = false;

    std::ostringstream oss;
    oss << "Live ImGui OpenGL3 overlay initialized (Dear ImGui " << IMGUI_VERSION
        << ", HWND=" << FormatHandleHex(hwnd)
        << ", HGLRC=" << FormatHandleHex(glCtx)
        << ", GLSL=#version 130, hotkey=INSERT).";
    Logger::Instance().Info(oss.str());
    return true;
}

void Overlay::ShutdownImGuiForContext() {
    if (!m_glInitialized) {
        return;
    }

    if (m_imguiCtx) {
        m_spriteLoader.Clear();
        m_theme.Shutdown();
        ImGui::SetCurrentContext(m_imguiCtx);
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(m_imguiCtx);
        m_imguiCtx = nullptr;
    }

    m_hwnd = nullptr;
    m_glContext = nullptr;
    m_glInitialized = false;
    m_loggedFirstFrame = false;
    Logger::Instance().Info("Live ImGui OpenGL3 overlay shut down cleanly.");
}

void Overlay::OnSwapBuffers(HDC hdc) {
    if (!hdc) {
        return;
    }

    const HGLRC glCtx = ::wglGetCurrentContext();
    const HWND hwnd = ::WindowFromDC(hdc);
    if (!glCtx || !hwnd) {
        return;
    }

    if (!m_glInitialized) {
        if (!InitImGuiForContext(hwnd, glCtx)) {
            return;
        }
    } else if (glCtx != m_glContext || hwnd != m_hwnd) {
        std::ostringstream oss;
        oss << "OpenGL context/window changed (old HWND=" << FormatHandleHex(m_hwnd)
            << ", HGLRC=" << FormatHandleHex(m_glContext)
            << " -> new HWND=" << FormatHandleHex(hwnd)
            << ", HGLRC=" << FormatHandleHex(glCtx) << "). Reinitializing ImGui.";
        Logger::Instance().Warn(oss.str());
        ShutdownImGuiForContext();
        if (!InitImGuiForContext(hwnd, glCtx)) {
            return;
        }
    }

    ImGui::SetCurrentContext(m_imguiCtx);

    const bool visible = m_visible.load(std::memory_order_acquire);
    const bool cursorArmed = CorruptionHook::IsCursorArmed();
    if (!visible && !cursorArmed) {
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    io.MouseDrawCursor = visible;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (visible) {
        RenderDevInspectorWindow();
    }
    if (cursorArmed) {
        RenderArmedCursorIndicator();
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    if (visible && !m_loggedFirstFrame) {
        const ImDrawData* drawData = ImGui::GetDrawData();
        RECT rc{};
        ::GetClientRect(hwnd, &rc);
        std::ostringstream oss;
        oss << "Rendered first live OpenGL3 ImGui frame ("
            << "client=" << (rc.right - rc.left) << "x" << (rc.bottom - rc.top)
            << ", cmdLists=" << (drawData ? drawData->CmdListsCount : 0)
            << ", totalVtx=" << (drawData ? drawData->TotalVtxCount : 0)
            << ", totalIdx=" << (drawData ? drawData->TotalIdxCount : 0)
            << ").";
        Logger::Instance().Info(oss.str());
        m_loggedFirstFrame = true;
    }
}

bool Overlay::OnWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN && wParam == VK_INSERT && (lParam & (1LL << 30)) == 0) {
        const bool nextVisible = !m_visible.load(std::memory_order_acquire);
        m_visible.store(nextVisible, std::memory_order_release);
        Logger::Instance().Info(
            std::string("Overlay toggled via VK_INSERT -> ") + (nextVisible ? "VISIBLE" : "HIDDEN"));
        return true;
    }

    const bool visible = m_visible.load(std::memory_order_acquire);
    if (!visible) {
        if (msg == WM_KEYDOWN && wParam == VK_ESCAPE && (lParam & (1LL << 30)) == 0 &&
            CorruptionHook::IsCursorArmed()) {
            CorruptionHook::DisarmCursor();
            return true;
        }
        return false;
    }

    if (!m_glInitialized || !m_imguiCtx) {
        return false;
    }

    ImGui::SetCurrentContext(m_imguiCtx);
    ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam);

    const ImGuiIO& io = ImGui::GetIO();

    switch (msg) {
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
        case WM_MBUTTONDBLCLK:
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
            return io.WantCaptureMouse;

        case WM_KEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP:
        case WM_CHAR:
            return io.WantCaptureKeyboard;

        default:
            return false;
    }
}

void Overlay::SyncSelectedOutcomeRolls() {
    m_rollValues.clear();
    if (!m_hasCorruptionCfg || m_corruptionCfg.pools.empty()) {
        return;
    }

    if (m_selectedPoolIndex < 0 || m_selectedPoolIndex >= static_cast<int>(m_corruptionCfg.pools.size())) {
        m_selectedPoolIndex = 0;
    }

    const auto& pool = m_corruptionCfg.pools[static_cast<std::size_t>(m_selectedPoolIndex)];
    if (pool.outcomes.empty()) {
        m_selectedOutcomeIndex = 0;
        return;
    }

    if (m_selectedOutcomeIndex < 0 || m_selectedOutcomeIndex >= static_cast<int>(pool.outcomes.size())) {
        m_selectedOutcomeIndex = 0;
    }

    const auto& outcome = pool.outcomes[static_cast<std::size_t>(m_selectedOutcomeIndex)];
    m_rollValues.reserve(outcome.rolls.size());
    for (const auto& roll : outcome.rolls) {
        m_rollValues.push_back(roll.maxVal);
    }
}

void Overlay::ClampRollValuesToActiveRange() {
    if (!m_hasCorruptionCfg || m_corruptionCfg.pools.empty()) {
        return;
    }
    if (m_selectedPoolIndex < 0 || m_selectedPoolIndex >= static_cast<int>(m_corruptionCfg.pools.size())) {
        return;
    }
    const auto& pool = m_corruptionCfg.pools[static_cast<std::size_t>(m_selectedPoolIndex)];
    if (m_selectedOutcomeIndex < 0 || m_selectedOutcomeIndex >= static_cast<int>(pool.outcomes.size())) {
        return;
    }
    const auto& outcome = pool.outcomes[static_cast<std::size_t>(m_selectedOutcomeIndex)];
    const bool valuesUnlocked = m_cheatMode && m_unlockValues;
    for (std::size_t i = 0; i < outcome.rolls.size() && i < m_rollValues.size(); ++i) {
        const auto& roll = outcome.rolls[i];
        const int activeMin = valuesUnlocked ? roll.unlockedMin : roll.minVal;
        const int activeMax = valuesUnlocked ? roll.unlockedMax : roll.maxVal;
        if (m_rollValues[i] < activeMin) {
            m_rollValues[i] = activeMin;
        } else if (m_rollValues[i] > activeMax) {
            m_rollValues[i] = activeMax;
        }
    }
}

void Overlay::ReloadCorruptionConfig() {
    if (m_corruptionConfigPath.empty()) {
        m_corruptionStatusMsg = "No corruption config path configured.";
        Logger::Instance().Warn(m_corruptionStatusMsg);
        return;
    }

    const CorruptionLoadResult res = LoadCorruptionConfig(m_corruptionConfigPath);
    if (res.ok) {
        m_corruptionCfg = res.data;
        m_hasCorruptionCfg = true;
        if (m_selectedPoolIndex >= static_cast<int>(m_corruptionCfg.pools.size())) {
            m_selectedPoolIndex = 0;
            m_selectedOutcomeIndex = 0;
        }
        SyncSelectedOutcomeRolls();
        std::ostringstream oss;
        oss << "Reloaded corruption config: pools=" << m_corruptionCfg.pools.size()
            << ", total_outcomes=" << m_corruptionCfg.totalOutcomes << ".";
        m_corruptionStatusMsg = oss.str();
        Logger::Instance().Info(m_corruptionStatusMsg);
    } else {
        m_corruptionStatusMsg = "Reload failed: " + res.error;
        Logger::Instance().Error(m_corruptionStatusMsg);
    }
}

void Overlay::RenderArmedCursorIndicator() {
    POINT pt{};
    if (!::GetCursorPos(&pt) || !m_hwnd) {
        return;
    }
    ::ScreenToClient(m_hwnd, &pt);

    const ImVec2 pos(static_cast<float>(pt.x), static_cast<float>(pt.y));
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    if (!draw) {
        return;
    }

    // Soft crimson glow ring around the cursor tip
    draw->AddCircleFilled(pos, 14.0f, IM_COL32(255, 40, 40, 45), 24);
    draw->AddCircle(pos, 11.0f, IM_COL32(255, 70, 70, 210), 24, 2.0f);

    // Bright crimson gauntlet/arrow pointer overlay anchored at cursor tip
    const ImVec2 tip = pos;
    const ImVec2 p1(pos.x + 2.0f, pos.y + 20.0f);
    const ImVec2 p2(pos.x + 7.0f, pos.y + 15.0f);
    const ImVec2 p3(pos.x + 15.0f, pos.y + 16.0f);
    draw->AddTriangleFilled(tip, p1, p2, IM_COL32(255, 45, 45, 245));
    draw->AddTriangleFilled(tip, p2, p3, IM_COL32(200, 20, 20, 245));
    draw->AddLine(tip, p1, IM_COL32(255, 220, 180, 255), 1.5f);
    draw->AddLine(p1, p2, IM_COL32(255, 220, 180, 255), 1.5f);
    draw->AddLine(p2, p3, IM_COL32(255, 220, 180, 255), 1.5f);
    draw->AddLine(p3, tip, IM_COL32(255, 220, 180, 255), 1.5f);

    // "ARMED" multi-line badge offset down-right:
    //   ARMED
    //   CORRUPTION | DESECRATION
    //   <Pool>
    //   <Stats>
    const bool isDesecration = CorruptionHook::IsCursorArmedDesecration();
    const char* headerText = "ARMED";
    const char* modeText = isDesecration ? "DESECRATION" : "CORRUPTION";
    const std::string poolText = CorruptionHook::GetCursorArmedPoolName();
    const std::string armedStats = CorruptionHook::GetCursorArmedStatsSummary();

    const ImVec2 headerSize = ImGui::CalcTextSize(headerText);
    const ImVec2 modeSize = ImGui::CalcTextSize(modeText);
    const ImVec2 poolSize = poolText.empty() ? ImVec2(0.0f, 0.0f) : ImGui::CalcTextSize(poolText.c_str());
    const ImVec2 statsSize = armedStats.empty() ? ImVec2(0.0f, 0.0f) : ImGui::CalcTextSize(armedStats.c_str());

    float badgeW = headerSize.x;
    if (modeSize.x > badgeW) badgeW = modeSize.x;
    if (poolSize.x > badgeW) badgeW = poolSize.x;
    if (statsSize.x > badgeW) badgeW = statsSize.x;

    const float lineGap = 2.0f;
    float badgeH = headerSize.y + lineGap + modeSize.y;
    if (!poolText.empty()) badgeH += lineGap + poolSize.y;
    if (!armedStats.empty()) badgeH += lineGap + statsSize.y;

    const ImU32 bgCol = isDesecration ? IM_COL32(34, 10, 44, 232) : IM_COL32(40, 8, 8, 230);
    const ImU32 borderCol = isDesecration ? IM_COL32(195, 95, 255, 240) : IM_COL32(255, 65, 65, 240);
    const ImU32 modeCol = isDesecration ? IM_COL32(215, 130, 255, 255) : IM_COL32(255, 195, 85, 255);

    const ImVec2 labelPos(pos.x + 18.0f, pos.y + 18.0f);
    draw->AddRectFilled(
        ImVec2(labelPos.x - 5.0f, labelPos.y - 3.0f),
        ImVec2(labelPos.x + badgeW + 5.0f, labelPos.y + badgeH + 3.0f),
        bgCol,
        3.0f);
    draw->AddRect(
        ImVec2(labelPos.x - 5.0f, labelPos.y - 3.0f),
        ImVec2(labelPos.x + badgeW + 5.0f, labelPos.y + badgeH + 3.0f),
        borderCol,
        3.0f);

    float cy = labelPos.y;
    draw->AddText(ImVec2(labelPos.x, cy), IM_COL32(255, 190, 190, 255), headerText);
    cy += headerSize.y + lineGap;
    draw->AddText(ImVec2(labelPos.x, cy), modeCol, modeText);
    cy += modeSize.y + lineGap;
    if (!poolText.empty()) {
        draw->AddText(ImVec2(labelPos.x, cy), IM_COL32(220, 220, 235, 255), poolText.c_str());
        cy += poolSize.y + lineGap;
    }
    if (!armedStats.empty()) {
        draw->AddText(ImVec2(labelPos.x, cy), IM_COL32(255, 235, 220, 255), armedStats.c_str());
    }
}

void Overlay::RenderDevInspectorWindow() {
    bool open = m_visible.load(std::memory_order_acquire);
    const ImGuiIO& io = ImGui::GetIO();
    const float defaultW = (io.DisplaySize.x > 0.0f) ? (io.DisplaySize.x * 0.5f) : 720.0f;
    const float defaultH = (io.DisplaySize.y > 0.0f) ? io.DisplaySize.y : 720.0f;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(defaultW, defaultH), ImGuiCond_FirstUseEver);
    const ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin("Hellforge", &open, winFlags)) {
        if (!open) {
            m_visible.store(false, std::memory_order_release);
            Logger::Instance().Info("Overlay closed via window close button -> HIDDEN");
        }
        ImGui::End();
        return;
    }

    m_theme.DrawStoneWindowFrame("HELLFORGE", nullptr, &open);

    if (!open) {
        m_visible.store(false, std::memory_order_release);
        Logger::Instance().Info("Overlay closed via window close button -> HIDDEN");
    }

    // Window auto-size / snap bar (visible on all tabs)
    {
        const float W = (io.DisplaySize.x > 0.0f) ? io.DisplaySize.x : 1440.0f;
        const float H = (io.DisplaySize.y > 0.0f) ? io.DisplaySize.y : 720.0f;
        const float halfW = W * 0.5f;
        const float halfH = H * 0.5f;
        auto snapWin = [](ImVec2 pos, ImVec2 size) {
            ImGui::SetWindowPos(pos, ImGuiCond_Always);
            ImGui::SetWindowSize(size, ImGuiCond_Always);
        };
        ImGui::TextDisabled("Layout:");
        ImGui::SameLine();
        if (ImGui::SmallButton("Left"))         snapWin(ImVec2(0.0f, 0.0f),   ImVec2(halfW, H));
        ImGui::SameLine();
        if (ImGui::SmallButton("Right"))        snapWin(ImVec2(halfW, 0.0f),  ImVec2(halfW, H));
        ImGui::SameLine();
        if (ImGui::SmallButton("Top Left"))     snapWin(ImVec2(0.0f, 0.0f),   ImVec2(halfW, halfH));
        ImGui::SameLine();
        if (ImGui::SmallButton("Bottom Left"))  snapWin(ImVec2(0.0f, halfH),  ImVec2(halfW, halfH));
        ImGui::SameLine();
        if (ImGui::SmallButton("Top Right"))    snapWin(ImVec2(halfW, 0.0f),  ImVec2(halfW, halfH));
        ImGui::SameLine();
        if (ImGui::SmallButton("Bottom Right")) snapWin(ImVec2(halfW, halfH), ImVec2(halfW, halfH));
    }

    // Custom gothic tab strip
    const float tabAvail = ImGui::GetContentRegionAvail().x;
    const float tabGap = 6.0f;
    const float tabW = (tabAvail - tabGap * 4.0f) / 5.0f;
    if (m_theme.DrawGothicTab("Corruption/Desecration", m_activeTab == 0, tabW)) {
        m_activeTab = 0;
    }
    ImGui::SameLine(0.0f, tabGap);
    if (m_theme.DrawGothicTab("Roll Item", m_activeTab == 1, tabW)) {
        m_activeTab = 1;
    }
    ImGui::SameLine(0.0f, tabGap);
    if (m_theme.DrawGothicTab("Item Spawner", m_activeTab == 2, tabW)) {
        m_activeTab = 2;
    }
    ImGui::SameLine(0.0f, tabGap);
    if (m_theme.DrawGothicTab("Character", m_activeTab == 3, tabW)) {
        m_activeTab = 3;
        SyncCharacterFromSnapshot(false);
    }
    ImGui::SameLine(0.0f, tabGap);
    if (m_theme.DrawGothicTab("Portals", m_activeTab == 4, tabW)) {
        m_activeTab = 4;
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (m_activeTab == 0) {
        const float subGap = 6.0f;
        const float subW = (ImGui::GetContentRegionAvail().x - subGap) * 0.5f;
        if (m_theme.DrawGothicTab("Corruption", m_corruptSubTab == 0, subW)) {
            m_corruptSubTab = 0;
        }
        ImGui::SameLine(0.0f, subGap);
        if (m_theme.DrawGothicTab("Desecration", m_corruptSubTab == 1, subW)) {
            m_corruptSubTab = 1;
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (m_corruptSubTab == 0) {
            if (ImGui::Button("Reload JSON")) {
                ReloadCorruptionConfig();
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(m_corruptionStatusMsg.c_str());
            ImGui::Separator();

            if (!m_hasCorruptionCfg || m_corruptionCfg.pools.empty()) {
                ImGui::TextUnformatted("No corruption pools loaded.");
            } else {
                const char* preview = m_corruptionCfg.pools[static_cast<std::size_t>(m_selectedPoolIndex)].displayName.c_str();
                if (ImGui::BeginCombo("Pool", preview)) {
                    for (int i = 0; i < static_cast<int>(m_corruptionCfg.pools.size()); ++i) {
                        const bool isSelected = (m_selectedPoolIndex == i);
                        if (ImGui::Selectable(m_corruptionCfg.pools[static_cast<std::size_t>(i)].displayName.c_str(), isSelected)) {
                            if (m_selectedPoolIndex != i) {
                                m_selectedPoolIndex = i;
                                m_selectedOutcomeIndex = 0;
                                SyncSelectedOutcomeRolls();
                            }
                        }
                        if (isSelected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::InputTextWithHint(
                    "Filter",
                    "Search outcomes/stats...",
                    m_outcomeFilter,
                    sizeof(m_outcomeFilter));

                const auto& pool = m_corruptionCfg.pools[static_cast<std::size_t>(m_selectedPoolIndex)];
                if (ImGui::BeginTable("OutcomesTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, ImVec2(0.0f, 230.0f))) {
                    ImGui::TableSetupColumn("Outcome", ImGuiTableColumnFlags_WidthStretch, 0.42f);
                    ImGui::TableSetupColumn("Rolls", ImGuiTableColumnFlags_WidthStretch, 0.58f);
                    ImGui::TableHeadersRow();

                    for (int i = 0; i < static_cast<int>(pool.outcomes.size()); ++i) {
                        const auto& outcome = pool.outcomes[static_cast<std::size_t>(i)];
                        const std::string summary = FormatRollsSummary(outcome.rolls);
                        if (!ContainsCaseInsensitive(outcome.label, m_outcomeFilter) &&
                            !ContainsCaseInsensitive(summary, m_outcomeFilter)) {
                            continue;
                        }
                        const bool isSelected = (m_selectedOutcomeIndex == i);

                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        if (ImGui::Selectable(
                                outcome.label.c_str(),
                                isSelected,
                                ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
                            if (m_selectedOutcomeIndex != i) {
                                m_selectedOutcomeIndex = i;
                                SyncSelectedOutcomeRolls();
                            }
                        }
                        if (isSelected) {
                            ImGui::SetItemDefaultFocus();
                        }

                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(summary.c_str());
                    }
                    ImGui::EndTable();
                }

                if (!pool.outcomes.empty() &&
                    m_selectedOutcomeIndex >= 0 &&
                    m_selectedOutcomeIndex < static_cast<int>(pool.outcomes.size())) {
                    const auto& selected = pool.outcomes[static_cast<std::size_t>(m_selectedOutcomeIndex)];

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Text("Selected Outcome Rolls: %s", selected.label.c_str());

                    const bool valuesUnlocked = m_cheatMode && m_unlockValues;
                    if (selected.rolls.empty()) {
                        ImGui::BulletText("No stat rolls for this outcome.");
                    } else if (!m_cheatMode) {
                        for (const auto& roll : selected.rolls) {
                            if (roll.minVal < roll.maxVal) {
                                ImGui::BulletText("%s: %d-%d%s (random)", roll.stat.c_str(), roll.minVal, roll.maxVal, roll.unit.c_str());
                            } else {
                                ImGui::BulletText("%s: %d%s (fixed)", roll.stat.c_str(), roll.minVal, roll.unit.c_str());
                            }
                        }
                    } else {
                        bool hasVariableRoll = false;
                        for (std::size_t rIdx = 0; rIdx < selected.rolls.size(); ++rIdx) {
                            const auto& roll = selected.rolls[rIdx];
                            const int activeMin = valuesUnlocked ? roll.unlockedMin : roll.minVal;
                            const int activeMax = valuesUnlocked ? roll.unlockedMax : roll.maxVal;
                            if (activeMin < activeMax) {
                                hasVariableRoll = true;
                                if (rIdx < m_rollValues.size()) {
                                    const std::string fmt = (roll.unit == "%") ? "%d%%" : "%d";
                                    ImGui::PushID(static_cast<int>(rIdx));
                                    ImGui::SliderInt(roll.stat.c_str(), &m_rollValues[rIdx], activeMin, activeMax, fmt.c_str());
                                    ImGui::PopID();
                                }
                            } else {
                                ImGui::BulletText("%s: %d%s (fixed)", roll.stat.c_str(), activeMin, roll.unit.c_str());
                            }
                        }

                        if (hasVariableRoll) {
                            if (ImGui::Button("Set Min")) {
                                for (std::size_t rIdx = 0; rIdx < selected.rolls.size() && rIdx < m_rollValues.size(); ++rIdx) {
                                    const auto& roll = selected.rolls[rIdx];
                                    m_rollValues[rIdx] = valuesUnlocked ? roll.unlockedMin : roll.minVal;
                                }
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Set Max")) {
                                for (std::size_t rIdx = 0; rIdx < selected.rolls.size() && rIdx < m_rollValues.size(); ++rIdx) {
                                    const auto& roll = selected.rolls[rIdx];
                                    m_rollValues[rIdx] = valuesUnlocked ? roll.unlockedMax : roll.maxVal;
                                }
                            }
                        }
                    }

                    ImGui::Spacing();
                    if (!CorruptionHook::IsDirectSupported()) {
                        ImGui::BeginDisabled();
                        ImGui::Button("Arm Cursor (Hook Unavailable)");
                        ImGui::EndDisabled();
                    } else {
                        const CorruptionHook::CursorItemState cursorState = CorruptionHook::GetCursorItemState();
                        const bool cursorArmed = CorruptionHook::IsCursorArmed();

                        if (cursorArmed) {
                            const std::string armedSummary = CorruptionHook::GetCursorArmedSummary();
                            ImGui::TextColored(
                                ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                                "CURSOR ARMED: %s - Click any item in inventory (ESC to cancel)",
                                armedSummary.c_str());
                        } else if (!cursorState.inGame) {
                            ImGui::TextDisabled("Enter a single-player game to arm the corruption cursor.");
                        } else {
                            ImGui::TextDisabled("Select an outcome and click Arm Cursor, then click an item in your inventory.");
                        }

                        const bool canArm = cursorState.inGame && !selected.isBrick;
                        if (!canArm) {
                            ImGui::BeginDisabled();
                        }
                        if (m_theme.DrawPrimaryButton("Arm Cursor")) {
                            CorruptionHook::DirectCorruptRequest req;
                            req.corruptId = selected.corruptId;
                            req.isSockets = selected.isSockets;
                            req.lockCorruption = m_cheatMode ? m_lockCorruption : true;
                            req.poolName = pool.displayName;
                            req.allowedItemTypeIds = pool.itemTypeIds;
                            req.requireUnique = pool.requireUnique;
                            req.allowBaseMismatch = m_cheatMode && m_allowBaseMismatch;

                            std::ostringstream sumOss;
                            std::ostringstream statsOss;
                            static std::mt19937 rng{std::random_device{}()};
                            sumOss << pool.displayName << ": " << selected.label;
                            if (!selected.rolls.empty()) {
                                sumOss << " (";
                                for (std::size_t rIdx = 0; rIdx < selected.rolls.size(); ++rIdx) {
                                    if (rIdx > 0) {
                                        sumOss << ", ";
                                        statsOss << ", ";
                                    }
                                    const auto& roll = selected.rolls[rIdx];
                                    int val = roll.maxVal;
                                    if (!m_cheatMode) {
                                        if (roll.minVal < roll.maxVal) {
                                            std::uniform_int_distribution<int> dist(roll.minVal, roll.maxVal);
                                            val = dist(rng);
                                            sumOss << roll.minVal << '-' << roll.maxVal << roll.unit << ' ' << roll.stat;
                                            statsOss << roll.minVal << '-' << roll.maxVal << roll.unit << ' ' << roll.stat;
                                        } else {
                                            val = roll.minVal;
                                            sumOss << val << roll.unit << ' ' << roll.stat;
                                            statsOss << val << roll.unit << ' ' << roll.stat;
                                        }
                                    } else {
                                        val = (rIdx < m_rollValues.size()) ? m_rollValues[rIdx] : roll.maxVal;
                                        sumOss << val << roll.unit << ' ' << roll.stat;
                                        statsOss << val << roll.unit << ' ' << roll.stat;
                                    }

                                    if (roll.propId >= 0) {
                                        CorruptionHook::ArmedRoll ar;
                                        ar.propId = roll.propId;
                                        ar.rawValue = (roll.rawFixed > 0) ? roll.rawFixed : (val * roll.rawScale);
                                        req.rolls.push_back(ar);
                                    }
                                }
                                sumOss << ")";
                            } else {
                                statsOss << selected.label;
                            }
                            req.summary = sumOss.str();
                            req.statsSummary = statsOss.str();
                            CorruptionHook::ArmCursor(req);
                        }
                        if (!canArm) {
                            ImGui::EndDisabled();
                        }

                        if (cursorArmed) {
                            ImGui::SameLine();
                            if (ImGui::Button("Disarm")) {
                                CorruptionHook::DisarmCursor();
                            }
                        }

                        if (m_cheatMode) {
                            ImGui::Checkbox("Lock Corruption", &m_lockCorruption);
                            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                                ImGui::SetTooltip(
                                    "Marks the item as corrupted so no additional corruptions can be applied\n"
                                    "(via this tool or Worldstone Shards).\n"
                                    "Uncheck to apply stats without locking the item, allowing additional corruptions.");
                            }
                            ImGui::SameLine();
                            if (ImGui::Checkbox("Unlock Values", &m_unlockValues)) {
                                if (!m_unlockValues) {
                                    ClampRollValuesToActiveRange();
                                }
                            }
                            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                                ImGui::SetTooltip(
                                    "Unlocks stat sliders beyond normal corruption ranges up to\n"
                                    "PD2 ItemStatCost.txt save-bit maximums for each stat.");
                            }
                            ImGui::SameLine();
                            ImGui::Checkbox("Allow Base Mismatch", &m_allowBaseMismatch);
                            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                                ImGui::SetTooltip(
                                    "Allows applying a corruption from one item pool (e.g. Weapons)\n"
                                    "onto a different item type (e.g. a Belt).");
                            }
                        }

                        if (selected.isBrick) {
                            ImGui::TextDisabled("Brick cannot be applied directly (stat/socket outcomes only).");
                        }

                        const std::string lastResult = CorruptionHook::GetLastDirectResult();
                        if (!lastResult.empty()) {
                            if (CorruptionHook::IsLastDirectResultError()) {
                                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", lastResult.c_str());
                            } else {
                                ImGui::TextUnformatted(lastResult.c_str());
                            }
                        }
                    }
                }
            }
        } else {
            // === DESECRATION (High-Rarity Amulet double-corruption pool, PD2 S10+) ===
            const CorruptionPool* amuletPool = nullptr;
            if (m_hasCorruptionCfg) {
                for (const auto& p : m_corruptionCfg.pools) {
                    if (p.id == "amulets") {
                        amuletPool = &p;
                        break;
                    }
                }
            }
            if (!amuletPool) {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Amulets pool not found in corruption_pools.json.");
            } else {
                static constexpr std::array<int, 8> kDesecrationCorruptIds = {50, 42, 44, 62, 2, 45, 72, 51};
                std::vector<const CorruptionOutcome*> dOutcomes;
                for (int cid : kDesecrationCorruptIds) {
                    for (const auto& o : amuletPool->outcomes) {
                        if (o.corruptId == cid && !o.isBrick) {
                            dOutcomes.push_back(&o);
                            break;
                        }
                    }
                }
                if (dOutcomes.empty()) {
                    ImGui::TextUnformatted("No desecration outcomes matched in Amulets pool.");
                } else {
                    if (m_selectedDesecrationIdx < 0 || m_selectedDesecrationIdx >= static_cast<int>(dOutcomes.size())) {
                        m_selectedDesecrationIdx = 0;
                    }
                    auto syncDesecrationRolls = [&]() {
                        const auto& sel = *dOutcomes[static_cast<std::size_t>(m_selectedDesecrationIdx)];
                        m_desecrationRollValues.resize(sel.rolls.size());
                        for (std::size_t i = 0; i < sel.rolls.size(); ++i) {
                            m_desecrationRollValues[i] = sel.rolls[i].maxVal;
                        }
                    };
                    if (m_desecrationRollValues.size() != dOutcomes[static_cast<std::size_t>(m_selectedDesecrationIdx)]->rolls.size()) {
                        syncDesecrationRolls();
                    }

                    ImGui::TextDisabled("Applies a Desecration mod (Lucion / high-rarity amulet pool). Fails on non-amulets or already desecrated items.");
                    ImGui::Spacing();
                    if (ImGui::BeginTable("DesecrationOutcomesTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, ImVec2(0.0f, 230.0f))) {
                        ImGui::TableSetupColumn("Outcome", ImGuiTableColumnFlags_WidthStretch, 0.42f);
                        ImGui::TableSetupColumn("Rolls", ImGuiTableColumnFlags_WidthStretch, 0.58f);
                        ImGui::TableHeadersRow();

                        for (int i = 0; i < static_cast<int>(dOutcomes.size()); ++i) {
                            const auto& o = *dOutcomes[static_cast<std::size_t>(i)];
                            const std::string summary = FormatRollsSummary(o.rolls);
                            const bool isSel = (i == m_selectedDesecrationIdx);

                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            if (ImGui::Selectable(
                                    o.label.c_str(),
                                    isSel,
                                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
                                m_selectedDesecrationIdx = i;
                                syncDesecrationRolls();
                            }
                            if (isSel) {
                                ImGui::SetItemDefaultFocus();
                            }

                            ImGui::TableNextColumn();
                            ImGui::TextUnformatted(summary.c_str());
                        }
                        ImGui::EndTable();
                    }

                    const auto& selected = *dOutcomes[static_cast<std::size_t>(m_selectedDesecrationIdx)];
                    ImGui::Spacing();
                    ImGui::Text("Selected: %s", selected.label.c_str());
                    ImGui::TextDisabled("Rolls: %s", FormatRollsSummary(selected.rolls).c_str());

                    if (!selected.rolls.empty() && m_cheatMode) {
                        for (std::size_t rIdx = 0; rIdx < selected.rolls.size(); ++rIdx) {
                            const auto& roll = selected.rolls[rIdx];
                            int& val = m_desecrationRollValues[rIdx];
                            const int lo = m_unlockValues ? roll.unlockedMin : roll.minVal;
                            const int hi = m_unlockValues ? roll.unlockedMax : roll.maxVal;
                            if (!m_unlockValues) {
                                if (val < roll.minVal) val = roll.minVal;
                                if (val > roll.maxVal) val = roll.maxVal;
                            }
                            if (lo < hi) {
                                ImGui::PushID(static_cast<int>(rIdx + 300));
                                ImGui::SliderInt(roll.stat.c_str(), &val, lo, hi, ("%d" + roll.unit).c_str());
                                ImGui::PopID();
                            }
                        }
                    }

                    ImGui::Spacing();
                    const bool cursorArmed = CorruptionHook::IsCursorArmed();
                    const bool canArm = CorruptionHook::IsDirectSupported();
                    if (!canArm) {
                        ImGui::BeginDisabled();
                    }
                    if (m_theme.DrawPrimaryButton(cursorArmed ? "Re-Arm Cursor" : "Arm Cursor")) {
                        static std::mt19937 rng{std::random_device{}()};
                        CorruptionHook::DirectCorruptRequest req;
                        req.poolName = "Amulets";
                        req.allowedItemTypeIds = amuletPool->itemTypeIds;
                        req.requireUnique = false;
                        req.allowBaseMismatch = m_cheatMode && m_allowBaseMismatch;
                        req.isDesecration = true;
                        req.corruptId = selected.corruptId;
                        req.isSockets = false;
                        req.lockCorruption = m_cheatMode ? m_lockCorruption : true;

                        std::ostringstream sumOss;
                        std::ostringstream statsOss;
                        sumOss << "Desecration: " << selected.label;
                        if (!selected.rolls.empty()) {
                            sumOss << " (";
                            for (std::size_t rIdx = 0; rIdx < selected.rolls.size(); ++rIdx) {
                                if (rIdx > 0) {
                                    sumOss << ", ";
                                    statsOss << ", ";
                                }
                                const auto& roll = selected.rolls[rIdx];
                                int val = roll.minVal;
                                if (!m_cheatMode) {
                                    if (roll.minVal < roll.maxVal) {
                                        std::uniform_int_distribution<int> dist(roll.minVal, roll.maxVal);
                                        val = dist(rng);
                                        sumOss << roll.minVal << '-' << roll.maxVal << roll.unit << ' ' << roll.stat;
                                        statsOss << roll.minVal << '-' << roll.maxVal << roll.unit << ' ' << roll.stat;
                                    } else {
                                        val = roll.minVal;
                                        sumOss << val << roll.unit << ' ' << roll.stat;
                                        statsOss << val << roll.unit << ' ' << roll.stat;
                                    }
                                } else {
                                    val = (rIdx < m_desecrationRollValues.size()) ? m_desecrationRollValues[rIdx] : roll.maxVal;
                                    sumOss << val << roll.unit << ' ' << roll.stat;
                                    statsOss << val << roll.unit << ' ' << roll.stat;
                                }
                                if (roll.propId >= 0) {
                                    CorruptionHook::ArmedRoll ar;
                                    ar.propId = roll.propId;
                                    ar.rawValue = (roll.rawFixed > 0) ? roll.rawFixed : (val * roll.rawScale);
                                    req.rolls.push_back(ar);
                                }
                            }
                            sumOss << ")";
                        } else {
                            statsOss << selected.label;
                        }
                        req.summary = sumOss.str();
                        req.statsSummary = statsOss.str();
                        CorruptionHook::ArmCursor(req);
                    }
                    if (!canArm) {
                        ImGui::EndDisabled();
                    }
                    if (cursorArmed) {
                        ImGui::SameLine();
                        if (ImGui::Button("Disarm")) {
                            CorruptionHook::DisarmCursor();
                        }
                    }

                    if (m_cheatMode) {
                        ImGui::Checkbox("Lock Desecration", &m_lockCorruption);
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                            ImGui::SetTooltip(
                                "Marks the amulet as desecrated so no additional desecrations can be applied.\n"
                                "Uncheck to apply stats without locking the item.");
                        }
                        ImGui::SameLine();
                        if (ImGui::Checkbox("Unlock Values", &m_unlockValues)) {
                            if (!m_unlockValues) {
                                ClampRollValuesToActiveRange();
                                for (std::size_t rIdx = 0; rIdx < selected.rolls.size() && rIdx < m_desecrationRollValues.size(); ++rIdx) {
                                    if (m_desecrationRollValues[rIdx] < selected.rolls[rIdx].minVal)
                                        m_desecrationRollValues[rIdx] = selected.rolls[rIdx].minVal;
                                    if (m_desecrationRollValues[rIdx] > selected.rolls[rIdx].maxVal)
                                        m_desecrationRollValues[rIdx] = selected.rolls[rIdx].maxVal;
                                }
                            }
                        }
                        ImGui::SameLine();
                        ImGui::Checkbox("Allow Base Mismatch", &m_allowBaseMismatch);
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                            ImGui::SetTooltip("Allows applying a desecration onto a non-amulet item.");
                        }
                    }

                    const std::string lastResult = CorruptionHook::GetLastDirectResult();
                    if (!lastResult.empty()) {
                        if (CorruptionHook::IsLastDirectResultError()) {
                            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", lastResult.c_str());
                        } else {
                            ImGui::TextUnformatted(lastResult.c_str());
                        }
                    }
                }
            }
        }
    } else if (m_activeTab == 1) {
        RenderRollItemTab();
    } else if (m_activeTab == 2) {
        RenderItemSpawnerTab();
    } else if (m_activeTab == 3) {
        RenderCharacterTab();
    } else if (m_activeTab == 4) {
        RenderPortalsTab();
    }

    ImGui::End();
}

void Overlay::RenderRollItemTab() {
    if (!m_hasItemCreatorCfg || m_itemCreatorCfg.categories.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Item creator config not loaded: %s", m_itemCreatorStatusMsg.c_str());
        return;
    }

    static constexpr const char* kRarityNames[] = {
        "Low Quality", "Normal", "Superior", "Magic", "Rare", "Crafted"
    };
    static constexpr int kRarityQualities[] = { 1, 2, 3, 4, 6, 8 };

    const ImVec4 rarityColors[] = {
        ImVec4(0.55f, 0.55f, 0.55f, 1.0f), // Low Quality (grey)
        ImVec4(0.95f, 0.95f, 0.95f, 1.0f), // Normal (white)
        ImVec4(0.95f, 0.95f, 0.95f, 1.0f), // Superior (white)
        ImVec4(0.45f, 0.55f, 1.00f, 1.0f), // Magic (blue)
        ImVec4(1.00f, 1.00f, 0.35f, 1.0f), // Rare (yellow)
        ImVec4(1.00f, 0.65f, 0.10f, 1.0f), // Crafted (orange)
    };

    auto formatModRange = [](const ItemModSpec& m) -> std::string {
        std::ostringstream oss;
        if (m.isCtc) {
            oss << m.minVal << "% Chance to Cast Level " << m.maxVal << ' ' << m.skillName << ' ' << m.trigger;
            return oss.str();
        }
        if (m.isCharged) {
            oss << m.stat;
            return oss.str();
        }
        if (m.minVal == m.maxVal) {
            if (m.minVal == 0) {
                oss << m.stat;
            } else {
                oss << (m.minVal > 0 ? "+" : "") << m.minVal << m.unit << ' ' << m.stat;
            }
        } else {
            oss << "(" << m.minVal << "-" << m.maxVal << ")" << m.unit << ' ' << m.stat;
        }
        return oss.str();
    };

    auto formatModValue = [](const ItemModSpec& m, int val, int val2 = 0) -> std::string {
        std::ostringstream oss;
        if (m.isCtc) {
            oss << val << "% Chance to Cast Level " << (val2 > 0 ? val2 : m.maxVal) << ' ' << m.skillName << ' ' << m.trigger;
            return oss.str();
        }
        if (m.isCharged) {
            oss << m.stat;
            return oss.str();
        }
        if (m.minVal == 0 && m.maxVal == 0) {
            oss << m.stat;
        } else {
            oss << (val > 0 ? "+" : "") << val << m.unit << ' ' << m.stat;
        }
        return oss.str();
    };

    auto formatAffixLabel = [&](const AffixDef& a) -> std::string {
        if (a.mods.empty()) {
            return "(no stats)";
        }
        std::ostringstream oss;
        for (std::size_t i = 0; i < a.mods.size(); ++i) {
            if (i > 0) {
                oss << ", ";
            }
            oss << formatModRange(a.mods[i]);
        }
        return oss.str();
    };

    if (ImGui::BeginTable("RollItemLayout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Controls", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableNextRow();

        // ===== LEFT COLUMN: SELECTORS & ROLL BUTTON =====
        ImGui::TableNextColumn();

        const auto& cat = m_itemCreatorCfg.categories[static_cast<std::size_t>(m_rollCategoryIdx)];
        if (ImGui::BeginCombo("Category", cat.displayName.c_str())) {
            for (int i = 0; i < static_cast<int>(m_itemCreatorCfg.categories.size()); ++i) {
                const bool sel = (m_rollCategoryIdx == i);
                if (ImGui::Selectable(m_itemCreatorCfg.categories[static_cast<std::size_t>(i)].displayName.c_str(), sel)) {
                    if (m_rollCategoryIdx != i) {
                        m_rollCategoryIdx = i;
                        m_rollBaseIdx = 0;
                        RebuildEligibleAffixes();
                    }
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        const auto& activeCat = m_itemCreatorCfg.categories[static_cast<std::size_t>(m_rollCategoryIdx)];
        const auto& item = activeCat.items[static_cast<std::size_t>(m_rollBaseIdx)];
        if (ImGui::BeginCombo("Base Item", item.name.c_str())) {
            for (int i = 0; i < static_cast<int>(activeCat.items.size()); ++i) {
                const bool sel = (m_rollBaseIdx == i);
                if (ImGui::Selectable(activeCat.items[static_cast<std::size_t>(i)].name.c_str(), sel)) {
                    if (m_rollBaseIdx != i) {
                        m_rollBaseIdx = i;
                        RebuildEligibleAffixes();
                    }
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        static constexpr const char* kShortRarityLabels[] = {
            "Low", "Normal", "Superior", "Magic", "Rare", "Crafted"
        };
        ImGui::TextUnformatted("Rarity:");
        for (int i = 0; i < 6; ++i) {
            if (i > 0) {
                ImGui::SameLine(0.0f, 4.0f);
            }
            if (m_theme.DrawRarityButton(kShortRarityLabels[i], rarityColors[i], m_rollRarityIdx == i)) {
                if (m_rollRarityIdx != i) {
                    m_rollRarityIdx = i;
                    RebuildEligibleAffixes();
                }
            }
        }

        const bool isCrafted = (m_rollRarityIdx == 5);
        const bool isAffixRarity = (m_rollRarityIdx >= 3); // Magic, Rare, Crafted
        const std::string craftPreview = m_craftTypeNames.empty()
            ? "None"
            : m_craftTypeNames[static_cast<std::size_t>(m_rollCraftTypeIdx)];
        if (!isCrafted) {
            ImGui::BeginDisabled();
        }
        if (ImGui::BeginCombo("Craft Type", craftPreview.c_str())) {
            for (int i = 0; i < static_cast<int>(m_craftTypeNames.size()); ++i) {
                const bool sel = (m_rollCraftTypeIdx == i);
                if (ImGui::Selectable(m_craftTypeNames[static_cast<std::size_t>(i)].c_str(), sel)) {
                    if (m_rollCraftTypeIdx != i) {
                        m_rollCraftTypeIdx = i;
                        RebuildEligibleAffixes();
                    }
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if (!isCrafted) {
            ImGui::EndDisabled();
        }

        const CraftRecipeDef* activeCraft = (isCrafted && !m_craftTypeNames.empty())
            ? FindCraftRecipeForItem(
                m_itemCreatorCfg,
                m_craftTypeNames[static_cast<std::size_t>(m_rollCraftTypeIdx)],
                item)
            : nullptr;

        // Clamp sockets and affix counts based on rarity and Unlock Affix Count toggle
        const int maxItemSockets = (item.maxSockets > 0) ? item.maxSockets : 6;
        if (m_socketCount > maxItemSockets) m_socketCount = maxItemSockets;
        if (m_socketCount < 0) m_socketCount = 0;

        const int vanillaMaxP = (m_rollRarityIdx == 3) ? 1 : 3;
        const int vanillaMaxS = (m_rollRarityIdx == 3) ? 1 : 3;
        const int maxP = (m_cheatMode && m_selectAffixAmount && m_unlockAffixCount) ? 12 : vanillaMaxP;
        const int maxS = (m_cheatMode && m_selectAffixAmount && m_unlockAffixCount) ? 12 : vanillaMaxS;
        if (m_prefixCount > maxP) m_prefixCount = maxP;
        if (m_suffixCount > maxS) m_suffixCount = maxS;

        const float bottomReserve = ImGui::GetFrameHeightWithSpacing() * 2.5f;

        const bool canBeEthereal = (!item.noDurability && item.durability > 0);
        if (!canBeEthereal) {
            m_rollEthereal = false;
        }

        if (m_cheatMode) {
            ImGui::Spacing();
            ImGui::Separator();
            if (!canBeEthereal) {
                ImGui::BeginDisabled();
            }
            ImGui::Checkbox("Ethereal", &m_rollEthereal);
            if (!canBeEthereal) {
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("This base item type cannot spawn ethereal.");
                }
            }
            ImGui::SameLine();
            ImGui::Checkbox("Select Sockets", &m_selectSockets);
            if (m_selectSockets) {
                ImGui::SliderInt("Sockets", &m_socketCount, 0, maxItemSockets);
            }

            if (isAffixRarity) {
                if (ImGui::Checkbox("Select Affix Amount", &m_selectAffixAmount)) {
                    if (!m_selectAffixAmount) {
                        m_unlockAffixCount = false;
                        if (m_prefixCount > vanillaMaxP) m_prefixCount = vanillaMaxP;
                        if (m_suffixCount > vanillaMaxS) m_suffixCount = vanillaMaxS;
                    }
                }
                if (m_selectAffixAmount) {
                    ImGui::SameLine();
                    if (ImGui::Checkbox("Unlock Affix Count", &m_unlockAffixCount)) {
                        if (!m_unlockAffixCount) {
                            if (m_prefixCount > vanillaMaxP) m_prefixCount = vanillaMaxP;
                            if (m_suffixCount > vanillaMaxS) m_suffixCount = vanillaMaxS;
                        }
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                        ImGui::SetTooltip("Unlocks prefix/suffix counts beyond normal rarity limits (up to 12 prefixes + 12 suffixes).");
                    }
                    ImGui::SliderInt("Prefixes", &m_prefixCount, 0, maxP);
                    ImGui::SliderInt("Suffixes", &m_suffixCount, 0, maxS);
                }

                ImGui::Checkbox("Select Affixes", &m_selectAffixes);
                ImGui::SameLine();
                ImGui::Checkbox("Select Rolls", &m_selectRolls);

                const bool showModsPane = m_selectAffixes || (m_selectRolls && isCrafted && activeCraft && !activeCraft->mods.empty());
                if (showModsPane) {
                    const float availModsH = ImGui::GetContentRegionAvail().y - bottomReserve;
                    const float modsH = (availModsH > 80.0f) ? availModsH : 80.0f;
                    if (ImGui::BeginChild("AffixConfigScroll", ImVec2(0.0f, modsH), true)) {
                        if (isCrafted && activeCraft && !activeCraft->mods.empty() && m_selectRolls) {
                            ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.10f, 1.0f), "Crafted Mods (%s):", activeCraft->craftType.c_str());
                            for (std::size_t i = 0; i < activeCraft->mods.size() && i < 5; ++i) {
                                const auto& mod = activeCraft->mods[i];
                                if (mod.minVal < mod.maxVal) {
                                    ImGui::PushID(static_cast<int>(900 + i));
                                    ImGui::SliderInt(mod.stat.c_str(), &m_craftModValues[i], mod.minVal, mod.maxVal);
                                    ImGui::PopID();
                                } else {
                                    ImGui::BulletText("%s", formatModValue(mod, mod.minVal).c_str());
                                }
                            }
                            if (m_selectAffixes) {
                                ImGui::Separator();
                            }
                        }

                        if (m_selectAffixes) {
                            const int activeP = m_selectAffixAmount ? m_prefixCount : vanillaMaxP;
                            const int activeS = m_selectAffixAmount ? m_suffixCount : vanillaMaxS;
                            const bool hasCustomCtcOption = !m_itemCreatorCfg.ctcTriggers.empty() && !m_itemCreatorCfg.ctcSkills.empty();

                            auto renderAffixSlot = [&](const char* slotKind, int idBase, int slotIdx, AffixSlotSelection& slot, const std::vector<const AffixDef*>& list) {
                                if (slot.ctcTriggerIdx < 0 || slot.ctcTriggerIdx >= static_cast<int>(m_itemCreatorCfg.ctcTriggers.size())) {
                                    slot.ctcTriggerIdx = 0;
                                }
                                if (slot.ctcSkillIdx < 0 || slot.ctcSkillIdx >= static_cast<int>(m_itemCreatorCfg.ctcSkills.size())) {
                                    slot.ctcSkillIdx = 0;
                                }
                                ImGui::PushID(idBase + slotIdx);
                                const std::string comboLabel = std::string(slotKind) + " " + std::to_string(slotIdx + 1);
                                std::string preview = "(none available)";
                                if (slot.isCustomCtc && hasCustomCtcOption) {
                                    const auto& trig = m_itemCreatorCfg.ctcTriggers[static_cast<std::size_t>(slot.ctcTriggerIdx)];
                                    const auto& sk = m_itemCreatorCfg.ctcSkills[static_cast<std::size_t>(slot.ctcSkillIdx)];
                                    std::ostringstream oss;
                                    oss << "Chance to Cast (" << slot.ctcChance << "% Lv" << slot.ctcLevel << ' ' << sk.name << ' ' << trig.label << ")";
                                    preview = oss.str();
                                } else if (!list.empty()) {
                                    preview = formatAffixLabel(*list[static_cast<std::size_t>(slot.listIndex)]);
                                }
                                if (ImGui::BeginCombo(comboLabel.c_str(), preview.c_str())) {
                                    if (hasCustomCtcOption) {
                                        if (ImGui::Selectable("Chance to Cast...", slot.isCustomCtc)) {
                                            slot.isCustomCtc = true;
                                        }
                                        if (slot.isCustomCtc) ImGui::SetItemDefaultFocus();
                                        ImGui::Separator();
                                    }
                                    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
                                        const bool sel = (!slot.isCustomCtc && slot.listIndex == i);
                                        const std::string opt = formatAffixLabel(*list[static_cast<std::size_t>(i)]);
                                        ImGui::PushID(i);
                                        if (ImGui::Selectable(opt.c_str(), sel)) {
                                            slot.isCustomCtc = false;
                                            slot.listIndex = i;
                                            const auto* aff = list[static_cast<std::size_t>(i)];
                                            for (std::size_t m = 0; m < 3; ++m) {
                                                if (m < aff->mods.size()) {
                                                    const auto& mod = aff->mods[m];
                                                    slot.modValues[m] = (mod.isCtc || mod.isCharged) ? mod.minVal : mod.maxVal;
                                                    slot.modValues2[m] = (mod.isCtc || mod.isCharged) ? mod.maxVal : 0;
                                                } else {
                                                    slot.modValues[m] = 0;
                                                    slot.modValues2[m] = 0;
                                                }
                                            }
                                        }
                                        if (sel && i > 0) ImGui::SetItemDefaultFocus();
                                        ImGui::PopID();
                                    }
                                    ImGui::EndCombo();
                                }
                                if (slot.isCustomCtc && hasCustomCtcOption) {
                                    ImGui::Indent(12.0f);
                                    const auto& curTrig = m_itemCreatorCfg.ctcTriggers[static_cast<std::size_t>(slot.ctcTriggerIdx)];
                                    if (ImGui::BeginCombo("Trigger", curTrig.label.c_str())) {
                                        for (int t = 0; t < static_cast<int>(m_itemCreatorCfg.ctcTriggers.size()); ++t) {
                                            const bool sel = (slot.ctcTriggerIdx == t);
                                            if (ImGui::Selectable(m_itemCreatorCfg.ctcTriggers[static_cast<std::size_t>(t)].label.c_str(), sel)) {
                                                slot.ctcTriggerIdx = t;
                                            }
                                            if (sel) ImGui::SetItemDefaultFocus();
                                        }
                                        ImGui::EndCombo();
                                    }
                                    const auto& curSk = m_itemCreatorCfg.ctcSkills[static_cast<std::size_t>(slot.ctcSkillIdx)];
                                    if (ImGui::BeginCombo("Spell", curSk.name.c_str())) {
                                        for (int k = 0; k < static_cast<int>(m_itemCreatorCfg.ctcSkills.size()); ++k) {
                                            const bool sel = (slot.ctcSkillIdx == k);
                                            if (ImGui::Selectable(m_itemCreatorCfg.ctcSkills[static_cast<std::size_t>(k)].name.c_str(), sel)) {
                                                slot.ctcSkillIdx = k;
                                            }
                                            if (sel) ImGui::SetItemDefaultFocus();
                                        }
                                        ImGui::EndCombo();
                                    }
                                    ImGui::SliderInt("% Chance", &slot.ctcChance, 1, 100, "%d%%");
                                    ImGui::SliderInt("Level", &slot.ctcLevel, 1, 30);
                                    ImGui::Unindent(12.0f);
                                } else if (m_selectRolls && !list.empty()) {
                                    const auto* aff = list[static_cast<std::size_t>(slot.listIndex)];
                                    for (std::size_t m = 0; m < aff->mods.size() && m < 3; ++m) {
                                        const auto& mod = aff->mods[m];
                                        ImGui::PushID(static_cast<int>(m));
                                        if (mod.isCtc) {
                                            ImGui::SliderInt((mod.skillName + " % Chance").c_str(), &slot.modValues[m], 1, 100, "%d%%");
                                            ImGui::SliderInt((mod.skillName + " Level").c_str(), &slot.modValues2[m], 1, 30);
                                        } else if (!mod.isCharged && mod.minVal < mod.maxVal) {
                                            ImGui::SliderInt(mod.stat.c_str(), &slot.modValues[m], mod.minVal, mod.maxVal);
                                        }
                                        ImGui::PopID();
                                    }
                                }
                                ImGui::PopID();
                            };

                            for (int slotIdx = 0; slotIdx < activeP; ++slotIdx) {
                                renderAffixSlot("Prefix", 100, slotIdx, m_prefixSlots[static_cast<std::size_t>(slotIdx)], m_eligiblePrefixes);
                            }
                            for (int slotIdx = 0; slotIdx < activeS; ++slotIdx) {
                                renderAffixSlot("Suffix", 200, slotIdx, m_suffixSlots[static_cast<std::size_t>(slotIdx)], m_eligibleSuffixes);
                            }
                        }
                    }
                    ImGui::EndChild();
                }
            }
        }

        // Push Roll Item button & status line to the bottom of the column
        const float spacerH = ImGui::GetContentRegionAvail().y - bottomReserve;
        if (spacerH > 0.0f) {
            ImGui::Dummy(ImVec2(0.0f, spacerH));
        }

        const CorruptionHook::CursorItemState cursorState = CorruptionHook::GetCursorItemState();
        const bool vanillaCraftMissing = (!m_cheatMode && isCrafted && !activeCraft);
        const bool canRoll = CorruptionHook::IsItemRollSupported() && cursorState.inGame && !vanillaCraftMissing;
        if (!canRoll) {
            ImGui::BeginDisabled();
        }
        if (m_theme.DrawPrimaryButton("Roll Item")) {
            static std::mt19937 rng{std::random_device{}()};
            CorruptionHook::ItemRollRequest req;
            req.classId = item.classId;
            req.quality = kRarityQualities[m_rollRarityIdx];
            req.itemLevel = 85;
            req.identified = isAffixRarity;
            req.ethereal = m_cheatMode && canBeEthereal && m_rollEthereal;
            req.sockets = (m_cheatMode && m_selectSockets) ? m_socketCount : 0;
            const bool customAffixFlow = m_cheatMode && isAffixRarity &&
                (m_selectAffixAmount || m_selectAffixes || m_selectRolls);
            req.cheatOverrideAffixes = customAffixFlow;
            req.summary = std::string(kRarityNames[m_rollRarityIdx]) + " " + item.name;

            if (isCrafted && activeCraft) {
                for (std::size_t i = 0; i < activeCraft->mods.size() && i < 5; ++i) {
                    const auto& mod = activeCraft->mods[i];
                    if (mod.propId < 0) continue;
                    CorruptionHook::ItemModApply apply;
                    apply.propId = mod.propId;
                    apply.param = mod.param;
                    if (mod.isCtc || mod.isCharged) {
                        apply.rawValue = mod.minVal;
                        apply.rawMax = mod.maxVal;
                        apply.useDistinctMinMax = true;
                    } else {
                        int val = mod.minVal;
                        if (m_cheatMode && m_selectRolls) {
                            val = m_craftModValues[i];
                        } else if (mod.minVal < mod.maxVal) {
                            std::uniform_int_distribution<int> dist(mod.minVal, mod.maxVal);
                            val = dist(rng);
                        }
                        apply.rawValue = val * mod.rawScale;
                    }
                    req.extraMods.push_back(apply);
                }
            }

            if (customAffixFlow) {
                int numP = 0;
                int numS = 0;
                if (m_selectAffixAmount) {
                    numP = m_prefixCount;
                    numS = m_suffixCount;
                } else if (m_selectAffixes) {
                    numP = vanillaMaxP;
                    numS = vanillaMaxS;
                } else if (m_rollRarityIdx == 3) {
                    numP = std::uniform_int_distribution<int>(0, 1)(rng);
                    numS = std::uniform_int_distribution<int>(0, 1)(rng);
                    if (numP == 0 && numS == 0) numP = 1;
                } else {
                    numP = std::uniform_int_distribution<int>(1, 3)(rng);
                    numS = std::uniform_int_distribution<int>(1, 3)(rng);
                }

                auto appendAffix = [&](int slotIdx, const std::array<AffixSlotSelection, 12>& slots, const std::vector<const AffixDef*>& list) {
                    if (m_selectAffixes) {
                        const auto& chosen = slots[static_cast<std::size_t>(slotIdx)];
                        if (chosen.isCustomCtc && !m_itemCreatorCfg.ctcTriggers.empty() && !m_itemCreatorCfg.ctcSkills.empty()) {
                            const auto& trig = m_itemCreatorCfg.ctcTriggers[static_cast<std::size_t>(chosen.ctcTriggerIdx)];
                            const auto& sk = m_itemCreatorCfg.ctcSkills[static_cast<std::size_t>(chosen.ctcSkillIdx)];
                            CorruptionHook::ItemModApply apply;
                            apply.propId = trig.propId;
                            apply.param = sk.id;
                            apply.rawValue = chosen.ctcChance;
                            apply.rawMax = chosen.ctcLevel;
                            apply.useDistinctMinMax = true;
                            req.extraMods.push_back(apply);
                            return;
                        }
                    }
                    if (list.empty()) return;
                    const AffixDef* aff = nullptr;
                    const AffixSlotSelection* chosenSlot = nullptr;
                    if (m_selectAffixes) {
                        chosenSlot = &slots[static_cast<std::size_t>(slotIdx)];
                        aff = list[static_cast<std::size_t>(chosenSlot->listIndex)];
                    } else {
                        const int rIdx = std::uniform_int_distribution<int>(0, static_cast<int>(list.size()) - 1)(rng);
                        aff = list[static_cast<std::size_t>(rIdx)];
                    }
                    for (std::size_t m = 0; m < aff->mods.size() && m < 3; ++m) {
                        const auto& mod = aff->mods[m];
                        if (mod.propId < 0) continue;
                        CorruptionHook::ItemModApply apply;
                        apply.propId = mod.propId;
                        apply.param = mod.param;
                        if (mod.isCtc) {
                            apply.rawValue = (m_selectRolls && chosenSlot) ? chosenSlot->modValues[m] : mod.minVal;
                            apply.rawMax = (m_selectRolls && chosenSlot) ? chosenSlot->modValues2[m] : mod.maxVal;
                            apply.useDistinctMinMax = true;
                        } else if (mod.isCharged) {
                            apply.rawValue = mod.minVal;
                            apply.rawMax = mod.maxVal;
                            apply.useDistinctMinMax = true;
                        } else {
                            int val = mod.minVal;
                            if (m_selectRolls && chosenSlot) {
                                val = chosenSlot->modValues[m];
                            } else if (mod.minVal < mod.maxVal) {
                                val = std::uniform_int_distribution<int>(mod.minVal, mod.maxVal)(rng);
                            }
                            apply.rawValue = val * mod.rawScale;
                        }
                        req.extraMods.push_back(apply);
                    }
                };
                for (int s = 0; s < numP; ++s) {
                    appendAffix(s, m_prefixSlots, m_eligiblePrefixes);
                }
                for (int s = 0; s < numS; ++s) {
                    appendAffix(s, m_suffixSlots, m_eligibleSuffixes);
                }
            }

            CorruptionHook::QueueItemRoll(req);
        }
        if (!canRoll) {
            ImGui::EndDisabled();
            if (!CorruptionHook::IsItemRollSupported()) {
                ImGui::TextDisabled("Item drop hook unavailable.");
            } else if (!cursorState.inGame) {
                ImGui::TextDisabled("Enter a single-player game to roll items.");
            } else if (vanillaCraftMissing) {
                ImGui::TextDisabled("No vanilla craft recipe exists for this base item.");
            }
        }

        const std::string lastRollMsg = CorruptionHook::GetLastItemRollResult();
        if (!lastRollMsg.empty()) {
            if (CorruptionHook::IsLastItemRollError()) {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", lastRollMsg.c_str());
            } else {
                ImGui::TextUnformatted(lastRollMsg.c_str());
            }
        }

        // ===== RIGHT COLUMN: D2-STYLE ITEM PREVIEW =====
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.04f, 0.04f, 0.05f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.45f, 0.38f, 0.25f, 0.90f));
        if (ImGui::BeginChild("ItemPreviewBox", ImVec2(0.0f, 0.0f), true)) {
            const float availW = ImGui::GetContentRegionAvail().x;
            auto drawCentered = [&](const ImVec4& col, const std::string& txt) {
                const float tw = ImGui::CalcTextSize(txt.c_str()).x;
                if (tw < availW) {
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availW - tw) * 0.5f);
                }
                ImGui::TextColored(col, "%s", txt.c_str());
            };

            const ImVec4 white(0.95f, 0.95f, 0.95f, 1.0f);
            const ImVec4 blue(0.45f, 0.55f, 1.00f, 1.0f);
            const ImVec4 orange(1.00f, 0.65f, 0.10f, 1.0f);
            const ImVec4 dim(0.75f, 0.75f, 0.75f, 1.0f);

            // Item sprite preview inside recessed ornate bronze slot
            if (const SpriteTexture* sprite = m_spriteLoader.GetSprite(item.invFile)) {
                float drawW = static_cast<float>(sprite->width);
                float drawH = static_cast<float>(sprite->height);
                const float maxH = 112.0f;
                if (drawH > maxH && drawH > 0.0f) {
                    const float scale = maxH / drawH;
                    drawW *= scale;
                    drawH = maxH;
                }
                const float slotPad = 8.0f;
                const float slotW = (drawW + slotPad * 2.0f < 64.0f) ? 64.0f : (drawW + slotPad * 2.0f);
                const float slotH = (drawH + slotPad * 2.0f < 64.0f) ? 64.0f : (drawH + slotPad * 2.0f);
                const float contentLeftX = ImGui::GetCursorScreenPos().x;
                if (slotW < availW) {
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availW - slotW) * 0.5f);
                }
                const ImVec2 slotMin = ImGui::GetCursorScreenPos();
                const ImVec2 slotMax(slotMin.x + slotW, slotMin.y + slotH);
                m_theme.DrawItemSlotFrame(slotMin, slotMax);
                ImGui::SetCursorScreenPos(ImVec2(
                    slotMin.x + (slotW - drawW) * 0.5f,
                    slotMin.y + (slotH - drawH) * 0.5f));
                ImGui::Image(
                    static_cast<ImTextureID>(static_cast<std::uintptr_t>(sprite->texId)),
                    ImVec2(drawW, drawH));
                ImGui::SetCursorScreenPos(ImVec2(contentLeftX, slotMax.y + 6.0f));
            }

            std::string titleText = item.name;
            if (m_rollRarityIdx == 0) titleText = "Low Quality " + item.name;
            else if (m_rollRarityIdx == 2) titleText = "Superior " + item.name;
            else if (m_rollRarityIdx == 5 && !m_craftTypeNames.empty()) {
                titleText = m_craftTypeNames[static_cast<std::size_t>(m_rollCraftTypeIdx)] + " " + item.name;
            }
            drawCentered(rarityColors[m_rollRarityIdx], titleText);
            if (isAffixRarity) {
                drawCentered(dim, std::string("(") + kRarityNames[m_rollRarityIdx] + " - Identified)");
            }
            ImGui::Spacing();

            if (item.maxAc > 0) {
                drawCentered(white, "Defense: " + std::to_string(item.minAc) + "-" + std::to_string(item.maxAc));
            }
            if (item.maxDmg > 0) {
                drawCentered(white, "One-Hand Damage: " + std::to_string(item.minDmg) + " to " + std::to_string(item.maxDmg));
            }
            if (item.twoHandMaxDmg > 0) {
                drawCentered(white, "Two-Hand Damage: " + std::to_string(item.twoHandMinDmg) + " to " + std::to_string(item.twoHandMaxDmg));
            }
            if (!item.noDurability && item.durability > 0) {
                const int effDur = (m_cheatMode && m_rollEthereal) ? ((item.durability / 2) + 1) : item.durability;
                drawCentered(white, "Durability: " + std::to_string(effDur) + " of " + std::to_string(effDur));
            }
            if (item.reqStr > 0) {
                drawCentered(white, "Required Strength: " + std::to_string(item.reqStr));
            }
            if (item.reqDex > 0) {
                drawCentered(white, "Required Dexterity: " + std::to_string(item.reqDex));
            }
            if (item.reqLvl > 0) {
                drawCentered(white, "Required Level: " + std::to_string(item.reqLvl));
            }
            if (m_cheatMode && m_selectSockets && m_socketCount > 0) {
                drawCentered(blue, "Socketed (" + std::to_string(m_socketCount) + ")");
            } else if (item.maxSockets > 0) {
                drawCentered(dim, "Max Sockets: " + std::to_string(item.maxSockets));
            }
            if (m_cheatMode && m_rollEthereal) {
                drawCentered(blue, "Ethereal (Cannot be Repaired)");
            }

            if (isAffixRarity) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                if (!m_cheatMode) {
                    if (m_rollRarityIdx == 3) {
                        drawCentered(blue, "1-2 Random Affixes");
                        drawCentered(dim, "(0-1 Prefix, 0-1 Suffix)");
                    } else if (m_rollRarityIdx == 4) {
                        drawCentered(blue, "3-6 Random Affixes");
                        drawCentered(dim, "(1-3 Prefixes, 1-3 Suffixes)");
                    } else if (m_rollRarityIdx == 5) {
                        drawCentered(blue, "1-4 Random Affixes");
                        drawCentered(dim, "(max 3 Prefixes, 3 Suffixes)");
                        if (activeCraft && !activeCraft->mods.empty()) {
                            ImGui::Spacing();
                            drawCentered(orange, activeCraft->craftType + " Crafted Mods:");
                            for (const auto& mod : activeCraft->mods) {
                                drawCentered(blue, formatModRange(mod));
                            }
                        } else {
                            drawCentered(dim, "(No craft recipe for this base type)");
                        }
                    }
                } else {
                    if (isCrafted && activeCraft && !activeCraft->mods.empty()) {
                        for (std::size_t i = 0; i < activeCraft->mods.size() && i < 5; ++i) {
                            const auto& mod = activeCraft->mods[i];
                            drawCentered(
                                blue,
                                m_selectRolls ? formatModValue(mod, m_craftModValues[i]) : formatModRange(mod));
                        }
                    }
                    if (m_selectAffixes) {
                        const int activeP = m_selectAffixAmount ? m_prefixCount : vanillaMaxP;
                        const int activeS = m_selectAffixAmount ? m_suffixCount : vanillaMaxS;
                        auto drawSlotPreview = [&](const AffixSlotSelection& slot, const std::vector<const AffixDef*>& list) {
                            if (slot.isCustomCtc && !m_itemCreatorCfg.ctcTriggers.empty() && !m_itemCreatorCfg.ctcSkills.empty()) {
                                const auto& trig = m_itemCreatorCfg.ctcTriggers[static_cast<std::size_t>(slot.ctcTriggerIdx)];
                                const auto& sk = m_itemCreatorCfg.ctcSkills[static_cast<std::size_t>(slot.ctcSkillIdx)];
                                std::ostringstream oss;
                                oss << slot.ctcChance << "% Chance to Cast Level " << slot.ctcLevel << ' ' << sk.name << ' ' << trig.label;
                                drawCentered(blue, oss.str());
                                return;
                            }
                            if (list.empty()) return;
                            const auto* aff = list[static_cast<std::size_t>(slot.listIndex)];
                            for (std::size_t m = 0; m < aff->mods.size() && m < 3; ++m) {
                                const auto& mod = aff->mods[m];
                                drawCentered(
                                    blue,
                                    m_selectRolls
                                        ? formatModValue(mod, slot.modValues[m], slot.modValues2[m])
                                        : formatModRange(mod));
                            }
                        };
                        for (int s = 0; s < activeP; ++s) {
                            drawSlotPreview(m_prefixSlots[static_cast<std::size_t>(s)], m_eligiblePrefixes);
                        }
                        for (int s = 0; s < activeS; ++s) {
                            drawSlotPreview(m_suffixSlots[static_cast<std::size_t>(s)], m_eligibleSuffixes);
                        }
                    } else if (m_selectAffixAmount) {
                        drawCentered(
                            blue,
                            std::to_string(m_prefixCount) + " Random Prefix(es), " +
                            std::to_string(m_suffixCount) + " Random Suffix(es)");
                    } else {
                        drawCentered(blue, "Random Affixes");
                    }
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(2);

        ImGui::EndTable();
    }
}

void Overlay::RenderItemSpawnerTab() {
    if (!m_hasSpawnerCfg) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Item spawner config not loaded: %s", m_spawnerStatusMsg.c_str());
        return;
    }

    static constexpr const char* kGroups[] = {
        "Gems / Infusions", "Runes", "Misc", "Maps", "Uber Materials", "Uniques", "Sets"
    };

    auto formatModRange = [](const SpawnerModSpec& m) -> std::string {
        std::ostringstream oss;
        if (m.isCtc) {
            oss << m.minVal << "% Chance to Cast Level " << m.maxVal << ' ' << m.skillName << ' ' << m.trigger;
            return oss.str();
        }
        if (m.isCharged) {
            return m.stat;
        }
        if (m.minVal == m.maxVal) {
            if (m.minVal == 0) oss << m.stat;
            else oss << (m.minVal > 0 ? "+" : "") << m.minVal << m.unit << ' ' << m.stat;
        } else {
            oss << "(" << m.minVal << "-" << m.maxVal << ")" << m.unit << ' ' << m.stat;
        }
        return oss.str();
    };

    auto formatModVal = [](const SpawnerModSpec& m, int v1, int v2) -> std::string {
        std::ostringstream oss;
        if (m.isCtc) {
            oss << v1 << "% Chance to Cast Level " << (v2 > 0 ? v2 : m.maxVal) << ' ' << m.skillName << ' ' << m.trigger;
            return oss.str();
        }
        if (m.isCharged) {
            return m.stat;
        }
        if (m.minVal == 0 && m.maxVal == 0) oss << m.stat;
        else oss << (v1 > 0 ? "+" : "") << v1 << m.unit << ' ' << m.stat;
        return oss.str();
    };

    if (ImGui::BeginTable("ItemSpawnerLayout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Controls", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableNextRow();

        ImGui::TableNextColumn();

        if (ImGui::BeginCombo("Group", kGroups[m_spawnerGroupIdx])) {
            for (int i = 0; i < 7; ++i) {
                const bool sel = (m_spawnerGroupIdx == i);
                if (ImGui::Selectable(kGroups[i], sel)) {
                    if (m_spawnerGroupIdx != i) {
                        m_spawnerGroupIdx = i;
                        m_spawnerSubFilterIdx = 0;
                        m_spawnerSelectedIdx = 0;
                        m_spawnerFilter[0] = '\0';
                        m_spawnerFullStack = false;
                        SyncSpawnerModValues();
                    }
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        const bool isUtility = (m_spawnerGroupIdx <= 4);
        const bool isUnique = (m_spawnerGroupIdx == 5);
        const float bottomReserve = ImGui::GetFrameHeightWithSpacing() * 2.5f;

        if (!isUtility) {
            const auto& subGroups = isUnique ? m_spawnerCfg.uniqueCategories : m_spawnerCfg.setNames;
            const char* subLabel = isUnique ? "Category" : "Set";
            const char* subPreview = (m_spawnerSubFilterIdx == 0 || m_spawnerSubFilterIdx > static_cast<int>(subGroups.size()))
                ? "All"
                : subGroups[static_cast<std::size_t>(m_spawnerSubFilterIdx - 1)].c_str();
            if (ImGui::BeginCombo(subLabel, subPreview)) {
                if (ImGui::Selectable("All", m_spawnerSubFilterIdx == 0)) {
                    m_spawnerSubFilterIdx = 0;
                }
                for (int i = 0; i < static_cast<int>(subGroups.size()); ++i) {
                    const bool sel = (m_spawnerSubFilterIdx == i + 1);
                    if (ImGui::Selectable(subGroups[static_cast<std::size_t>(i)].c_str(), sel)) {
                        m_spawnerSubFilterIdx = i + 1;
                    }
                    if (sel) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
        }

        ImGui::InputTextWithHint("Filter", "Search items...", m_spawnerFilter, sizeof(m_spawnerFilter));

        const UtilityItemDef* selectedUtil = nullptr;
        const UniqueSetItemDef* selectedUS = nullptr;

        if (isUtility) {
            const std::vector<UtilityItemDef>* utilList = nullptr;
            switch (m_spawnerGroupIdx) {
                case 0: utilList = &m_spawnerCfg.gemsInfusions; break;
                case 1: utilList = &m_spawnerCfg.runes; break;
                case 2: utilList = &m_spawnerCfg.misc; break;
                case 3: utilList = &m_spawnerCfg.maps; break;
                case 4: utilList = &m_spawnerCfg.uberMats; break;
                default: break;
            }
            if (utilList && !utilList->empty()) {
                if (m_spawnerSelectedIdx < 0 || m_spawnerSelectedIdx >= static_cast<int>(utilList->size())) {
                    m_spawnerSelectedIdx = 0;
                }
                const float listAvail = ImGui::GetContentRegionAvail().y - bottomReserve - 36.0f;
                const float listH = (listAvail > 110.0f) ? listAvail : 110.0f;
                if (ImGui::BeginChild("SpawnerUtilList", ImVec2(0.0f, listH), true)) {
                    const float slotSize = 44.0f;
                    const float gap = 4.0f;
                    const float availW = ImGui::GetContentRegionAvail().x;
                    int cols = static_cast<int>((availW + gap) / (slotSize + gap));
                    if (cols < 1) cols = 1;

                    int placed = 0;
                    for (int i = 0; i < static_cast<int>(utilList->size()); ++i) {
                        const auto& it = (*utilList)[static_cast<std::size_t>(i)];
                        if (!ContainsCaseInsensitive(it.name, m_spawnerFilter) &&
                            !ContainsCaseInsensitive(it.code, m_spawnerFilter)) {
                            continue;
                        }
                        if (placed % cols != 0) {
                            ImGui::SameLine(0.0f, gap);
                        }
                        ++placed;

                        ImGui::PushID(i);
                        const ImVec2 cellMin = ImGui::GetCursorScreenPos();
                        const ImVec2 cellMax(cellMin.x + slotSize, cellMin.y + slotSize);
                        const bool clicked = ImGui::InvisibleButton("##stashSlot", ImVec2(slotSize, slotSize));
                        const bool hovered = ImGui::IsItemHovered();
                        const bool selected = (m_spawnerSelectedIdx == i);
                        if (clicked) {
                            m_spawnerSelectedIdx = i;
                        }

                        m_theme.DrawItemSlotFrame(cellMin, cellMax);
                        ImDrawList* draw = ImGui::GetWindowDrawList();
                        if (const SpriteTexture* spr = m_spriteLoader.GetSprite(it.invFile)) {
                            const float maxIcon = slotSize - 8.0f;
                            float dw = static_cast<float>(spr->width);
                            float dh = static_cast<float>(spr->height);
                            if (dw > maxIcon || dh > maxIcon) {
                                const float sc = maxIcon / (dw > dh ? dw : dh);
                                dw *= sc;
                                dh *= sc;
                            }
                            const ImVec2 imin(cellMin.x + (slotSize - dw) * 0.5f, cellMin.y + (slotSize - dh) * 0.5f);
                            draw->AddImage(
                                static_cast<ImTextureID>(static_cast<std::uintptr_t>(spr->texId)),
                                imin,
                                ImVec2(imin.x + dw, imin.y + dh));
                        } else {
                            // Short code fallback label
                            const ImVec2 ts = ImGui::CalcTextSize(it.code.c_str());
                            draw->AddText(
                                ImVec2(cellMin.x + (slotSize - ts.x) * 0.5f, cellMin.y + (slotSize - ts.y) * 0.5f),
                                IM_COL32(220, 200, 160, 255),
                                it.code.c_str());
                        }
                        if (selected) {
                            draw->AddRect(cellMin, cellMax, IM_COL32(242, 200, 108, 255), 1.0f, 0, 2.0f);
                        } else if (hovered) {
                            draw->AddRect(cellMin, cellMax, IM_COL32(180, 148, 92, 230), 1.0f, 0, 1.4f);
                        }
                        if (hovered) {
                            if (it.stackable && it.maxStack > 1) {
                                ImGui::SetTooltip("%s (Max Stack: %d)", it.name.c_str(), it.maxStack);
                            } else {
                                ImGui::SetTooltip("%s", it.name.c_str());
                            }
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndChild();
                selectedUtil = &(*utilList)[static_cast<std::size_t>(m_spawnerSelectedIdx)];

                if (selectedUtil->stackable && selectedUtil->maxStack > 1) {
                    if (ImGui::RadioButton("Single (1)", !m_spawnerFullStack)) {
                        m_spawnerFullStack = false;
                    }
                    ImGui::SameLine();
                    const std::string stackLbl = "Full Stack (" + std::to_string(selectedUtil->maxStack) + ")";
                    if (ImGui::RadioButton(stackLbl.c_str(), m_spawnerFullStack)) {
                        m_spawnerFullStack = true;
                    }
                } else {
                    m_spawnerFullStack = false;
                }
            }
        } else {
            const auto& usList = isUnique ? m_spawnerCfg.uniques : m_spawnerCfg.sets;
            const auto& subGroups = isUnique ? m_spawnerCfg.uniqueCategories : m_spawnerCfg.setNames;
            const std::string activeSub = (m_spawnerSubFilterIdx > 0 && m_spawnerSubFilterIdx <= static_cast<int>(subGroups.size()))
                ? subGroups[static_cast<std::size_t>(m_spawnerSubFilterIdx - 1)]
                : std::string();

            if (!usList.empty()) {
                if (m_spawnerSelectedIdx < 0 || m_spawnerSelectedIdx >= static_cast<int>(usList.size())) {
                    m_spawnerSelectedIdx = 0;
                    SyncSpawnerModValues();
                }

                const bool showRollSliders = m_cheatMode && m_spawnerSelectRolls;
                const float totalAvail = ImGui::GetContentRegionAvail().y - bottomReserve - (m_cheatMode ? 28.0f : 0.0f);
                const float listH = showRollSliders ? (totalAvail * 0.48f) : totalAvail;

                if (ImGui::BeginChild("SpawnerUSList", ImVec2(0.0f, (listH > 80.0f) ? listH : 80.0f), true)) {
                    for (int i = 0; i < static_cast<int>(usList.size()); ++i) {
                        const auto& it = usList[static_cast<std::size_t>(i)];
                        if (!activeSub.empty() && it.groupName != activeSub) {
                            continue;
                        }
                        if (!ContainsCaseInsensitive(it.name, m_spawnerFilter) &&
                            !ContainsCaseInsensitive(it.baseName, m_spawnerFilter) &&
                            !ContainsCaseInsensitive(it.groupName, m_spawnerFilter)) {
                            continue;
                        }
                        const std::string rowLabel = it.name + " (" + it.baseName + ")";
                        ImGui::PushID(i);
                        if (ImGui::Selectable(rowLabel.c_str(), m_spawnerSelectedIdx == i)) {
                            if (m_spawnerSelectedIdx != i) {
                                m_spawnerSelectedIdx = i;
                                SyncSpawnerModValues();
                            }
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndChild();

                selectedUS = &usList[static_cast<std::size_t>(m_spawnerSelectedIdx)];
                const bool hasFacetToggle = (selectedUS->altFileIndex >= 0 && !selectedUS->altMods.empty());
                if (hasFacetToggle) {
                    ImGui::TextUnformatted("Facet:");
                    ImGui::SameLine();
                    if (ImGui::RadioButton("Die", !m_spawnerFacetLevelUp)) {
                        m_spawnerFacetLevelUp = false;
                        SyncSpawnerModValues();
                    }
                    ImGui::SameLine();
                    if (ImGui::RadioButton("Level-Up", m_spawnerFacetLevelUp)) {
                        m_spawnerFacetLevelUp = true;
                        SyncSpawnerModValues();
                    }
                }
                const auto& activeUSMods = (hasFacetToggle && m_spawnerFacetLevelUp) ? selectedUS->altMods : selectedUS->mods;

                if (m_cheatMode) {
                    if (ImGui::Checkbox("Select Rolls", &m_spawnerSelectRolls)) {
                        if (!m_spawnerSelectRolls) {
                            m_spawnerUnlockValues = false;
                        }
                    }
                    if (m_spawnerSelectRolls) {
                        ImGui::SameLine();
                        if (ImGui::Checkbox("Unlock Values", &m_spawnerUnlockValues)) {
                            if (!m_spawnerUnlockValues && selectedUS) {
                                for (std::size_t i = 0; i < activeUSMods.size() && i < m_spawnerModValues.size(); ++i) {
                                    const auto& mod = activeUSMods[i];
                                    if (!mod.isCtc && !mod.isCharged) {
                                        if (m_spawnerModValues[i] < mod.minVal) m_spawnerModValues[i] = mod.minVal;
                                        if (m_spawnerModValues[i] > mod.maxVal) m_spawnerModValues[i] = mod.maxVal;
                                    }
                                }
                            }
                        }
                        const float slidersAvail = ImGui::GetContentRegionAvail().y - bottomReserve;
                        if (ImGui::BeginChild("SpawnerRollsScroll", ImVec2(0.0f, (slidersAvail > 70.0f) ? slidersAvail : 70.0f), true)) {
                            for (std::size_t i = 0; i < activeUSMods.size() && i < m_spawnerModValues.size(); ++i) {
                                const auto& mod = activeUSMods[i];
                                ImGui::PushID(static_cast<int>(i));
                                if (mod.isCtc) {
                                    ImGui::SliderInt((mod.skillName + " % Chance").c_str(), &m_spawnerModValues[i], 1, 100, "%d%%");
                                    ImGui::SliderInt((mod.skillName + " Level").c_str(), &m_spawnerModValues2[i], 1, 30);
                                } else if (!mod.isCharged) {
                                    const int activeMin = m_spawnerUnlockValues ? mod.unlockedMin : mod.minVal;
                                    const int activeMax = m_spawnerUnlockValues ? mod.unlockedMax : mod.maxVal;
                                    if (activeMin < activeMax) {
                                        ImGui::SliderInt(mod.stat.c_str(), &m_spawnerModValues[i], activeMin, activeMax);
                                    } else {
                                        ImGui::BulletText("%s", formatModRange(mod).c_str());
                                    }
                                } else {
                                    ImGui::BulletText("%s", mod.stat.c_str());
                                }
                                ImGui::PopID();
                            }
                        }
                        ImGui::EndChild();
                    }
                }
            }
        }

        const float spacerH = ImGui::GetContentRegionAvail().y - bottomReserve;
        if (spacerH > 0.0f) {
            ImGui::Dummy(ImVec2(0.0f, spacerH));
        }

        const CorruptionHook::CursorItemState cursorState = CorruptionHook::GetCursorItemState();
        const bool hasSelection = (selectedUtil != nullptr || selectedUS != nullptr);
        const bool canSpawn = CorruptionHook::IsItemRollSupported() && cursorState.inGame && hasSelection;
        if (!canSpawn) {
            ImGui::BeginDisabled();
        }
        if (m_theme.DrawPrimaryButton("Spawn Item")) {
            static std::mt19937 rng{std::random_device{}()};
            CorruptionHook::ItemRollRequest req;
            if (selectedUtil) {
                req.classId = selectedUtil->classId;
                req.quality = 2; // Normal
                req.itemLevel = 85;
                req.quantity = (selectedUtil->stackable && m_spawnerFullStack) ? selectedUtil->maxStack : 1;
                req.summary = selectedUtil->name + (req.quantity > 1 ? (" x" + std::to_string(req.quantity)) : "");
            } else if (selectedUS) {
                const bool useAltFacet = (selectedUS->altFileIndex >= 0 && !selectedUS->altMods.empty() && m_spawnerFacetLevelUp);
                const auto& spawnMods = useAltFacet ? selectedUS->altMods : selectedUS->mods;
                req.classId = selectedUS->classId;
                req.quality = selectedUS->isSet ? 5 : 7;
                req.fileIndex = useAltFacet ? selectedUS->altFileIndex : selectedUS->fileIndex;
                req.itemLevel = 85;
                req.identified = true;
                req.cheatOverrideAffixes = true; // exact fileIndex + exact/rolled props
                req.summary = selectedUS->name + (selectedUS->altFileIndex >= 0 ? (useAltFacet ? " (Level-Up)" : " (Die)") : "");

                for (std::size_t i = 0; i < spawnMods.size(); ++i) {
                    const auto& mod = spawnMods[i];
                    if (mod.propId < 0) continue;
                    CorruptionHook::ItemModApply apply;
                    apply.propId = mod.propId;
                    apply.param = mod.param;
                    if (mod.isCtc) {
                        const bool custom = m_cheatMode && m_spawnerSelectRolls && i < m_spawnerModValues.size();
                        apply.rawValue = custom ? m_spawnerModValues[i] : mod.minVal;
                        apply.rawMax = custom ? m_spawnerModValues2[i] : mod.maxVal;
                        apply.useDistinctMinMax = true;
                    } else if (mod.isCharged) {
                        apply.rawValue = mod.minVal;
                        apply.rawMax = mod.maxVal;
                        apply.useDistinctMinMax = true;
                    } else {
                        int val = mod.minVal;
                        if (m_cheatMode && m_spawnerSelectRolls && i < m_spawnerModValues.size()) {
                            val = m_spawnerModValues[i];
                        } else if (mod.minVal < mod.maxVal) {
                            val = std::uniform_int_distribution<int>(mod.minVal, mod.maxVal)(rng);
                        }
                        apply.rawValue = val * mod.rawScale;
                    }
                    req.extraMods.push_back(apply);
                }
            }
            CorruptionHook::QueueItemRoll(req);
        }
        if (!canSpawn) {
            ImGui::EndDisabled();
            if (!CorruptionHook::IsItemRollSupported()) {
                ImGui::TextDisabled("Item drop hook unavailable.");
            } else if (!cursorState.inGame) {
                ImGui::TextDisabled("Enter a single-player game to spawn items.");
            }
        }

        const std::string lastRollMsg = CorruptionHook::GetLastItemRollResult();
        if (!lastRollMsg.empty()) {
            if (CorruptionHook::IsLastItemRollError()) {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", lastRollMsg.c_str());
            } else {
                ImGui::TextUnformatted(lastRollMsg.c_str());
            }
        }

        // ===== RIGHT COLUMN: D2-STYLE ITEM PREVIEW =====
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.04f, 0.04f, 0.05f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.45f, 0.38f, 0.25f, 0.90f));
        if (ImGui::BeginChild("SpawnerPreviewBox", ImVec2(0.0f, 0.0f), true)) {
            const float availW = ImGui::GetContentRegionAvail().x;
            auto drawCentered = [&](const ImVec4& col, const std::string& txt) {
                const float tw = ImGui::CalcTextSize(txt.c_str()).x;
                if (tw < availW) {
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availW - tw) * 0.5f);
                }
                ImGui::TextColored(col, "%s", txt.c_str());
            };

            const std::string invFile = selectedUtil ? selectedUtil->invFile : (selectedUS ? selectedUS->invFile : "");
            if (const SpriteTexture* sprite = m_spriteLoader.GetSprite(invFile)) {
                float drawW = static_cast<float>(sprite->width);
                float drawH = static_cast<float>(sprite->height);
                const float maxH = 112.0f;
                if (drawH > maxH && drawH > 0.0f) {
                    const float scale = maxH / drawH;
                    drawW *= scale;
                    drawH = maxH;
                }
                const float slotPad = 8.0f;
                const float slotW = (drawW + slotPad * 2.0f < 64.0f) ? 64.0f : (drawW + slotPad * 2.0f);
                const float slotH = (drawH + slotPad * 2.0f < 64.0f) ? 64.0f : (drawH + slotPad * 2.0f);
                const float contentLeftX = ImGui::GetCursorScreenPos().x;
                if (slotW < availW) {
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availW - slotW) * 0.5f);
                }
                const ImVec2 slotMin = ImGui::GetCursorScreenPos();
                const ImVec2 slotMax(slotMin.x + slotW, slotMin.y + slotH);
                m_theme.DrawItemSlotFrame(slotMin, slotMax);
                ImGui::SetCursorScreenPos(ImVec2(
                    slotMin.x + (slotW - drawW) * 0.5f,
                    slotMin.y + (slotH - drawH) * 0.5f));
                ImGui::Image(
                    static_cast<ImTextureID>(static_cast<std::uintptr_t>(sprite->texId)),
                    ImVec2(drawW, drawH));
                ImGui::SetCursorScreenPos(ImVec2(contentLeftX, slotMax.y + 6.0f));
            }

            const ImVec4 white(0.95f, 0.95f, 0.95f, 1.0f);
            const ImVec4 blue(0.45f, 0.55f, 1.00f, 1.0f);
            const ImVec4 gold(0.78f, 0.70f, 0.47f, 1.0f);
            const ImVec4 green(0.00f, 0.88f, 0.00f, 1.0f);
            const ImVec4 orange(1.00f, 0.65f, 0.10f, 1.0f);
            const ImVec4 dim(0.75f, 0.75f, 0.75f, 1.0f);

            if (selectedUtil) {
                drawCentered(m_spawnerGroupIdx == 1 ? orange : white, selectedUtil->name);
                if (selectedUtil->reqLvl > 0) {
                    drawCentered(white, "Required Level: " + std::to_string(selectedUtil->reqLvl));
                }
                if (selectedUtil->stackable && selectedUtil->maxStack > 1) {
                    const int qty = m_spawnerFullStack ? selectedUtil->maxStack : 1;
                    drawCentered(dim, "Quantity: " + std::to_string(qty) + " (Max " + std::to_string(selectedUtil->maxStack) + ")");
                }
            } else if (selectedUS) {
                const bool useAltFacet = (selectedUS->altFileIndex >= 0 && !selectedUS->altMods.empty() && m_spawnerFacetLevelUp);
                const auto& previewMods = useAltFacet ? selectedUS->altMods : selectedUS->mods;
                drawCentered(
                    selectedUS->isSet ? green : gold,
                    selectedUS->name + (selectedUS->altFileIndex >= 0 ? (useAltFacet ? " (Level-Up)" : " (Die)") : ""));
                drawCentered(selectedUS->isSet ? green : gold, selectedUS->baseName);
                drawCentered(dim, selectedUS->groupName);
                ImGui::Spacing();
                if (selectedUS->maxAc > 0) {
                    drawCentered(white, "Defense: " + std::to_string(selectedUS->minAc) + "-" + std::to_string(selectedUS->maxAc));
                }
                if (selectedUS->maxDmg > 0) {
                    drawCentered(white, "Damage: " + std::to_string(selectedUS->minDmg) + " to " + std::to_string(selectedUS->maxDmg));
                }
                if (!selectedUS->noDurability && selectedUS->durability > 0) {
                    drawCentered(white, "Durability: " + std::to_string(selectedUS->durability) + " of " + std::to_string(selectedUS->durability));
                }
                if (selectedUS->reqLvl > 0) {
                    drawCentered(white, "Required Level: " + std::to_string(selectedUS->reqLvl));
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                for (std::size_t i = 0; i < previewMods.size(); ++i) {
                    const auto& mod = previewMods[i];
                    const bool showCustom = m_cheatMode && m_spawnerSelectRolls && i < m_spawnerModValues.size();
                    drawCentered(
                        blue,
                        showCustom ? formatModVal(mod, m_spawnerModValues[i], m_spawnerModValues2[i]) : formatModRange(mod));
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(2);

        ImGui::EndTable();
    }
}

void Overlay::SyncCharacterFromSnapshot(bool forceAll) {
    const CorruptionHook::CharacterSnapshot snap = CorruptionHook::GetCharacterSnapshot();
    if (!snap.inGame) {
        return;
    }
    if (!forceAll && m_charSyncedOnce) {
        return;
    }
    m_charSyncedOnce = true;
    m_charStr = snap.strength;
    m_charDex = snap.dexterity;
    m_charEnr = snap.energy;
    m_charVit = snap.vitality;
    m_charLevel = snap.level;
    m_charExp = snap.experience;
    m_charStatPts = snap.statPoints;
    m_charSkillPts = snap.skillPoints;
    m_charQuestDiff = snap.currentDifficulty;
    m_charQuests = snap.quests;
    m_charWpDiff = snap.currentDifficulty;
    m_charWaypoints = snap.waypoints;
    m_charSkillEdits.clear();
    for (const auto& kv : snap.skills) {
        m_charSkillEdits[kv.first] = kv.second;
    }
    m_lastCharSnap = snap;
}

void Overlay::RenderCharacterTab() {
    const CorruptionHook::CharacterSnapshot snap = CorruptionHook::GetCharacterSnapshot();
    if (!snap.inGame) {
        m_charSyncedOnce = false;
        ImGui::Spacing();
        ImGui::TextDisabled("Enter a single-player game to view or edit your character.");
        return;
    }
    if (!m_charSyncedOnce) {
        SyncCharacterFromSnapshot(true);
    } else if (!ImGui::IsAnyItemActive()) {
        // Live-update individual fields whenever they change in-game
        if (snap.strength != m_lastCharSnap.strength) m_charStr = snap.strength;
        if (snap.dexterity != m_lastCharSnap.dexterity) m_charDex = snap.dexterity;
        if (snap.energy != m_lastCharSnap.energy) m_charEnr = snap.energy;
        if (snap.vitality != m_lastCharSnap.vitality) m_charVit = snap.vitality;
        if (snap.level != m_lastCharSnap.level) m_charLevel = snap.level;
        if (snap.experience != m_lastCharSnap.experience) {
            m_charExp = snap.experience;
        }
        if (snap.statPoints != m_lastCharSnap.statPoints) m_charStatPts = snap.statPoints;
        if (snap.skillPoints != m_lastCharSnap.skillPoints) m_charSkillPts = snap.skillPoints;
        if (snap.skills != m_lastCharSnap.skills) {
            for (const auto& kv : snap.skills) {
                m_charSkillEdits[kv.first] = kv.second;
            }
        }
        for (int d = 0; d < 3; ++d) {
            if (snap.quests[static_cast<std::size_t>(d)] != m_lastCharSnap.quests[static_cast<std::size_t>(d)]) {
                m_charQuests[static_cast<std::size_t>(d)] = snap.quests[static_cast<std::size_t>(d)];
            }
            if (snap.waypoints[static_cast<std::size_t>(d)] != m_lastCharSnap.waypoints[static_cast<std::size_t>(d)]) {
                m_charWaypoints[static_cast<std::size_t>(d)] = snap.waypoints[static_cast<std::size_t>(d)];
            }
        }
        m_lastCharSnap = snap;
    }

    static const char* kClassNames[7] = {
        "Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian", "Druid", "Assassin"
    };
    static const char* kDiffNames[3] = {"Normal", "Nightmare", "Hell"};
    const char* className = (snap.classId >= 0 && snap.classId < 7) ? kClassNames[snap.classId] : "Unknown";
    const char* diffName = (snap.currentDifficulty >= 0 && snap.currentDifficulty < 3) ? kDiffNames[snap.currentDifficulty] : "Normal";

    ImGui::Text("%s  |  Level %d  |  Current Difficulty: %s", className, snap.level, diffName);
    ImGui::SameLine();
    if (ImGui::SmallButton("Refresh from Character")) {
        SyncCharacterFromSnapshot(true);
    }
    ImGui::Spacing();

    // Sub-section buttons
    const float subGap = 6.0f;
    const float subW = (ImGui::GetContentRegionAvail().x - subGap * 3.0f) / 4.0f;
    if (m_theme.DrawGothicTab("Stats/Skills", m_charSubTab == 0, subW)) {
        m_charSubTab = 0;
    }
    ImGui::SameLine(0.0f, subGap);
    if (m_theme.DrawGothicTab("Bonus Stats", m_charSubTab == 1, subW)) {
        m_charSubTab = 1;
    }
    ImGui::SameLine(0.0f, subGap);
    if (m_theme.DrawGothicTab("Quests", m_charSubTab == 2, subW)) {
        m_charSubTab = 2;
    }
    ImGui::SameLine(0.0f, subGap);
    if (m_theme.DrawGothicTab("Waypoints", m_charSubTab == 3, subW)) {
        m_charSubTab = 3;
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const float bottomReserve = 30.0f;
    const float bodyHeight = ImGui::GetContentRegionAvail().y - bottomReserve;

    if (ImGui::BeginChild("CharacterTabBody", ImVec2(0.0f, bodyHeight > 120.0f ? bodyHeight : 120.0f), false)) {
        if (m_charSubTab == 0) {
            // === STATS / SKILLS (4-column split: Attributes | Skill Tree | Per-Level Settings | Applied) ===
            if (ImGui::BeginTable("CharStatsSkillsSplit", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Attributes", ImGuiTableColumnFlags_WidthStretch, 0.21f);
                ImGui::TableSetupColumn("Skills", ImGuiTableColumnFlags_WidthStretch, 0.37f);
                ImGui::TableSetupColumn("PerLevel", ImGuiTableColumnFlags_WidthStretch, 0.23f);
                ImGui::TableSetupColumn("PerLevelApplied", ImGuiTableColumnFlags_WidthStretch, 0.19f);
                ImGui::TableNextRow();

                // Left column: Respec + Attributes
                ImGui::TableSetColumnIndex(0);
                const bool canRespec = CorruptionHook::IsRespecSupported();
                if (!canRespec) {
                    ImGui::BeginDisabled();
                }
                if (m_theme.DrawPrimaryButton("Respec Character (Akara / Token)")) {
                    CorruptionHook::QueueRespec();
                }
                if (!canRespec) {
                    ImGui::EndDisabled();
                    ImGui::TextDisabled("Respec unavailable for this D2Game.dll.");
                } else {
                    ImGui::TextDisabled("Resets allocated stats & skills.");
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::BeginDisabled(!m_cheatMode);
                ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Character Attributes");
                if (!m_cheatMode) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(Cheat)");
                }
                ImGui::TextDisabled("Click +/-: 1 | Ctrl: 5");
                ImGui::TextDisabled("Shift: 20 | Ctrl+Shift: 100");

                const ImGuiIO& io = ImGui::GetIO();
                const int attrStep = (io.KeyCtrl && io.KeyShift) ? 100 : (io.KeyShift ? 20 : (io.KeyCtrl ? 5 : 1));

                bool statsCommit = false;
                auto markStatsCommit = [&](bool changed) {
                    if ((changed && !ImGui::IsItemActive()) || ImGui::IsItemDeactivatedAfterEdit()) {
                        statsCommit = true;
                    }
                };

                ImGui::PushItemWidth(135.0f);
                markStatsCommit(ImGui::InputInt("Strength", &m_charStr, attrStep, attrStep));
                markStatsCommit(ImGui::InputInt("Dexterity", &m_charDex, attrStep, attrStep));
                markStatsCommit(ImGui::InputInt("Energy", &m_charEnr, attrStep, attrStep));
                markStatsCommit(ImGui::InputInt("Vitality", &m_charVit, attrStep, attrStep));
                ImGui::Spacing();

                const int prevLevel = m_charLevel;
                const bool lvlChanged = ImGui::InputInt("Level", &m_charLevel, attrStep, attrStep);
                if (lvlChanged) {
                    if (m_charLevel < 1) m_charLevel = 1;
                    if (m_charLevel > 99) m_charLevel = 99;
                    if (m_charLevel != prevLevel && m_hasCharCfg &&
                        static_cast<std::size_t>(m_charLevel - 1) < m_charCfg.experienceTable.size()) {
                        m_charExp = m_charCfg.experienceTable[static_cast<std::size_t>(m_charLevel - 1)];
                    }
                }
                markStatsCommit(lvlChanged);

                // Experience display: current / max for current level / max at level 99
                uint32_t lvlMaxExp = 0;
                uint32_t max99Exp = 0;
                if (m_hasCharCfg && m_charCfg.experienceTable.size() >= 99) {
                    const int lvlIdx = (m_charLevel < 99) ? m_charLevel : 98;
                    lvlMaxExp = m_charCfg.experienceTable[static_cast<std::size_t>(lvlIdx)];
                    max99Exp = m_charCfg.experienceTable[98];
                }
                const bool expChanged = ImGui::InputScalar("Experience", ImGuiDataType_U64, &m_charExp);
                if (expChanged) {
                    if (max99Exp > 0 && m_charExp > static_cast<uint64_t>(max99Exp)) {
                        m_charExp = static_cast<uint64_t>(max99Exp);
                    }
                    if (m_hasCharCfg && m_charCfg.experienceTable.size() >= 99) {
                        int newLvl = 1;
                        for (int i = 0; i < 99; ++i) {
                            if (m_charExp >= m_charCfg.experienceTable[static_cast<std::size_t>(i)]) {
                                newLvl = i + 1;
                            } else {
                                break;
                            }
                        }
                        m_charLevel = newLvl;
                        const int lvlIdx = (m_charLevel < 99) ? m_charLevel : 98;
                        lvlMaxExp = m_charCfg.experienceTable[static_cast<std::size_t>(lvlIdx)];
                    }
                }
                markStatsCommit(expChanged);
                ImGui::TextDisabled("XP: %u / %u / %u", static_cast<uint32_t>(m_charExp), lvlMaxExp, max99Exp);
                ImGui::Spacing();

                markStatsCommit(ImGui::InputInt("Unused Stat Pts", &m_charStatPts, attrStep, attrStep));
                markStatsCommit(ImGui::InputInt("Unused Skill Pts", &m_charSkillPts, attrStep, attrStep));
                ImGui::PopItemWidth();

                if (m_charStr < 0) m_charStr = 0;
                if (m_charDex < 0) m_charDex = 0;
                if (m_charEnr < 0) m_charEnr = 0;
                if (m_charVit < 0) m_charVit = 0;
                if (m_charStatPts < 0) m_charStatPts = 0;
                if (m_charSkillPts < 0) m_charSkillPts = 0;
                if (m_charLevel < 1) m_charLevel = 1;
                if (m_charLevel > 99) m_charLevel = 99;

                auto applyStatsNow = [&]() {
                    CorruptionHook::CharacterStatsRequest req;
                    req.strength = m_charStr;
                    req.dexterity = m_charDex;
                    req.energy = m_charEnr;
                    req.vitality = m_charVit;
                    req.level = m_charLevel;
                    req.experience = static_cast<uint32_t>(m_charExp);
                    req.statPoints = m_charStatPts;
                    req.skillPoints = m_charSkillPts;
                    if (m_hasCharCfg && m_charCfg.experienceTable.size() >= 99) {
                        req.updateExpBounds = true;
                        req.lastExp = m_charCfg.experienceTable[static_cast<std::size_t>(m_charLevel - 1)];
                        req.nextExp = (m_charLevel < 99)
                            ? m_charCfg.experienceTable[static_cast<std::size_t>(m_charLevel)]
                            : m_charCfg.experienceTable[98];
                    }
                    CorruptionHook::QueueApplyStats(req);
                };

                if (statsCommit) {
                    applyStatsNow();
                }
                ImGui::EndDisabled();

                // Middle column: Mini Skill Tree
                ImGui::TableSetColumnIndex(1);
                ImGui::BeginDisabled(!m_cheatMode);
                ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Skill Tree");
                if (!m_cheatMode) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(Cheat)");
                }
                const CharacterClassDef* clsDef = nullptr;
                if (m_hasCharCfg) {
                    for (const auto& c : m_charCfg.classes) {
                        if (c.id == snap.classId) {
                            clsDef = &c;
                            break;
                        }
                    }
                }
                if (!clsDef) {
                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                        "Character skill data not loaded: %s", m_charCfgStatusMsg.c_str());
                } else {
                    if (ImGui::BeginTabBar("CharSkillTrees")) {
                        // In-game D2 orders skill tree tabs bottom-to-top (page 3, page 2, page 1)
                        for (int p = 3; p >= 1; --p) {
                            const char* treeName = (static_cast<std::size_t>(p - 1) < clsDef->tabNames.size())
                                ? clsDef->tabNames[static_cast<std::size_t>(p - 1)].c_str()
                                : "Tree";
                            if (ImGui::BeginTabItem(treeName)) {
                                if (ImGui::BeginTable("SkillTreeGrid", 3,
                                    ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
                                    for (int r = 1; r <= 6; ++r) {
                                        ImGui::TableNextRow();
                                        for (int c = 1; c <= 3; ++c) {
                                            ImGui::TableSetColumnIndex(c - 1);
                                            bool found = false;
                                            for (const auto& sk : clsDef->skills) {
                                                if (sk.page == p && sk.row == r && sk.col == c) {
                                                    found = true;
                                                    int& val = m_charSkillEdits[sk.id];
                                                    ImGui::PushID(sk.id);
                                                    ImGui::TextUnformatted(sk.name.c_str());
                                                    ImGui::PushItemWidth(96.0f);
                                                    const bool skChanged = ImGui::InputInt("##lvl", &val, 1, 5);
                                                    if (skChanged) {
                                                        if (val < 0) val = 0;
                                                        if (val > 99) val = 99;
                                                    }
                                                    if ((skChanged && !ImGui::IsItemActive()) || ImGui::IsItemDeactivatedAfterEdit()) {
                                                        CorruptionHook::QueueApplySkills({{sk.id, val}});
                                                    }
                                                    ImGui::PopItemWidth();
                                                    ImGui::PopID();
                                                }
                                            }
                                            if (!found) {
                                                ImGui::Dummy(ImVec2(0.0f, 30.0f));
                                            }
                                        }
                                    }
                                    ImGui::EndTable();
                                }
                                ImGui::EndTabItem();
                            }
                        }
                        ImGui::EndTabBar();
                    }
                }
                ImGui::EndDisabled();

                // Column 2: Per Level Settings (scrollable, greyed out in Vanilla)
                ImGui::TableSetColumnIndex(2);
                ImGui::BeginDisabled(!m_cheatMode);
                ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Per Level Settings");
                ImGui::SameLine();
                bool plCommit = false;
                if (ImGui::SmallButton("Default")) {
                    m_perLevelCfg = {};
                    plCommit = true;
                }
                if (!m_cheatMode) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(Cheat)");
                }
                const auto& plDefs = CorruptionHook::GetPerLevelModDefs();
                if (ImGui::BeginChild("PerLevelSettingsScroll", ImVec2(0.0f, 0.0f), false)) {
                    auto drawPlField = [&](const char* label, double* val) {
                        ImGui::PushItemWidth(96.0f);
                        const bool changed = ImGui::InputDouble(label, val, 0.1, 1.0, "%.2f");
                        if (changed && *val < 0.0) {
                            *val = 0.0;
                        }
                        if ((changed && !ImGui::IsItemActive()) || ImGui::IsItemDeactivatedAfterEdit()) {
                            plCommit = true;
                        }
                        ImGui::PopItemWidth();
                    };
                    drawPlField("Stats", &m_perLevelCfg.statsPerLevel);
                    drawPlField("Skills", &m_perLevelCfg.skillsPerLevel);
                    ImGui::Separator();
                    for (std::size_t i = 0; i < plDefs.size(); ++i) {
                        ImGui::PushID(static_cast<int>(i + 900));
                        drawPlField(plDefs[i].label, &m_perLevelCfg.mods[i]);
                        ImGui::PopID();
                    }
                }
                ImGui::EndChild();
                if (plCommit) {
                    CorruptionHook::SetPerLevelSettings(m_perLevelCfg);
                    SavePerLevelSettings();
                }
                ImGui::EndDisabled();

                // Column 3: Permanently greyed-out Per Level Bonuses Applied
                ImGui::TableSetColumnIndex(3);
                const int lvlsGained = (snap.level > 1) ? (snap.level - 1) : 0;
                auto wholeBonus = [&](double rate) {
                    return static_cast<int>(std::floor(lvlsGained * rate + 1e-9));
                };
                static constexpr int kClassBaseStats[7] = {80, 80, 80, 85, 85, 80, 85};
                const int baseStats = (snap.classId >= 0 && snap.classId < 7) ? kClassBaseStats[snap.classId] : 80;
                int lamEsenCnt = 0, denCnt = 0, radCnt = 0, izualCnt = 0;
                for (int d = 0; d < 3; ++d) {
                    const auto& qd = snap.quests[static_cast<std::size_t>(d)];
                    if (qd[1]) ++denCnt;
                    if (qd[9]) ++radCnt;
                    if (qd[17]) ++lamEsenCnt;
                    if (qd[25]) ++izualCnt;
                }
                const int actualTotalStats = snap.strength + snap.dexterity + snap.energy + snap.vitality + snap.statPoints;
                const int vanillaStats = baseStats + lvlsGained * 5 + lamEsenCnt * 5;
                const int curStatsVsVanilla = actualTotalStats - vanillaStats;

                int allocatedSkills = 0;
                if (clsDef) {
                    for (const auto& kv : snap.skills) {
                        for (const auto& sk : clsDef->skills) {
                            if (sk.id == kv.first) {
                                allocatedSkills += kv.second;
                                break;
                            }
                        }
                    }
                }
                const int actualTotalSkills = allocatedSkills + snap.skillPoints;
                const int vanillaSkills = lvlsGained + denCnt + radCnt + izualCnt * 2;
                const int curSkillsVsVanilla = actualTotalSkills - vanillaSkills;

                const int nextLvlStats = (snap.level < 99)
                    ? (static_cast<int>(std::floor(snap.level * m_perLevelCfg.statsPerLevel + 1e-9)) - wholeBonus(m_perLevelCfg.statsPerLevel))
                    : 0;
                const int nextLvlSkills = (snap.level < 99)
                    ? (static_cast<int>(std::floor(snap.level * m_perLevelCfg.skillsPerLevel + 1e-9)) - wholeBonus(m_perLevelCfg.skillsPerLevel))
                    : 0;
                const int respecStatsVsVanilla = wholeBonus(m_perLevelCfg.statsPerLevel) - lvlsGained * 5;
                const int respecSkillsVsVanilla = wholeBonus(m_perLevelCfg.skillsPerLevel) - lvlsGained * 1;

                ImGui::BeginDisabled(true);
                ImGui::TextUnformatted("Per Level Bonuses Applied");
                if (ImGui::BeginChild("PerLevelAppliedScroll", ImVec2(0.0f, 0.0f), false)) {
                    ImGui::TextUnformatted("Stats / Skills vs Vanilla");
                    ImGui::Text("Current:  %+d st | %+d sk", curStatsVsVanilla, curSkillsVsVanilla);
                    ImGui::Text("Next Lvl: +%d st | +%d sk", nextLvlStats, nextLvlSkills);
                    ImGui::Text("Respec:   %+d st | %+d sk", respecStatsVsVanilla, respecSkillsVsVanilla);
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();
                    ImGui::TextUnformatted("Bonuses Applied Live");
                    ImGui::TextWrapped("(Updates immediately at whole numbers)");
                    for (std::size_t i = 0; i < plDefs.size(); ++i) {
                        const int val = wholeBonus(m_perLevelCfg.mods[i]);
                        ImGui::Text("%s: +%d%s", plDefs[i].label, val, plDefs[i].unit);
                    }
                }
                ImGui::EndChild();
                ImGui::EndDisabled();

                ImGui::EndTable();
            }
        } else if (m_charSubTab == 1) {
            // === BONUS STATS (flat stats unrelated to level-ups, greyed out in Vanilla) ===
            ImGui::BeginDisabled(!m_cheatMode);
            ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Bonus Stats");
            ImGui::SameLine();
            ImGui::TextDisabled("(Updates immediately)");
            if (!m_cheatMode) {
                ImGui::SameLine();
                ImGui::TextDisabled("(Cheat)");
            }
            const auto& plDefs = CorruptionHook::GetPerLevelModDefs();
            bool fbCommit = false;
            ImGui::SameLine(0.0f, 16.0f);
            if (ImGui::SmallButton("Clear All")) {
                m_perLevelCfg.flatBonuses = {};
                m_perLevelCfg.cannotBeFrozen = false;
                m_perLevelCfg.preventMonsterHeal = false;
                fbCommit = true;
            }
            ImGui::Spacing();

            // Boolean bonuses (not applicable to per-level)
            if (ImGui::Checkbox("Cannot Be Frozen", &m_perLevelCfg.cannotBeFrozen)) {
                fbCommit = true;
            }
            ImGui::SameLine(0.0f, 20.0f);
            if (ImGui::Checkbox("Prevent Monster Heal", &m_perLevelCfg.preventMonsterHeal)) {
                fbCommit = true;
            }
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::BeginChild("BonusStatsScroll", ImVec2(0.0f, 0.0f), false)) {
                for (std::size_t i = 0; i < plDefs.size(); ++i) {
                    ImGui::PushID(static_cast<int>(i + 1500));
                    int& val = m_perLevelCfg.flatBonuses[i];
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("%s", plDefs[i].label);
                    ImGui::SameLine(175.0f);
                    ImGui::PushItemWidth(165.0f);
                    const bool changed = ImGui::InputInt("##fb", &val, 1, 10);
                    if ((changed && !ImGui::IsItemActive()) || ImGui::IsItemDeactivatedAfterEdit()) {
                        fbCommit = true;
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    if (ImGui::SmallButton("+1")) { val += 1; fbCommit = true; }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("+5")) { val += 5; fbCommit = true; }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("+10")) { val += 10; fbCommit = true; }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("+100")) { val += 100; fbCommit = true; }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear")) { val = 0; fbCommit = true; }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            if (fbCommit) {
                CorruptionHook::SetPerLevelSettings(m_perLevelCfg);
                SavePerLevelSettings();
            }
            ImGui::EndDisabled();
        } else if (m_charSubTab == 2) {
            // === QUESTS (compact 5-column layout, fits default GUI size) ===
            ImGui::BeginDisabled(!m_cheatMode);
            ImGui::TextUnformatted("Diff:");
            ImGui::SameLine();
            for (int d = 0; d < 3; ++d) {
                if (d > 0) ImGui::SameLine();
                if (ImGui::RadioButton(kDiffNames[d], m_charQuestDiff == d)) {
                    m_charQuestDiff = d;
                }
            }
            if (m_charQuestDiff == snap.currentDifficulty) {
                ImGui::SameLine();
                ImGui::TextDisabled("(cur)");
            }
            static constexpr int kAllQuestIds[] = {
                1, 2, 3, 4, 5, 6, 7,
                9, 10, 11, 12, 13, 14, 15,
                17, 18, 19, 20, 21, 22, 23,
                25, 26, 27, 28,
                35, 36, 37, 38, 39, 40
            };
            auto& qbits = m_charQuests[static_cast<std::size_t>(m_charQuestDiff)];
            ImGui::SameLine(0.0f, 12.0f);
            if (ImGui::SmallButton("Complete All (Diff)")) {
                for (int qid : kAllQuestIds) {
                    qbits[qid] = true;
                }
                CorruptionHook::QueueCompleteAllQuests(m_charQuestDiff);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Complete All (All Diffs)")) {
                for (int d = 0; d < 3; ++d) {
                    for (int qid : kAllQuestIds) {
                        m_charQuests[static_cast<std::size_t>(d)][qid] = true;
                    }
                }
                CorruptionHook::QueueCompleteAllQuests(-1);
            }
            if (!m_cheatMode) {
                ImGui::SameLine();
                ImGui::TextDisabled("(Cheat)");
            }
            ImGui::Spacing();

            struct QuestEntry { int id; const char* name; };
            struct ActQuests { const char* title; const QuestEntry* items; int count; };
            static const QuestEntry kAct1[] = {
                {1, "Den of Evil"}, {2, "Burial Grounds"}, {3, "Tools of Trade"},
                {4, "Search for Cain"}, {5, "Forgotten Tower"}, {6, "Andariel (A1)"},
            };
            static const QuestEntry kAct2[] = {
                {9, "Radament"}, {10, "Horadric Staff"}, {11, "Tainted Sun"},
                {12, "Arcane Sanct."}, {13, "The Summoner"}, {14, "Duriel (A2)"},
            };
            static const QuestEntry kAct3[] = {
                {17, "Lam Esen"}, {18, "Khalim's Will"}, {19, "Gidbinn"},
                {20, "Golden Bird"}, {21, "Travincal"}, {22, "Mephisto (A3)"},
            };
            static const QuestEntry kAct4[] = {
                {25, "Izual"}, {27, "Hell's Forge"}, {26, "Diablo (A4)"},
            };
            static const QuestEntry kAct5[] = {
                {35, "Shenk"}, {36, "Mt. Arreat"}, {37, "Anya"},
                {38, "Nihlathak"}, {39, "Ancients"}, {40, "Baal (A5)"},
            };
            static const ActQuests kActs[5] = {
                {"Act 1", kAct1, 6}, {"Act 2", kAct2, 6}, {"Act 3", kAct3, 6},
                {"Act 4", kAct4, 3}, {"Act 5", kAct5, 6},
            };

            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 2.0f));

            auto drawActBlock = [&](int a) {
                ImGui::PushID(a);
                ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "%s", kActs[a].title);
                ImGui::SameLine();
                if (ImGui::SmallButton("All")) {
                    for (int i = 0; i < kActs[a].count; ++i) qbits[kActs[a].items[i].id] = true;
                    CorruptionHook::QueueApplyQuests(m_charQuestDiff, qbits);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("None")) {
                    for (int i = 0; i < kActs[a].count; ++i) qbits[kActs[a].items[i].id] = false;
                    CorruptionHook::QueueApplyQuests(m_charQuestDiff, qbits);
                }
                for (int i = 0; i < kActs[a].count; ++i) {
                    if (ImGui::Checkbox(kActs[a].items[i].name, &qbits[kActs[a].items[i].id])) {
                        CorruptionHook::QueueApplyQuests(m_charQuestDiff, qbits);
                    }
                }
                ImGui::Spacing();
                ImGui::PopID();
            };

            auto drawRewardButton = [&](const char* label, int idx, CorruptionHook::QuestRewardType type) {
                const int count = m_questRewardRedeems[static_cast<std::size_t>(idx)];
                const bool maxed = (!m_unlockQuestRewards && count >= 3);
                ImGui::BeginDisabled(maxed || !m_cheatMode);
                const float btnW = ImGui::GetContentRegionAvail().x;
                const ImVec2 btnPos = ImGui::GetCursorScreenPos();
                const float btnH = ImGui::GetFrameHeight() + 2.0f;
                ImGui::PushID(idx + 500);
                // Render button with empty label so we can draw left-aligned text + right-aligned N/NM/H badges
                if (ImGui::Button("##rwd", ImVec2(btnW, btnH))) {
                    if (m_questRewardRedeems[static_cast<std::size_t>(idx)] < 3 || m_unlockQuestRewards) {
                        if (m_questRewardRedeems[static_cast<std::size_t>(idx)] < 3) {
                            ++m_questRewardRedeems[static_cast<std::size_t>(idx)];
                        }
                        CorruptionHook::QueueGrantQuestReward(type);
                    }
                }
                ImGui::PopID();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const float textY = btnPos.y + (btnH - ImGui::GetFontSize()) * 0.5f;
                const ImU32 labelCol = ImGui::GetColorU32((maxed || !m_cheatMode) ? ImGuiCol_TextDisabled : ImGuiCol_Text);
                dl->AddText(ImVec2(btnPos.x + 6.0f, textY), labelCol, label);

                // Right-corner N/NM/H badges (red until redeemed, green once redeemed)
                const ImU32 greenCol = IM_COL32(75, 220, 95, 255);
                const ImU32 redCol = IM_COL32(225, 70, 70, 255);
                const ImU32 slashCol = IM_COL32(150, 150, 150, 255);
                const char* tags[3] = {"N", "NM", "H"};
                float totalW = ImGui::CalcTextSize("N/NM/H").x;
                float bx = btnPos.x + btnW - totalW - 5.0f;
                for (int t = 0; t < 3; ++t) {
                    if (t > 0) {
                        dl->AddText(ImVec2(bx, textY), slashCol, "/");
                        bx += ImGui::CalcTextSize("/").x;
                    }
                    dl->AddText(ImVec2(bx, textY), (count > t) ? greenCol : redCol, tags[t]);
                    bx += ImGui::CalcTextSize(tags[t]).x;
                }
                ImGui::EndDisabled();
            };

            if (ImGui::BeginTable("Quests5ColLayout", 5, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("A1", ImGuiTableColumnFlags_WidthStretch, 0.17f);
                ImGui::TableSetupColumn("A2", ImGuiTableColumnFlags_WidthStretch, 0.17f);
                ImGui::TableSetupColumn("A3", ImGuiTableColumnFlags_WidthStretch, 0.17f);
                ImGui::TableSetupColumn("A4A5", ImGuiTableColumnFlags_WidthStretch, 0.19f);
                ImGui::TableSetupColumn("Rewards", ImGuiTableColumnFlags_WidthStretch, 0.30f);
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                drawActBlock(0); // Act 1

                ImGui::TableSetColumnIndex(1);
                drawActBlock(1); // Act 2

                ImGui::TableSetColumnIndex(2);
                drawActBlock(2); // Act 3

                ImGui::TableSetColumnIndex(3);
                drawActBlock(3); // Act 4
                drawActBlock(4); // Act 5

                ImGui::TableSetColumnIndex(4);
                ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Quest Rewards");
                ImGui::SameLine();
                ImGui::Checkbox("Unlock", &m_unlockQuestRewards);
                drawRewardButton("Den (+1 Skill)", 0, CorruptionHook::QuestRewardType::DenSkill);
                drawRewardButton("Radament (+1 Skill)", 1, CorruptionHook::QuestRewardType::RadamentSkill);
                drawRewardButton("Golden Bird (+20 HP)", 2, CorruptionHook::QuestRewardType::GoldenBirdLife);
                drawRewardButton("Lam Esen (+5 Stats)", 3, CorruptionHook::QuestRewardType::LamEsenStats);
                drawRewardButton("Izual (+2 Skills)", 4, CorruptionHook::QuestRewardType::IzualSkills);
                drawRewardButton("Anya (+10 All Res)", 5, CorruptionHook::QuestRewardType::AnyaResist);
                ImGui::Spacing();
                bool allMaxed = true;
                for (int r = 0; r < 6; ++r) {
                    if (m_questRewardRedeems[static_cast<std::size_t>(r)] < 3) {
                        allMaxed = false;
                        break;
                    }
                }
                ImGui::BeginDisabled((!m_unlockQuestRewards && allMaxed) || !m_cheatMode);
                if (m_theme.DrawPrimaryButton("Grant All (1 Diff)")) {
                    uint32_t mask = 0;
                    for (int r = 0; r < 6; ++r) {
                        if (m_unlockQuestRewards || m_questRewardRedeems[static_cast<std::size_t>(r)] < 3) {
                            mask |= (1u << r);
                            if (m_questRewardRedeems[static_cast<std::size_t>(r)] < 3) {
                                ++m_questRewardRedeems[static_cast<std::size_t>(r)];
                            }
                        }
                    }
                    if (mask != 0) {
                        CorruptionHook::QueueGrantQuestRewardsMask(mask);
                    }
                }
                ImGui::EndDisabled();
                ImGui::EndTable();
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // Quest Item Spawner (verified PD2 S14 class IDs; Pandemonium & Token excluded)
            ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Quest Item Spawner");
            if (!m_cheatMode) {
                ImGui::SameLine();
                ImGui::TextDisabled("(Cheat)");
            } else {
                const std::string lastRollMsg = CorruptionHook::GetLastItemRollResult();
                if (!lastRollMsg.empty()) {
                    ImGui::SameLine(0.0f, 14.0f);
                    const bool rollErr = CorruptionHook::IsLastItemRollError();
                    ImGui::TextColored(
                        rollErr ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f) : ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
                        "%s", lastRollMsg.c_str());
                }
            }
            struct QuestItemDef { int classId; const char* name; };
            static const QuestItemDef kQiAct1[] = {
                {539, "Scroll of Inifuss"}, {540, "Key to Cairn Stones"},
                {89, "Horadric Malus"}, {88, "Wirt's Leg"},
            };
            static const QuestItemDef kQiAct2[] = {
                {567, "Book of Skill"}, {564, "Horadric Cube"},
                {92, "Staff of Kings"}, {536, "Viper Amulet"}, {91, "Horadric Staff"},
            };
            static const QuestItemDef kQiAct3[] = {
                {561, "Jade Figurine"}, {562, "Golden Bird"}, {560, "Potion of Life"},
                {87, "Gidbinn"}, {563, "Lam Esen's Tome"}, {566, "Mephisto Soulstone"},
                {568, "Khalim's Eye"}, {570, "Khalim's Brain"}, {569, "Khalim's Heart"},
                {173, "Khalim's Flail"}, {174, "Khalim's Will"},
            };
            static const QuestItemDef kQiAct4[] = {
                {90, "Hellforge Hammer"},
            };
            static const QuestItemDef kQiAct5[] = {
                {659, "Malah's Potion"}, {661, "Scroll of Resistance"},
            };
            const bool canSpawnQi = CorruptionHook::IsItemRollSupported() && snap.inGame;
            auto drawQiCol = [&](const char* title, const QuestItemDef* items, int count) {
                ImGui::TextColored(ImVec4(0.78f, 0.70f, 0.47f, 1.0f), "%s", title);
                ImGui::BeginDisabled(!canSpawnQi || !m_cheatMode);
                for (int i = 0; i < count; ++i) {
                    if (ImGui::Button(items[i].name, ImVec2(-1.0f, 0.0f))) {
                        CorruptionHook::ItemRollRequest req;
                        req.classId = items[i].classId;
                        req.quality = 2; // Normal
                        req.itemLevel = 1;
                        req.identified = true;
                        req.summary = items[i].name;
                        CorruptionHook::QueueItemRoll(req);
                    }
                }
                ImGui::EndDisabled();
            };

            if (ImGui::BeginTable("QuestItemSpawnerTable", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                drawQiCol("Act 1", kQiAct1, 4);
                ImGui::Spacing();
                drawQiCol("Act 4", kQiAct4, 1);

                ImGui::TableSetColumnIndex(1);
                drawQiCol("Act 2", kQiAct2, 5);
                ImGui::Spacing();
                drawQiCol("Act 5", kQiAct5, 2);

                ImGui::TableSetColumnIndex(2);
                drawQiCol("Act 3 (Part 1)", kQiAct3, 6);

                ImGui::TableSetColumnIndex(3);
                drawQiCol("Act 3 (Khalim)", kQiAct3 + 6, 5);

                ImGui::EndTable();
            }

            ImGui::PopStyleVar(2);
            ImGui::EndDisabled();
        } else if (m_charSubTab == 3) {
            // === WAYPOINTS (5-column layout, greyed out in Vanilla) ===
            ImGui::BeginDisabled(!m_cheatMode);
            ImGui::TextUnformatted("Difficulty:");
            ImGui::SameLine();
            for (int d = 0; d < 3; ++d) {
                if (d > 0) ImGui::SameLine();
                if (ImGui::RadioButton(kDiffNames[d], m_charWpDiff == d)) {
                    m_charWpDiff = d;
                }
            }
            if (m_charWpDiff == snap.currentDifficulty) {
                ImGui::SameLine();
                ImGui::TextDisabled("(current)");
            }
            uint64_t& wpMask = m_charWaypoints[static_cast<std::size_t>(m_charWpDiff)];
            ImGui::SameLine(0.0f, 16.0f);
            if (ImGui::SmallButton("Select All")) {
                wpMask = (1ULL << 39) - 1ULL;
                CorruptionHook::QueueApplyWaypoints(m_charWpDiff, wpMask);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear All")) {
                wpMask = 0;
                CorruptionHook::QueueApplyWaypoints(m_charWpDiff, wpMask);
            }
            if (!m_cheatMode) {
                ImGui::SameLine();
                ImGui::TextDisabled("(Cheat mode only)");
            }
            ImGui::Spacing();

            static const char* kWpNames[39] = {
                // Act 1 (0..8)
                "Rogue Encamp.", "Cold Plains", "Stony Field", "Dark Wood", "Black Marsh",
                "Outer Cloister", "Jail Lvl 1", "Inner Cloister", "Catacombs Lvl 2",
                // Act 2 (9..17)
                "Lut Gholein", "Sewers Lvl 2", "Dry Hills", "Halls of Dead 2",
                "Far Oasis", "Lost City", "Palace Cellar 1", "Arcane Sanct.", "Canyon of Magi",
                // Act 3 (18..26)
                "Kurast Docks", "Spider Forest", "Great Marsh", "Flayer Jungle", "Lower Kurast",
                "Kurast Bazaar", "Upper Kurast", "Travincal", "Durance Lvl 2",
                // Act 4 (27..29)
                "Pandemonium", "City of Damned", "River of Flame",
                // Act 5 (30..38)
                "Harrogath", "Frigid Highl.", "Arreat Plateau", "Crystalline P.",
                "Halls of Pain", "Glacial Trail", "Frozen Tundra", "Ancients' Way", "Worldstone 2",
            };
            static constexpr int kWpLevels[39] = {
                // Act 1 (0..8)
                1, 3, 4, 5, 6, 27, 29, 32, 35,
                // Act 2 (9..17)
                40, 48, 42, 57, 43, 44, 52, 74, 46,
                // Act 3 (18..26)
                75, 76, 77, 78, 79, 80, 81, 83, 101,
                // Act 4 (27..29)
                103, 106, 107,
                // Act 5 (30..38)
                109, 111, 112, 113, 123, 115, 117, 118, 129,
            };
            const bool wpPortalsOk = CorruptionHook::IsPortalsSupported();
            struct ActWpRange { const char* title; int start; int count; };
            static const ActWpRange kWpActs[5] = {
                {"Act 1", 0, 9}, {"Act 2", 9, 9}, {"Act 3", 18, 9},
                {"Act 4", 27, 3}, {"Act 5", 30, 9},
            };

            if (ImGui::BeginTable("WaypointsGrid5Col", 5, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextRow();
                for (int a = 0; a < 5; ++a) {
                    ImGui::TableSetColumnIndex(a);
                    ImGui::PushID(a + 100);
                    ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "%s", kWpActs[a].title);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("All")) {
                        for (int i = 0; i < kWpActs[a].count; ++i) {
                            wpMask |= (1ULL << (kWpActs[a].start + i));
                        }
                        CorruptionHook::QueueApplyWaypoints(m_charWpDiff, wpMask);
                    }
                    for (int i = 0; i < kWpActs[a].count; ++i) {
                        const int bit = kWpActs[a].start + i;
                        ImGui::PushID(bit);
                        ImGui::BeginDisabled(!wpPortalsOk);
                        if (ImGui::SmallButton("TP")) {
                            CorruptionHook::QueueTeleportToTown(kWpLevels[bit], kWpNames[bit]);
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        bool checked = ((wpMask >> bit) & 1ULL) != 0ULL;
                        if (ImGui::Checkbox(kWpNames[bit], &checked)) {
                            if (checked) wpMask |= (1ULL << bit);
                            else wpMask &= ~(1ULL << bit);
                            CorruptionHook::QueueApplyWaypoints(m_charWpDiff, wpMask);
                        }
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }

            ImGui::EndDisabled();
        }
    }
    ImGui::EndChild();

    ImGui::Separator();
    const std::string lastCharMsg = CorruptionHook::GetLastCharacterResult();
    if (!lastCharMsg.empty()) {
        const bool isErr = CorruptionHook::IsLastCharacterError();
        ImGui::TextColored(
            isErr ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f) : ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
            "%s", lastCharMsg.c_str());
    }
}

void Overlay::RenderPortalsTab() {
    const CorruptionHook::CharacterSnapshot snap = CorruptionHook::GetCharacterSnapshot();
    const bool portalsOk = CorruptionHook::IsPortalsSupported();
    const bool uberOk = CorruptionHook::IsUberPortalsSupported();
    const bool spawnOk = CorruptionHook::IsSpawnBossSupported();
    if (!snap.inGame) {
        ImGui::Spacing();
        ImGui::TextDisabled("Enter a single-player game to use portals, town teleports, or boss spawning.");
        return;
    }

    if (!portalsOk) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
            "Portal/teleport functions unavailable for this D2Game.dll version.");
    }

    // Top bar: Teleport Home
    ImGui::BeginDisabled(!portalsOk);
    ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Teleport Home");
    struct TownDef { int levelId; const char* label; };
    static constexpr TownDef kTowns[5] = {
        {1, "Act 1 Town"}, {40, "Act 2 Town"}, {75, "Act 3 Town"}, {103, "Act 4 Town"}, {109, "Act 5 Town"},
    };
    if (ImGui::BeginTable("TeleportHomeGrid", 5, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        for (int i = 0; i < 5; ++i) {
            ImGui::TableSetColumnIndex(i);
            if (ImGui::Button(kTowns[i].label, ImVec2(-1.0f, 38.0f))) {
                CorruptionHook::QueueTeleportToTown(kTowns[i].levelId, kTowns[i].label);
            }
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const float bottomReserve = 30.0f;
    const float bodyHeight = ImGui::GetContentRegionAvail().y - bottomReserve;

    struct PortalDef { int levelId; const char* label; };
    struct BossDef { int monsterId; const char* label; };

    struct UberPortalDef { int levelId; const char* label; bool tiered; };
    static constexpr UberPortalDef kUberPortals[] = {
        {185, "Uber Tristram", false},
        {168, "Uber Ancients", false},
        {137, "Diablo Clone", true},
        {161, "Rathma", true},
        {188, "Lucion", true},
    };
    static constexpr PortalDef kUberDirectTeleports[] = {
        {189, "Lucion Desecration Altar (skip boss)"},
    };
    static constexpr PortalDef kActBossPortals[] = {
        {37, "Andariel"},
        {73, "Duriel"},
        {102, "Mephisto"},
        {108, "Diablo"},
        {132, "Baal"},
    };
    static constexpr BossDef kBossSpawns[] = {
        {156, "Andariel"}, {211, "Duriel"}, {242, "Mephisto"}, {243, "Diablo"}, {545, "Baal"},
    };
    struct AreaPortalDef { int levelId; const char* label; int preTownLevelId; };
    static constexpr AreaPortalDef kSubAreaPortals[] = {
        {39, "Cow Level", 1},
        {38, "Tristram", 1},
        {125, "Abaddon", 109},
        {126, "Pit of Acheron", 109},
        {127, "Infernal Pit", 109},
    };

    if (ImGui::BeginChild("PortalsTabBody", ImVec2(0.0f, bodyHeight > 120.0f ? bodyHeight : 120.0f), false)) {
        if (ImGui::BeginTable("PortalsMainGrid", 3, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();

            // Column 0: Uber Bosses
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Uber Bosses");
            if (!uberOk) {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                    "PD2 Uber portal functions unavailable.");
            }
            ImGui::BeginDisabled(!uberOk);
            for (const auto& p : kUberPortals) {
                if (!p.tiered) {
                    if (ImGui::Button(p.label, ImVec2(-1.0f, 0.0f))) {
                        CorruptionHook::QueueOpenUberPortal(p.levelId, m_uberTier, p.label);
                    }
                }
            }
            ImGui::Spacing();
            ImGui::TextUnformatted("Tier:");
            ImGui::SameLine();
            ImGui::RadioButton("T0", &m_uberTier, 0);
            ImGui::SameLine();
            ImGui::RadioButton("T1", &m_uberTier, 1);
            ImGui::SameLine();
            ImGui::RadioButton("T2", &m_uberTier, 2);
            for (const auto& p : kUberPortals) {
                if (p.tiered) {
                    if (ImGui::Button(p.label, ImVec2(-1.0f, 0.0f))) {
                        std::string label = std::string(p.label) + " (T" + std::to_string(m_uberTier) + ")";
                        CorruptionHook::QueueOpenUberPortal(p.levelId, m_uberTier, label);
                    }
                }
            }
            ImGui::EndDisabled();
            ImGui::Spacing();
            ImGui::BeginDisabled(!portalsOk);
            for (const auto& p : kUberDirectTeleports) {
                if (ImGui::Button(p.label, ImVec2(-1.0f, 0.0f))) {
                    CorruptionHook::QueueTeleportToTown(p.levelId, p.label, 109);
                }
            }
            ImGui::EndDisabled();

            // Column 1: Act Bosses + Spawn Boss
            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Act Bosses");
            ImGui::BeginDisabled(!portalsOk);
            for (const auto& p : kActBossPortals) {
                if (ImGui::Button(p.label, ImVec2(-1.0f, 0.0f))) {
                    CorruptionHook::QueueTeleportToTown(p.levelId, p.label);
                }
            }
            ImGui::EndDisabled();
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Spawn Boss (Near Player)");
            if (snap.inTown) {
                ImGui::TextDisabled("Leave town to spawn bosses");
            }
            ImGui::BeginDisabled(!spawnOk || snap.inTown);
            if (ImGui::BeginTable("SpawnBossGrid", 2, ImGuiTableFlags_SizingStretchSame)) {
                for (std::size_t i = 0; i < sizeof(kBossSpawns) / sizeof(kBossSpawns[0]); ++i) {
                    if (i % 2 == 0) ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(static_cast<int>(i % 2));
                    if (ImGui::Button(kBossSpawns[i].label, ImVec2(-1.0f, 0.0f))) {
                        CorruptionHook::QueueSpawnBoss(kBossSpawns[i].monsterId, kBossSpawns[i].label);
                    }
                }
                ImGui::EndTable();
            }
            ImGui::EndDisabled();

            // Column 2: Areas
            ImGui::TableSetColumnIndex(2);
            ImGui::TextColored(ImVec4(0.88f, 0.76f, 0.48f, 1.0f), "Areas");
            ImGui::BeginDisabled(!portalsOk);
            for (const auto& p : kSubAreaPortals) {
                if (ImGui::Button(p.label, ImVec2(-1.0f, 0.0f))) {
                    CorruptionHook::QueueTeleportToTown(p.levelId, p.label, p.preTownLevelId);
                }
            }
            ImGui::EndDisabled();

            ImGui::EndTable();
        }
    }
    ImGui::EndChild();

    ImGui::Separator();
    const std::string lastPortalMsg = CorruptionHook::GetLastPortalResult();
    if (!lastPortalMsg.empty()) {
        const bool isErr = CorruptionHook::IsLastPortalError();
        ImGui::TextColored(
            isErr ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f) : ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
            "%s", lastPortalMsg.c_str());
    }
}

} // namespace pd2dev
