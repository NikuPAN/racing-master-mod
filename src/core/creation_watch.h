#pragma once

#include <windows.h>

// Watches the making of swap chains from the moment the mod starts, long before the frame hook.
//
// Why: NVIDIA Smooth Motion (the driver's frame generation, NvPresent64.dll) answers the game's
// request for a swap chain with a stand-in of its own and keeps the real one to itself. The game
// then presents to the stand-in on its render thread, and the driver's thread presents the real
// swap chain with real and generated frames. A hook on the real swap chain alone only ever sees
// the driver's presents; the panel drawn there shimmered in the owner's game (2026-11-18). To
// draw in the game's own frame, before the driver's layer, the mod must know the object the game
// was handed, and the only moment that is visible is when it is made.
//
// How: two entries of DXGI's factory function table (IDXGIFactory::CreateSwapChain and
// IDXGIFactory2::CreateSwapChainForHwnd), replaced through PatchSlot like the frame hook's two.
// Each call goes on to the original first; what it hands back is written into a small fixed table
// (no logging and no allocation on the caller's thread). An object whose own function table is
// not in dxgi.dll is another program's layer; that is reported to the frame hook at once.

// Worker thread, at start-up, before the game has made its window. False when DXGI's factory
// could not be reached (the reason is logged); the mod then works as it did without the watch.
bool InstallCreationWatch();

// [debug] swap_chain_buffers=N (3 or 4; 0, the default, changes nothing; the owner's choice of 2026-12-16, present-probe.md, "Three
// buffers"): a flip-model swap chain for a window of at least 320x200 asked for (through either entry) with fewer than N buffers
// is made with N. The test of the guess that NVIDIA Smooth Motion writes its next picture into a buffer still on screen
// (two buffers, presents in pairs 1.7 ms apart), which shows that picture before the meters are drawn on it. Worker, before
// InstallCreationWatch.
void CreationWatchSetBuffers(unsigned count);

// Worker thread: one log line for every swap chain made since the last call.
void CreationWatchLogNew();

// Worker thread: the module whose code asked for `chain` to be made, as the watch saw it (NvPresent64.dll for the real swap
// chain under NVIDIA Smooth Motion), or null when the watch did not see it made.
HMODULE CreationWatchMakerOf(const void* chain);
