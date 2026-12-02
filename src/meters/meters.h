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

// Worker thread, once, after PanelStart. Logs what the meters will do this session. `panelOn` is
// false when [panel] mode=off: the meters draw through the panel's frame, so they stay off then.
void MetersStart(const MeterSettings& settings, bool panelOn);

// Any thread: true once MetersStart found the meters switched on and able to run.
bool MetersRunning();

// The hotkeys (the meter window's thread; [meters] hotkeys): the next skin in the skins folder, and hide or show one group of the skin: 'G' the G meter,
// 'B' the boost gauge, 'T' the tyres, 'P' the power and torque. Each logs what it did; the skin that cannot be loaded stays as it was.
void MetersSwitchSkin();
void MetersToggleGroup(char letter);
