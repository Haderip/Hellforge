#pragma once

namespace pd2dev::OnlineBlockHook {

// Disables the PD2 ONLINE title-screen button (D2Win#10098 + existing control sweep)
// and hard-blocks its click handler (D2Launch.dll+0x19980) while Hellforge is loaded.
bool Install();

// Disables and removes hooks (does not call MH_Uninitialize; RenderHook owns that).
void Uninstall(bool processTerminating);

} // namespace pd2dev::OnlineBlockHook
