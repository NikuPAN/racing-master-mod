#pragma once
// The meters-only build's way of drawing the skin into the game's own frame (`[meters] display=frame`,
// docs/agent-notes/meters-in-frame-option.md): it stands in for the music panel's overlay, so the frame hook of src/core
// (present_hook.cpp) and the worker call the same functions as in the full build (src/music/panel/overlay.h: PanelOnFrame,
// PanelOnFault, PanelSmoothMotionSeen, PanelGameWindow, OverlayAddClient). There is no panel, no input and no window procedure:
// each frame only draws the clients (the meters) with Dear ImGui's background draw list, through src/core/frame_draw.h.
//
// Built into the hud DLL only (build.ps1). The default display=window never calls any of it: then no hook exists.

// Worker thread, before the frame hook is installed: loads the shader compiler from the Windows folder and resolves the
// delay-loaded functions the frame thread will call. False (with a log line) when the compiler cannot be loaded.
bool MeterFrameStart(bool testHost);
