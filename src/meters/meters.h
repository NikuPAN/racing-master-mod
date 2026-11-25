#pragma once

// The meters mod: custom speedometer and tachometer skins drawn over the game (docs/agent-notes/
// meters-research.md, plan of 2026-11-25). A second mod in the same version.dll next to the music
// player; it shares src/core (log, settings, the frame hook) and, for drawing, the panel's Dear
// ImGui frame (src/music/panel/overlay.h).
//
// The numbers come from the game's own meter on screen, read from the finished frame (never from
// the game's memory or files: the README promises neither). A skin only re-draws what the game
// already shows.
//
// Status: skeleton. Nothing is read or drawn yet.

#include "../core/settings.h"

// Worker thread, once, after PanelStart. Logs what the meters will do this session. `panelOn` is
// false when [panel] mode=off: the meters draw through the panel's frame, so they stay off then.
void MetersStart(const MeterSettings& settings, bool panelOn);

// Any thread: true once MetersStart found the meters switched on and able to run.
bool MetersRunning();
