#include "overlay/RenderHook.h"
#include "core/Logger.h"
#include "overlay/Overlay.h"

#include <Windows.h>
#include <MinHook.h>

#include <atomic>
#include <cstdint>
#include <iomanip>
#include <sstream>

namespace pd2dev::RenderHook {

namespace {

using WglSwapBuffersFn = BOOL(WINAPI*)(HDC hdc);

Overlay* g_overlay = nullptr;
WglSwapBuffersFn g_origWglSwapBuffers = nullptr;
void* g_swapBuffersTarget = nullptr;

HWND g_hwnd = nullptr;
WNDPROC g_origWndProc = nullptr;
std::atomic<bool> g_installed{false};
std::atomic<bool> g_shuttingDown{false};

std::string FormatPtrHex(std::uintptr_t value) {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << value;
    return oss.str();
}

LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (!g_shuttingDown.load(std::memory_order_acquire) && g_overlay) {
        if (g_overlay->OnWndProc(hwnd, msg, wParam, lParam)) {
            return (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYUP || msg == WM_CHAR)
                ? 0
                : 1;
        }
    }

    if (g_origWndProc) {
        return ::CallWindowProcA(g_origWndProc, hwnd, msg, wParam, lParam);
    }
    return ::DefWindowProcA(hwnd, msg, wParam, lParam);
}

void EnsureWndProcSubclassed(HWND hwnd) {
    if (!hwnd || hwnd == g_hwnd) {
        return;
    }

    // If we were previously attached to a different window, restore it first.
    if (g_hwnd && g_origWndProc && ::IsWindow(g_hwnd)) {
        ::SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_origWndProc));
        g_origWndProc = nullptr;
        g_hwnd = nullptr;
    }

    const LONG_PTR prev = ::SetWindowLongPtrA(
        hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HookedWndProc));
    if (prev != 0) {
        g_origWndProc = reinterpret_cast<WNDPROC>(prev);
        g_hwnd = hwnd;
        Logger::Instance().Info(
            "WndProc subclassed on HWND=" + FormatPtrHex(reinterpret_cast<std::uintptr_t>(hwnd)) +
            " (orig=" + FormatPtrHex(static_cast<std::uintptr_t>(prev)) + ").");
    } else {
        Logger::Instance().Error(
            "SetWindowLongPtrA(GWLP_WNDPROC) failed on HWND=" +
            FormatPtrHex(reinterpret_cast<std::uintptr_t>(hwnd)) + ".");
    }
}

BOOL WINAPI HookedWglSwapBuffers(HDC hdc) {
    if (!g_shuttingDown.load(std::memory_order_acquire) && g_overlay && hdc) {
        const HWND hwnd = ::WindowFromDC(hdc);
        if (hwnd) {
            EnsureWndProcSubclassed(hwnd);
        }
        g_overlay->OnSwapBuffers(hdc);
    }

    return g_origWglSwapBuffers ? g_origWglSwapBuffers(hdc) : FALSE;
}

} // namespace

bool Install(Overlay* overlay) {
    if (g_installed.load(std::memory_order_acquire)) {
        return true;
    }
    if (!overlay) {
        Logger::Instance().Error("RenderHook::Install called with null overlay.");
        return false;
    }

    g_overlay = overlay;
    g_shuttingDown.store(false, std::memory_order_release);

    HMODULE opengl32 = nullptr;
    constexpr int kMaxAttempts = 100; // 100 * 50ms = 5 seconds
    for (int i = 0; i < kMaxAttempts; ++i) {
        opengl32 = ::GetModuleHandleA("opengl32.dll");
        if (opengl32) {
            break;
        }
        ::Sleep(50);
    }

    if (!opengl32) {
        Logger::Instance().Error("Timed out waiting for opengl32.dll to load. D2GL OpenGL hook not installed.");
        return false;
    }

    FARPROC proc = ::GetProcAddress(opengl32, "wglSwapBuffers");
    if (!proc) {
        Logger::Instance().Error("GetProcAddress(opengl32.dll, \"wglSwapBuffers\") failed.");
        return false;
    }
    g_swapBuffersTarget = reinterpret_cast<void*>(proc);

    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        Logger::Instance().Error(
            std::string("MH_Initialize() failed: ") + MH_StatusToString(status));
        return false;
    }

    status = MH_CreateHook(
        g_swapBuffersTarget,
        reinterpret_cast<void*>(&HookedWglSwapBuffers),
        reinterpret_cast<void**>(&g_origWglSwapBuffers));
    if (status != MH_OK) {
        Logger::Instance().Error(
            std::string("MH_CreateHook(wglSwapBuffers) failed: ") + MH_StatusToString(status));
        MH_Uninitialize();
        return false;
    }

    status = MH_EnableHook(g_swapBuffersTarget);
    if (status != MH_OK) {
        Logger::Instance().Error(
            std::string("MH_EnableHook(wglSwapBuffers) failed: ") + MH_StatusToString(status));
        MH_RemoveHook(g_swapBuffersTarget);
        MH_Uninitialize();
        return false;
    }

    g_installed.store(true, std::memory_order_release);

    std::ostringstream oss;
    oss << "Hooked opengl32.dll!wglSwapBuffers @ "
        << FormatPtrHex(reinterpret_cast<std::uintptr_t>(g_swapBuffersTarget))
        << " (trampoline="
        << FormatPtrHex(reinterpret_cast<std::uintptr_t>(g_origWglSwapBuffers))
        << ").";
    Logger::Instance().Info(oss.str());
    return true;
}

void Uninstall(bool processTerminating) {
    g_shuttingDown.store(true, std::memory_order_release);

    if (g_hwnd && g_origWndProc && ::IsWindow(g_hwnd)) {
        ::SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_origWndProc));
        Logger::Instance().Info(
            "Restored original WndProc on HWND=" +
            FormatPtrHex(reinterpret_cast<std::uintptr_t>(g_hwnd)) + ".");
    }
    g_origWndProc = nullptr;
    g_hwnd = nullptr;

    if (!processTerminating && g_installed.load(std::memory_order_acquire)) {
        if (g_swapBuffersTarget) {
            MH_DisableHook(g_swapBuffersTarget);
            MH_RemoveHook(g_swapBuffersTarget);
        }
        MH_Uninitialize();
        if (g_overlay) {
            g_overlay->ShutdownImGuiForContext();
        }
        Logger::Instance().Info("RenderHook uninstalled cleanly.");
    }

    g_installed.store(false, std::memory_order_release);
    g_swapBuffersTarget = nullptr;
    g_origWglSwapBuffers = nullptr;
    g_overlay = nullptr;
}

} // namespace pd2dev::RenderHook
