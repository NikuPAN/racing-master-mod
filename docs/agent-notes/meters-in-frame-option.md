---
name: meters-in-frame-option
description: The owner's decision of 2026-12-04 to give the meters-only build an opt-in display=frame, so screen sharing and recordings see the meters; the default stays the window
type: decision
---

**The owner (2026-12-04):** "if I share my screen on the game on discord, or trying to record the game, other people cannot see the mod". The meter window
(`meters-window.md`) sits above the game, so a capture of the game alone (Discord's application share, NVIDIA's game recording, OBS Game Capture)
leaves it out; only whole-screen captures (Discord's screen share, NVIDIA Desktop capture, OBS Display Capture) show it. Offered "document it" (recommended),
"an in-game option" or "leave it"; the owner chose **the in-game option**, as its own release after hud 0.4.0 (meters 0.5.0), and **the window stays the default**.

**Why the default stays the window:** with the window the hud build has no hook at all (the meters page says so) and no Smooth Motion flicker. The frame
route flickered with Smooth Motion in every form tried (`meters-window.md`), and the second Smooth Motion fix (`present-probe.md`) has never run in the
real game. A player who streams or records chooses the frame route and its costs knowingly.

**How to apply (the plan agreed with the owner):**
- `[meters] display=frame` in the hud build, read at start-up. Only then does the hud worker install the creation watch (before the game window exists)
  and the Present hook; with `window` (the default) nothing of the hook is installed, as in 0.4.0.
- One copy of the frame code: the Smooth Motion handling and the per-frame Direct3D state swap that live in `src/music/panel/overlay.cpp` move to
  shared code, used by the panel and by a small meters-only frame drawer (the skin drawing `meters::DrawFrame` is reused). Moving code of the music
  player means the whole suite for those commits.
- The hotkeys work in frame mode too (today they are polled on the meter window's thread only).
- The meters page, both languages: "no hook at all" becomes "no hook unless `display=frame`", with the trade-off (seen by Discord's application share
  and game recordings; more for the anti-cheat to notice; flickers with Smooth Motion on) and which captures see the window.
- The owner's first game test answers whether the frame route flickers with Smooth Motion on this time.

**Built (2026-12-04, branch `meters/in-frame`):** as designed below. Runs 56d (the hud DLL with `display=frame` draws the `normal` skin into
the host's own frame, about 125,000 pixels, with the host's pipeline state unchanged after every present) and 56e (the same behind the
stand-in layer) pass; run 56c still checks that the default installs nothing. **Not yet in the real game**: Smooth Motion on and off, and
Discord's share of the game window. The test-host-only `test-layout.txt` the drawer writes ("open 0") only lets the host's panel-mode
scripts start.

**First game test (2026-12-04, 20:46-21:02, throwaway account, Smooth Motion on, `display=frame`):** the creation watch did not see NVIDIA's
layer made (the take-turns route under Direct3D's lock was used), no fault. The owner: "no flickering" at first; later "a bit of flickering,
not as serious as before, you can notice when the car is not driving", and on asking: the whole gauge blinks off and on. The reading thread
never hid the skin in those stretches (no "not being driven" or pause lines), so whole frames went without the meters. **Suspected (not
verified):** the channel's reader gave up when the reading thread (below normal priority) was interrupted mid-write, so that frame drew
nothing; a moving picture hides one missing frame, a still one does not. Fixed by `Channel::ReadState` and `ResolveReading` (telemetry.h: a
busy read shows the last reading). The hud worker now writes a line every 30 s with what happened to the game's frames (drawn, nothing to
show, not drawn, passed on by the hook for each reason, busy reads), so the next run tells whether any frames still go without the meters.

**Second game test (2026-12-04, around 21:30-21:45, Smooth Motion on):** the owner: "Flickering still the same, randomly happens"; Discord's
share of the game window shows the gauge. The 30 s lines while driving: every game frame had the meters drawn (3600 of 3600), nothing passed
on, 0 busy reads. So the busy-read guess above was **wrong** (the fix stays: it is correct and costs nothing), and the blink happens after the
mod has drawn: almost certainly Smooth Motion's generated in-between frames, made by NVIDIA's layer from frames the mod cannot reach (the
creation watch never saw the layer, and finding it by searching memory is ruled out). What remains for a player who sees it: Smooth Motion
off while streaming, or `display=window`. To confirm the cause: one race with Smooth Motion off and `display=frame` (asked of the owner).
A pause-menu restart in this test reused the same car and the gauge came back; the case of the first test (the old car left behind, flagged
finished) is handled by `PlayerCarChanged` but has not been seen again.

**Design, read from the code (2026-12-04):**
- The core calls the panel through `src/music/panel/overlay.h` only: `PanelOnFrame` and `PanelOnFault` (present_hook.cpp), `PanelSmoothMotionSeen`
  (the worker's Smooth Motion check), `PanelGameWindow` (meter window). The hud build gets its own implementation of that seam,
  `src/meters/frame/meter_frame.cpp`, the way `worker_hud.cpp` stands in for `worker.cpp`: no panel, no input, no window procedure; it draws only
  the `OverlayClient`s (the meters).
- Shared with the panel, moved out of `overlay.cpp` into `src/core/frame_draw.*`: the device objects (ImGui DX11 backend, the 11.1 context state),
  the back buffer's render target with the sRGB and HDR handling, `TakeTurnsWithGame` and the swap, render, clear, swap-back sequence. Also from
  `worker.cpp`: the Smooth Motion check.
- `worker_hud.cpp` with `display=frame`: the creation watch first, then the game window, the shader compiler and user32 resolved, `MetersStart`,
  `InstallPresentHook`; it stays alive to poll the hotkeys every ~30 ms (switching a skin reads files, which the frame thread must not do).
- Tests: run 56c (hud, window) keeps checking that no hook is installed; a new run draws the hud build with `display=frame` in the host and checks the
  skin's pixels in the host's own frames, and one more with the stand-in Smooth Motion layer (run 47's).
