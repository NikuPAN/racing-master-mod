---
name: meters-window
description: the meter window (display=window): why the skin has a window of its own, how it works, what is verified
type: project
---

**Why (owner, 2026-11-29):** the skin flickered with NVIDIA Smooth Motion through every way of drawing into the game's frames (the music panel does too, and its fixes did not
cure it). The log shows NVIDIA's own code makes the real swap chain on a device of its own and replaces the game's frames before the mod sees them, so nothing drawn into
those frames is under the mod's control. The owner chose a separate overlay window over a deeper hook.

**How:** `src/meters/window/meter_window.cpp`. One thread: waits for the game window (`PanelGameWindow()`), makes a topmost, layered, click-through, no-activate window, a Direct3D 11 device
of its own (BGRA, single-threaded), its own Dear ImGui context and the DX11 backend; every ~8 ms (40 ms while idle) it draws the skin with `meters::DrawFrame` (the same drawing as the panel route,
`DrawSetWindowMode` puts the skin at the window's top-left) into an off-screen texture, copies it to a staging texture, to a DIB section, and `UpdateLayeredWindow` composes it (premultiplied alpha:
ImGui blended onto a cleared transparent target is premultiplied). No swap chain is created, so a driver layer that watches swap chain creation never sees one. The window is placed in the skin's
`corner`/`margin` of the game window's client area and shown only while the game's window is in front (not minimised) and there is a reading; otherwise hidden. A fault in a frame switches it off for the session
(`meters window: a fault in the drawing`), `display=frame` is the way back. gdi32 is not delay-loaded: its five functions come from `GetProcAddress`.

**Dear ImGui contexts are per thread now:** `imconfig_mod.h` defines `GImGui` as a `thread_local` variable (defined in `imgui_errors.cpp`); the panel sets its own context at the start of every
`PanelOnFrame` (the game may move its presents to another thread, `present_hook.cpp`), the window thread owns the other. A new thread that draws with ImGui must create or set a context first.

**Tests:** run 56 (`display=window`, test host: the window is never shown; its picture is saved as a bitmap on a grey, converted to `out\screens\meters-window-classic.png`, and the log's pixel count and size are checked;
the host's own "nothing is drawn" check proves nothing went through the game's frames). Not verified: anything on a real screen (position, always-on-top behaviour, click-through, behaviour with Smooth Motion, with
the game in exclusive full screen where the window would not be seen).

**No hook when nothing needs the frames (2026-11-29):** with `[panel] mode=off` and the meters in their window (`display=window`, the game's default), the worker installs neither the creation watch nor the Present hook (log: `no hook on the game's present call is installed ...`); the game's window comes from the worker's own search (`ModGameWindow()`), and the window thread prepares the delay-loaded DLLs itself (`PrepareDelayLoads`: d3dcompiler_47, user32), because `PanelStart` does that only when the panel is on. With the panel on, or `display=frame`, the hook is installed as before. Test: run 56b (host mode `quick`). Not verified on a real screen.

- **Keeping the window on top (2026-12-01):** once a second the meter window walks the window order above itself; if the game's window has come above it (seen after retrying a race: the mod drew 114 frames a second and the owner saw nothing), it puts itself back on top and logs one line ("the game's window had come above the skin's", at most 6 times). If a retry still hides the skin and that line is absent, the cause is not window order.
