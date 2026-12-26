#pragma once

namespace pd2dev {

class Overlay;

namespace RenderHook {

// Waits briefly for opengl32.dll, hooks wglSwapBuffers via MinHook,
// and subclasses the game window WndProc once the first valid HDC arrives.
bool Install(Overlay* overlay);

// Restores WndProc and (unless the process is terminating) removes MinHook hooks.
void Uninstall(bool processTerminating);

} // namespace RenderHook

} // namespace pd2dev
