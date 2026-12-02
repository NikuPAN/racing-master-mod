#pragma once

// The in-game music panel as the core sees it. Dear ImGui drawn from the Present hook:
//
//   worker thread   PanelStart: settings, hotkeys, loads d3dcompiler_47.dll, resolves the
//                   delay-loaded functions the other threads will call, starts the settings writer
//   frame thread    PanelOnFrame, inside GuardedOnFrame's fault guard: first eligible frame
//                   initialises (ImGui context, fonts, shaders, our own pipeline state, window
//                   subclass); every frame runs hotkey commands; while the panel or a notice is
//                   visible it draws inside a swapped device context state, holding nothing that
//                   refers to the back buffer once the frame is done
//   fault handler   PanelOnFault: input handed back to the game, panel off for the session
//
// No header here includes ImGui or the media interfaces, so core files stay free of both.

#include <windows.h>

struct FrameRefs;
struct IDXGISwapChain;
struct UiSettings;

// Worker thread, after the settings are read and before the frame hook is installed. Does
// nothing when [panel] mode=off.
void PanelStart(const UiSettings& settings, bool testHost);

// Frame thread, from OnFrame for the bound swap chain. Everything it acquires from Direct3D goes
// into `refs`, so the fault handler can give it back. True when the panel (or a notice) was drawn
// on this frame (the present probe counts it).
bool PanelOnFrame(IDXGISwapChain* swapChain, UINT presentFlags, FrameRefs& refs);

// Worker thread, once, when NVIDIA Smooth Motion's DLL is in the process. From then on the panel
// takes turns with the game on the device's immediate context: Direct3D's own lock is switched on
// for the device (if it was off) and held while the panel's state is on the context. Reason: with
// Smooth Motion the panel draws on the driver's thread while the game keeps drawing on its own
// (the owner's game run of 2026-11-18), and the context is not safe from two threads at once.
void PanelSmoothMotionSeen();

// ---- other mods drawing through the panel's frame ---------------------------------------------------
//
// The meters (src/meters) draw their skins in the same Dear ImGui frame as the panel, behind its
// windows: one device state swap, one render, one place that knows about Smooth Motion, faults and
// the game's device changing. A client is three plain functions; none may keep a reference to the
// back buffer, and all run on the frame thread inside the fault guard, under the frame rules (no
// waiting, no file work, no logging beyond a one-off line).
//
// Clients are added by the worker thread before the frame hook exists and never removed.
struct ID3D11Device;
struct OverlayClient {
    // The panel's Direct3D device is new, has changed, or is gone (null): create or release what
    // was made on the device. Called on the frame thread, before the frame that uses it.
    void (*deviceChanged)(ID3D11Device* device);
    // True when this present has something of the client's to draw even though the panel is closed.
    // Called every present, so it must be a few loads.
    bool (*wantsFrame)(unsigned long long nowMs);
    // Inside the ImGui frame, after the panel's own widgets were added: draw with ImGui's background
    // draw list (behind the panel's windows, and never clickable). The size is the back buffer's.
    void (*draw)(float displayWidth, float displayHeight);
};
bool OverlayAddClient(const OverlayClient& client);   // false when the table (4 clients) is full

// From the fault handler, after the game's pipeline state was put back, and from PanelOnFrame
// after an ImGui assertion or a fault in the window procedure. Sets atomics only: no ImGui, no
// Direct3D, no allocation.
void PanelOnFault();

// Any thread: the window the panel draws into (the swap chain's output window), or null before
// the panel's first frame. The worker watches it to stop the music when the game closes.
HWND PanelGameWindow();

// Any thread: true once the panel has switched itself off for the session (a fault in the frame
// code, an ImGui assertion, or a fault in the window procedure). From then on nothing in the
// game can reach the music; the worker pauses it.
bool PanelSwitchedOff();
