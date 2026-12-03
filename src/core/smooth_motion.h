#pragma once
// NVIDIA Smooth Motion (the driver's frame generation) works through NvPresent64.dll, which the driver loads into the game.
// With it on, the owner's game run saw 120 presents a second and the panel blinking as a whole: the driver's thread presents
// every frame while the game draws on its own thread (2026-11-18). Whatever draws into the game's frames must then take turns
// with the game (PanelSmoothMotionSeen, src/music/panel/overlay.h, or the meters' frame drawer in the hud build).
//
// Checked once a second from a worker (GetModuleHandleW only: this process, no other) until it is seen. In the test host
// RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL names another DLL to look for. Each worker writes its own log line.

#include <windows.h>

class SmoothMotionCheck {
public:
    // True once, on the call that first sees the DLL; it has then already told the frame drawing (PanelSmoothMotionSeen).
    bool Tick(bool testHost);

private:
    wchar_t name_[64] = L"";
    bool seen_ = false;
};
