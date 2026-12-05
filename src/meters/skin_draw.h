#pragma once

// Drawing a loaded skin: the one place in src/meters that knows Direct3D and Dear ImGui. It is an
// OverlayClient (src/music/panel/overlay.h): the panel's ImGui frame calls it, behind the panel's own
// windows, on the game's frame thread. Nothing of the skin is clickable (it only uses the background
// draw list), so a click on it goes to the game.
//
// Threads: the worker hands over settings, the reading source and a loaded skin before the frame
// hook exists (and a new skin later through a one-slot mailbox); everything else runs on the frame
// thread. The pictures are uploaded to the GPU there, once per skin and per Direct3D device.
//
// Every frame: no allocation, no file, no waiting. The only work is a few ImGui quads per element.

#include "skin.h"
#include "telemetry.h"
#include "../core/settings.h"

struct ID3D11Device;

namespace meters {

// Worker, before the frame hook: what the drawing follows. `channel` carries the game's own numbers
// (read from the screen; null until that exists). `fixedDemoSeconds` >= 0 freezes the demo drive at
// that moment (test host only); negative = the real clock.
void DrawConfigure(const MeterSettings& settings, const Channel* channel, double fixedDemoSeconds);
// Worker, test host only, before the frame hook: hold the demo drive's rpm at this fraction of the rev limit (the drive itself never
// reaches the red zone). Negative = the drive's own.
void DrawSetDemoRpm(float fraction);
// Test host only: the demo car has a second turbo, out (0) or in (1); negative = one turbo (the default).
void DrawSetDemoTwin(int state);

// Worker, any time: hands over a loaded skin (the drawing owns it from here and deletes it when it
// is replaced). A skin not yet taken by the frame thread is deleted by this call.
void DrawSetSkin(LoadedSkin* skin);

// The groups of the skin the player hid with the hotkeys: the reading's valid bits (kHasG, kHasBoost, kHasTyres, kHasPower). An element that requires
// one of them is not drawn. Called on the thread that draws (the meter window's), so a plain variable.
// Any thread: how many reads so far found the reading thread in the middle of a write (the last reading was shown instead).
unsigned long long DrawBusyReads();
uint32_t DrawHiddenGroups();
void DrawSetHiddenGroups(uint32_t bits);

// Window mode (src/meters/window): the skin is drawn at the top-left of a window of its own, by that window's thread with its own Dear ImGui
// context, instead of through the panel's frame. Worker, before the thread starts.
void DrawSetWindowMode(bool on);
// The window's thread, each frame: takes a skin the worker handed over and says how big the skin is on screen (its design size times the scale,
// rounded up). False when there is no skin yet or the meters are off.
bool DrawWindowPrepare(int* width, int* height);

// The OverlayClient functions (frame thread).
void DrawDeviceChanged(ID3D11Device* device);
bool DrawWantsFrame(unsigned long long nowMs);
void DrawFrame(float displayWidth, float displayHeight);

}  // namespace meters
