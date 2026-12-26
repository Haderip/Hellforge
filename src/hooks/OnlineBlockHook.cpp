#include "hooks/OnlineBlockHook.h"
#include "core/Logger.h"

#include <Windows.h>
#include <MinHook.h>

#include <cstdint>

namespace pd2dev::OnlineBlockHook {

namespace {

// Verified D2Win.dll ordinal (PD2 Season 14)
constexpr int32_t kOrdCreateControlFromDef = 10098;
constexpr uint32_t kControlTypeButton = 6;
constexpr uint32_t kStringIdBattleNet = 0x13F3u; // 5107 = PD2 ONLINE / Battle.net
constexpr uint32_t kStateEnabledBit = 0x01u;     // gdwBitMasks[0] (0x04 = gdwBitMasks[2] = visible)

// Verified D2Launch.dll constants (PD2 Season 14)
constexpr uint32_t kExpectedD2LaunchTimestamp = 0x4B95C258u;
constexpr std::uintptr_t kRvaOnClickBNet = 0x19980u;
constexpr std::uintptr_t kRvaMainMenuControlCount = 0x25E30u;
constexpr std::uintptr_t kRvaMainMenuControls = 0x252B8u;
constexpr int32_t kMaxMainMenuControls = 64;

using CreateControlFromDefFn = void*(__stdcall*)(const void* pDef);
using OnClickBNetFn = BOOL(__stdcall*)(void* pControl);

CreateControlFromDefFn g_origCreateControlFromDef = nullptr;
OnClickBNetFn g_origOnClickBNet = nullptr;
void* g_targetCreateControlFromDef = nullptr;
void* g_targetOnClickBNet = nullptr;
bool g_d2LaunchVerified = false;

bool VerifyPeTimestamp(HMODULE mod, uint32_t expectedTimestamp) {
    if (!mod) {
        return false;
    }
    const auto* base = reinterpret_cast<const uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    return nt->FileHeader.TimeDateStamp == expectedTimestamp;
}

void DisableButtonState(void* pControl) {
    auto* state = reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(pControl) + 0x08);
    *state &= ~kStateEnabledBit;
}

void* __stdcall HookedCreateControlFromDef(const void* pDef) {
    void* pControl = g_origCreateControlFromDef ? g_origCreateControlFromDef(pDef) : nullptr;
    if (pDef != nullptr && pControl != nullptr) {
        const auto* defBytes = static_cast<const uint8_t*>(pDef);
        const uint32_t dwType = *reinterpret_cast<const uint32_t*>(defBytes + 0x00);
        const uint32_t nStringId = *reinterpret_cast<const uint32_t*>(defBytes + 0x18);
        if (dwType == kControlTypeButton && nStringId == kStringIdBattleNet) {
            DisableButtonState(pControl);
            Logger::Instance().Info("Disabled PD2 ONLINE title-screen button.");
        }
    }
    return pControl;
}

BOOL __stdcall HookedOnClickBNet(void* /*pControl*/) {
    Logger::Instance().Warn("Blocked PD2 ONLINE click while Hellforge is loaded.");
    return TRUE;
}

int SweepExistingMainMenuButtons(std::uintptr_t d2LaunchBase) {
    int disabledCount = 0;
    __try {
        const int32_t count = *reinterpret_cast<const int32_t*>(d2LaunchBase + kRvaMainMenuControlCount);
        if (count <= 0 || count > kMaxMainMenuControls) {
            return 0;
        }
        void* const* controls = reinterpret_cast<void* const*>(d2LaunchBase + kRvaMainMenuControls);
        const std::uintptr_t onClickBNetAddr = d2LaunchBase + kRvaOnClickBNet;
        for (int32_t i = 0; i < count; ++i) {
            void* pControl = controls[i];
            if (!pControl) {
                continue;
            }
            const auto* bytes = static_cast<const uint8_t*>(pControl);
            const uint32_t dwType = *reinterpret_cast<const uint32_t*>(bytes + 0x00);
            const std::uintptr_t pfOnClick = *reinterpret_cast<const std::uintptr_t*>(bytes + 0x34);
            if (dwType == kControlTypeButton && pfOnClick == onClickBNetAddr) {
                DisableButtonState(pControl);
                ++disabledCount;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return disabledCount;
}

} // namespace

bool Install() {
    auto& log = Logger::Instance();

    const MH_STATUS initStatus = MH_Initialize();
    if (initStatus != MH_OK && initStatus != MH_ERROR_ALREADY_INITIALIZED) {
        log.Error("OnlineBlockHook: MH_Initialize failed.");
        return false;
    }

    bool anyInstalled = false;

    // Layer 1: D2Win.dll#10098 (CreateControlFromDef)
    HMODULE hD2Win = ::GetModuleHandleA("D2Win.dll");
    if (hD2Win) {
        void* target = reinterpret_cast<void*>(
            ::GetProcAddress(hD2Win, MAKEINTRESOURCEA(kOrdCreateControlFromDef)));
        if (target) {
            if (MH_CreateHook(
                    target,
                    reinterpret_cast<void*>(&HookedCreateControlFromDef),
                    reinterpret_cast<void**>(&g_origCreateControlFromDef)) == MH_OK &&
                MH_EnableHook(target) == MH_OK) {
                g_targetCreateControlFromDef = target;
                anyInstalled = true;
                log.Info("OnlineBlockHook: Hooked D2Win#10098 (CreateControlFromDef).");
            } else {
                log.Warn("OnlineBlockHook: Failed to hook D2Win#10098.");
            }
        } else {
            log.Warn("OnlineBlockHook: Could not resolve D2Win#10098.");
        }
    } else {
        log.Warn("OnlineBlockHook: D2Win.dll is not loaded.");
    }

    // Layer 2: D2Launch.dll+0x19980 (OnClickBNet) + existing button sweep
    HMODULE hD2Launch = ::GetModuleHandleA("D2Launch.dll");
    if (hD2Launch) {
        g_d2LaunchVerified = VerifyPeTimestamp(hD2Launch, kExpectedD2LaunchTimestamp);
        if (g_d2LaunchVerified) {
            const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(hD2Launch);
            void* target = reinterpret_cast<void*>(base + kRvaOnClickBNet);
            if (MH_CreateHook(
                    target,
                    reinterpret_cast<void*>(&HookedOnClickBNet),
                    reinterpret_cast<void**>(&g_origOnClickBNet)) == MH_OK &&
                MH_EnableHook(target) == MH_OK) {
                g_targetOnClickBNet = target;
                anyInstalled = true;
                log.Info("OnlineBlockHook: Hooked D2Launch+0x19980 (OnClickBNet).");
            } else {
                log.Warn("OnlineBlockHook: Failed to hook D2Launch+0x19980.");
            }

            const int swept = SweepExistingMainMenuButtons(base);
            if (swept > 0) {
                log.Info("Disabled PD2 ONLINE title-screen button.");
            } else if (swept < 0) {
                log.Warn("OnlineBlockHook: Exception while sweeping existing main menu controls.");
            }
        } else {
            log.Warn("OnlineBlockHook: D2Launch.dll timestamp mismatch; skipping click hook and button sweep.");
        }
    } else {
        log.Warn("OnlineBlockHook: D2Launch.dll is not loaded.");
    }

    return anyInstalled;
}

void Uninstall(bool processTerminating) {
    if (!processTerminating) {
        if (g_targetCreateControlFromDef) {
            MH_DisableHook(g_targetCreateControlFromDef);
            MH_RemoveHook(g_targetCreateControlFromDef);
        }
        if (g_targetOnClickBNet) {
            MH_DisableHook(g_targetOnClickBNet);
            MH_RemoveHook(g_targetOnClickBNet);
        }
    }
    g_targetCreateControlFromDef = nullptr;
    g_targetOnClickBNet = nullptr;
    g_origCreateControlFromDef = nullptr;
    g_origOnClickBNet = nullptr;
    g_d2LaunchVerified = false;
}

} // namespace pd2dev::OnlineBlockHook
