#pragma once

// The d3d11 probe: a diagnostic for the NVIDIA Smooth Motion blink (docs/agent-notes/present-probe.md, "The d3d11 probe"), off by
// default and switched on only by [debug] d3d11_probe=1, in the hud build with [meters] display=frame, once Smooth Motion is seen and
// the game's frames arrive. Log only: every call goes on to Direct3D unchanged.
//
// Why: the owner's recordings of 2026-12-13 show whole frames without the meters whose picture differs from their neighbours, while
// the mod drew every frame its hook saw. The cure the owner chose (2026-12-13) is to draw into the game's own frame before NVIDIA's
// layer takes it. Where that is cannot be guessed: the probe records how code outside the game's program (NVIDIA's NvPresent64.dll
// above all) uses Direct3D 11: copies (which texture into which), flushes, fence signals and waits, render targets, draws and
// dispatches (with the texture the shader reads first), on which thread and device context, from which call site, and in what
// order around the presents the frame hook sees.
//
// How: eleven entries of Direct3D 11's immediate context function table (Microsoft's code in d3d11.dll, shared by the immediate
// contexts in the process), switched through PatchSlot. Each hook compares its return address with the game program's range (one
// comparison for the game's own calls) and calls on; anything else is recorded with interlocked operations into fixed tables (no
// allocation, no lock, no logging; a fault stops the recording). The worker writes one block every 30 s.

#include <windows.h>

struct IDXGISwapChain;

// Read by the frame hook on every present (one load); set by D3dProbeInstall.
extern volatile LONG g_d3dProbeOn;

// Worker thread. `real`: the swap chain the frame hook is bound to; `maker`: the module that asked for it (CreationWatchMakerOf).
// Logs what it did; false when it could not install (the reason is logged).
bool D3dProbeInstall(IDXGISwapChain* real, HMODULE maker);

// Worker thread, once a second while installed: follows the context to a new function table and watches again any entry d3d11 put
// back (d3d11_probe.cpp, "The context's function table").
void D3dProbeTick();

// Frame thread, right after the frame drawer swapped the game's state back (only while g_d3dProbeOn): SwapDeviceContextState rewrites
// the context's function table (seen in the test host, 2026-12-13), so the entries are watched again at once, without a log line.
void D3dProbeRewatch();

// Frame hook, on each present it sees (only while g_d3dProbeOn): `after` 0 before the frame work, 1 after it, just before calling on,
// 2 when the present came back. Counts the watched entries found put back at 0 and 1; at 1 a marker goes in the list of calls; at 2
// the entries are watched again (DXGI's present rewrites the context's function table: seen in the test host, 2026-12-13).
void D3dProbeNotePresent(int after);

// Worker thread, every 30 s while installed: the counts, the call sites, the textures and the latest calls, as "d3d11 probe" lines.
void D3dProbeReport();
