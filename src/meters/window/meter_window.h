#pragma once

// The meters' own window (the owner's choice, 2026-11-29, after the skin flickered with NVIDIA Smooth Motion through every way of drawing
// into the game's frames).
//
// The skin is drawn by a thread of its own into a small transparent window that lies above the game's window and lets every click through.
// It has its own Direct3D device and its own Dear ImGui context, never touches the game's swap chain, device or frames, and so cannot be
// disturbed by what NVIDIA's frame generation does to them. The picture is rendered off screen, copied to a bitmap and handed to Windows'
// layered-window composition (UpdateLayeredWindow), so no swap chain is made at all (a driver layer that watches swap chains being made
// never sees one). The window is shown only while the game's window is in front, and hidden while there is nothing to show.
//
// The window works in windowed and borderless windowed modes; in exclusive full screen it would not be seen (frames bypass the desktop's
// composition there), which is what [meters] display=frame is for (the skin drawn through the panel's frame, as before).
//
// Threads: the worker calls MeterWindowStart once, after the skin was handed to the drawing; everything else is the window's thread.
// Nothing here runs on the game's threads. A fault inside the thread's frame work switches the window off for the session (one log line)
// and leaves the game alone.

struct MeterSettings;

// Worker thread, once. False when the thread could not start.
bool MeterWindowStart(const MeterSettings& settings, bool testHost);
