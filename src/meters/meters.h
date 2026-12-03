#pragma once

// The meters mod: custom speedometer and tachometer skins drawn over the game (docs/agent-notes/
// meters-research.md, plan of 2026-11-25). A second mod in the same version.dll next to the music
// player; it shares src/core (log, settings, the frame hook) and, for drawing, the panel's Dear
// ImGui frame (src/music/panel/overlay.h).
//
// The numbers come from the game's memory (src/meters/gamemem): the player's car, read only. That is
// the owner's decision of 2026-11-27; the README's "no game memory" promise is the music player's.
// Or from a made-up drive when [meters] demo=1.

#include "../core/settings.h"

#include <windows.h>

// Worker thread, once, after PanelStart. Logs what the meters will do this session. `panelOn` is
// false when [panel] mode=off: the meters draw through the panel's frame, so they stay off then.
// In the hud build `panelOn` says whether the meters' own frame drawer started (display=frame);
// when it did not, the meters use their window.
void MetersStart(const MeterSettings& settings, bool panelOn);

// Any thread: true once MetersStart found the meters switched on and able to run.
bool MetersRunning();

// The hotkeys (the meter window's thread; [meters] hotkeys): the next skin in the skins folder, and hide or show one group of the skin: 'G' the G meter,
// 'B' the boost gauge, 'T' the tyres, 'P' the power and torque. Each logs what it did; the skin that cannot be loaded stays as it was.
void MetersSwitchSkin();
void MetersToggleGroup(char letter);

// One look at the hotkeys (Ctrl+Shift with S, G, B, T or P, no Alt) while `game` is the foreground window: a key newly held
// switches the skin or toggles its group. `keyWasDown` (5 entries, the caller's) remembers what was held, so a held key acts once.
// Asks Windows with GetAsyncKeyState only: no keyboard hook. Never on the frame thread (switching a skin reads files): the meter
// window's thread, or the hud worker with display=frame.
void MetersPollHotkeys(HWND game, bool keyWasDown[5]);
