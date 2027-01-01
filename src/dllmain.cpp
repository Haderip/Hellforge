#include "config/AddressConfig.h"
#include "config/CorruptionConfig.h"
#include "config/ItemCreatorConfig.h"
#include "config/ItemSpawnerConfig.h"
#include "config/CharacterConfig.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "overlay/Overlay.h"
#include "overlay/RenderHook.h"
#include "hooks/CorruptionHook.h"
#include "hooks/OnlineBlockHook.h"

#include <Windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>

static_assert(sizeof(void*) == 4, "Hellforge must be built for Win32 (x86).");

namespace {

HMODULE g_module = nullptr;
HANDLE g_workerThread = nullptr;
std::atomic<bool> g_running{false};
std::atomic<bool> g_processTerminating{false};

std::string FormatPtrHex(std::uintptr_t value) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << value;
    return oss.str();
}

void ProbePd2Modules() {
    static constexpr std::array<const char*, 8> kModules = {
        "Game.exe",
        "D2Client.dll",
        "D2Common.dll",
        "D2Game.dll",
        "ProjectDiablo.dll",
        "glide3x.dll",
        "BH.dll",
        "SGD2FreeRes.dll",
    };

    auto& log = pd2dev::Logger::Instance();
    for (const char* name : kModules) {
        const HMODULE mod = ::GetModuleHandleA(name);
        if (mod != nullptr) {
            log.Info(std::string("Module loaded: ") + name + " @ " + FormatPtrHex(reinterpret_cast<std::uintptr_t>(mod)));
        } else {
            log.Info(std::string("Module not loaded: ") + name);
        }
    }
}

DWORD WINAPI WorkerThreadMain(LPVOID /*param*/) {
    auto& log = pd2dev::Logger::Instance();

    const std::filesystem::path dllPath = pd2dev::paths::GetModulePath(g_module);
    const std::filesystem::path dllDir = pd2dev::paths::GetModuleDirectory(g_module);
    const std::filesystem::path hostExe = pd2dev::paths::GetHostExecutablePath();
    const std::filesystem::path logPath = dllDir / "Hellforge.log";

    log.Init(logPath);

    {
        std::ostringstream banner;
        banner << "=== Hellforge v1.2.1 started | Arch: Win32/x86"
               << " | ptr=" << sizeof(void*) << "B"
               << " | PID=" << ::GetCurrentProcessId()
               << " ===";
        log.Info(banner.str());
    }
    log.Info("Host EXE: " + hostExe.string());
    log.Info("DLL Path: " + dllPath.string());
    log.Info("Log Path: " + logPath.string());

    ProbePd2Modules();

    const std::filesystem::path configDir = dllDir / "config";
    const std::filesystem::path addressConfigPath = configDir / "addresses.json";
    const std::filesystem::path corruptionConfigPath = configDir / "corruption_pools.json";
    const std::filesystem::path itemCreatorConfigPath = configDir / "item_creator.json";
    const std::filesystem::path itemSpawnerConfigPath = configDir / "item_spawner.json";
    const std::filesystem::path characterConfigPath = configDir / "character_data.json";

    const pd2dev::AddressLoadResult addressResult = pd2dev::LoadAddressConfig(addressConfigPath);
    if (addressResult.ok) {
        std::ostringstream oss;
        oss << "Loaded address config: season='" << addressResult.data.pd2Season
            << "', schema=v" << addressResult.data.schemaVersion
            << ", targets=" << addressResult.data.targets.size()
            << ", verified=" << addressResult.data.verifiedCount << ".";
        log.Info(oss.str());
        if (addressResult.data.verifiedCount == 0) {
            log.Warn("All address config entries are unverified placeholders. No game-logic hooks or memory writes are enabled.");
        }
    } else {
        log.Error("Address config load failed: " + addressResult.error);
    }

    const pd2dev::CorruptionLoadResult corruptionResult = pd2dev::LoadCorruptionConfig(corruptionConfigPath);
    if (corruptionResult.ok) {
        std::ostringstream oss;
        oss << "Loaded corruption config: season='" << corruptionResult.data.pd2Season
            << "', schema=v" << corruptionResult.data.schemaVersion
            << ", pools=" << corruptionResult.data.pools.size()
            << ", total_outcomes=" << corruptionResult.data.totalOutcomes << ".";
        log.Info(oss.str());
        for (const auto& pool : corruptionResult.data.pools) {
            std::ostringstream poolOss;
            poolOss << "  Pool '" << pool.id << "' (" << pool.displayName << "): "
                    << pool.outcomes.size() << " outcomes.";
            log.Info(poolOss.str());
        }
    } else {
        log.Error("Corruption config load failed: " + corruptionResult.error);
    }

    const pd2dev::ItemCreatorLoadResult itemCreatorResult = pd2dev::LoadItemCreatorConfig(itemCreatorConfigPath);
    if (itemCreatorResult.ok) {
        std::ostringstream oss;
        oss << "Loaded item creator config: categories=" << itemCreatorResult.data.categories.size()
            << ", base_items=" << itemCreatorResult.data.totalBaseItems
            << ", craft_recipes=" << itemCreatorResult.data.craftRecipes.size()
            << ", prefixes=" << itemCreatorResult.data.prefixes.size()
            << ", suffixes=" << itemCreatorResult.data.suffixes.size() << ".";
        log.Info(oss.str());
    } else {
        log.Error("Item creator config load failed: " + itemCreatorResult.error);
    }

    const pd2dev::ItemSpawnerLoadResult itemSpawnerResult = pd2dev::LoadItemSpawnerConfig(itemSpawnerConfigPath);
    if (itemSpawnerResult.ok) {
        std::ostringstream oss;
        oss << "Loaded item spawner config: gems=" << itemSpawnerResult.data.gemsInfusions.size()
            << ", runes=" << itemSpawnerResult.data.runes.size()
            << ", misc=" << itemSpawnerResult.data.misc.size()
            << ", maps=" << itemSpawnerResult.data.maps.size()
            << ", uber=" << itemSpawnerResult.data.uberMats.size()
            << ", uniques=" << itemSpawnerResult.data.uniques.size()
            << ", sets=" << itemSpawnerResult.data.sets.size() << ".";
        log.Info(oss.str());
    } else {
        log.Error("Item spawner config load failed: " + itemSpawnerResult.error);
    }

    const pd2dev::CharacterLoadResult characterResult = pd2dev::LoadCharacterConfig(characterConfigPath);
    if (characterResult.ok) {
        std::ostringstream oss;
        oss << "Loaded character config: classes=" << characterResult.data.classes.size()
            << ", exp_levels=" << characterResult.data.experienceTable.size() << ".";
        log.Info(oss.str());
    } else {
        log.Error("Character config load failed: " + characterResult.error);
    }

    pd2dev::Overlay overlay;
    overlay.Configure(corruptionConfigPath, corruptionResult);
    overlay.ConfigureItemCreator(itemCreatorConfigPath, itemCreatorResult);
    overlay.ConfigureItemSpawner(itemSpawnerResult);
    overlay.ConfigureCharacter(characterResult);

    if (pd2dev::OnlineBlockHook::Install()) {
        log.Info("Online block hook active (PD2 ONLINE button disabled).");
    } else {
        log.Warn("Online block hook installation incomplete. Check earlier log lines.");
    }

    if (pd2dev::CorruptionHook::Install()) {
        log.Info("Game tick hook active (armed cursor corruption + item roller).");
    } else {
        log.Error("Game tick hook installation failed. In-game actions will be disabled.");
    }

    if (pd2dev::RenderHook::Install(&overlay)) {
        log.Info("Render hook active. Press INSERT in-game to toggle Hellforge.");
    } else {
        log.Error("Render hook installation failed. Check earlier log lines for details.");
    }

    while (g_running.load(std::memory_order_acquire)) {
        ::Sleep(100);
    }

    const bool terminating = g_processTerminating.load(std::memory_order_acquire);
    pd2dev::OnlineBlockHook::Uninstall(terminating);
    pd2dev::CorruptionHook::Uninstall(terminating);
    pd2dev::RenderHook::Uninstall(terminating);
    log.Info("Hellforge worker thread exiting cleanly.");
    log.Shutdown();
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpvReserved) {
    switch (ul_reason_for_call) {
        case DLL_PROCESS_ATTACH: {
            ::DisableThreadLibraryCalls(hModule);
            g_module = hModule;
            g_processTerminating.store(false, std::memory_order_release);
            g_running.store(true, std::memory_order_release);
            g_workerThread = ::CreateThread(nullptr, 0, &WorkerThreadMain, nullptr, 0, nullptr);
            if (!g_workerThread) {
                g_running.store(false, std::memory_order_release);
                return FALSE;
            }
            break;
        }
        case DLL_PROCESS_DETACH: {
            g_processTerminating.store(lpvReserved != nullptr, std::memory_order_release);
            g_running.store(false, std::memory_order_release);
            if (g_workerThread) {
                if (lpvReserved == nullptr) {
                    // Explicit FreeLibrary: wait briefly for clean shutdown.
                    ::WaitForSingleObject(g_workerThread, 2000);
                }
                ::CloseHandle(g_workerThread);
                g_workerThread = nullptr;
            }
            break;
        }
        default:
            break;
    }
    return TRUE;
}
