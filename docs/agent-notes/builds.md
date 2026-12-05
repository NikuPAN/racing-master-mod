---
name: builds
description: The three DLL builds (all, music, hud), how build.ps1 makes them, what each holds, and how each is released
type: project
---

`build\build.ps1` links three DLLs, each named `version.dll`, each in a folder named for what it holds (the owner, 2026-11-29: "music, hud and all"):

| Folder | Holds | Worker | Delay-loaded DLLs (gate 1) | Version | Released as |
|---|---|---|---|---|---|
| `out\all` (also `out\version.dll`, what every test uses) | music player + panel + meters | `worker.cpp` | USER32, ole32, SHELL32, MFPlat, MFReadWrite, d3dcompiler_47 | 0.4.0 | not released; for the owner's own tests |
| `out\music` | music player + panel, no meters (`worker.cpp` built with `RMM_NO_METERS`; none of `src\meters`, no stb_image) | `worker.cpp` | same six | 0.4.0 | `music-vX.Y.Z` tag, `release-music.yml`, marked Latest; also the `dev-build` prerelease of main |
| `out\hud` | meters only: no music engine, no media remote, no panel, no window procedure; the Present hook and the creation watch only with `[meters] display=frame` (0.5.0) | `worker_hud.cpp` (`RMM_HUD_ONLY` glue) | USER32, d3dcompiler_47 | 0.6.0 (`RMM_HUD` block in `version.rc`) | `hud-vX.Y.Z` tag, `release-hud.yml`, **not** marked Latest |

**Why not marked Latest:** GitHub has one Latest release; the music page's download link (`docs/music-player.md`) is `releases/latest/download/racing-master-music-player.zip`. A hud release that took the label would break it.

**Only one `version.dll` fits in the game folder.** The music and hud zips replace each other. Someone who wants both needs the `all` build, which has no release yet (an open question for the owner).

**What the hud build does differently**
- `worker_hud.cpp` replaces `worker.cpp`: same log identity line, settings, stage 0, wait for the game window, then `MetersStart(settings.meters, false)` and the thread ends. The game window comes from the worker's own `EnumWindows` search (`ModGameWindow()`), not from the hook.
- Defaults for the hud build are set by the worker through `ReadSettings(self, &defaults)`: meters on, skin `normal`; the player's `settings.ini` still wins. A player never has to open `settings.ini` to get a gauge, only to copy the `skins` folder to `%LOCALAPPDATA%\RacingMasterMod\skins` (the zip holds it).
- `display=frame` (0.5.0, `meters-in-frame-option.md`): `worker_hud.cpp` installs the creation watch before the game window, starts the
  meters' frame drawer (`src/meters/frame/meter_frame.cpp`, which implements the panel's frame seam `overlay.h` for this build) and the
  Present hook, then stays on for the hotkeys and the Smooth Motion check. If the drawer cannot start, the meters use their window. The
  default (`window`, or `auto`) installs none of it; run 56c checks that, runs 56d-56e the frame route.
- It links Dear ImGui and `imgui_errors.cpp` from the panel's folder (ImGui's per-thread context and error policy), nothing else of the panel, plus `src\core\frame_draw.cpp` (the frame steps shared with the panel, built in the panel's group for ImGui's folders) and the frame hook's core files (`vtable_patch`, `dxgi_probe`, `creation_watch`, `present_hook`, `present_probe`, `smooth_motion`). `meter_window.cpp` and `meters.cpp` are compiled twice: once for `all`/`music` into `out\obj`, once with `/DRMM_HUD_ONLY` into `out\obj\variant-hud`; `meter_frame.cpp` only for the hud build.
- The test programs and the suite use `out\version.dll` (the `all` build). Run 56c copies `out\hud\version.dll` into the host's folder.

**Rules**
- A change to `worker.cpp` that touches meters needs `#if !defined(RMM_NO_METERS)`; a change to `meters.cpp` or `meter_window.cpp` that touches the panel needs `#if !defined(RMM_HUD_ONLY)`.
- A new delay-loaded DLL changes the list of the variants that use it (`$delayLoads`, `$hudDelayLoads` in `build.ps1`).
- A tag release checks `out\music\version.dll` (music) or `out\hud\version.dll` (hud) against the tag's version.
- Objects of a variant live in `out\obj\variant-<name>`; PDB and map next to them, never next to the DLL in `out\<name>`.
- A hud release needs a section for its version in `docs/release/CHANGELOG-hud.md` (English and Traditional Chinese); `release-hud.yml` fails without it, puts the section in the release notes and the whole file in the zip.
- A text-only fix to a published zip (install text, changelog) may be repacked in place on the owner's word: keep every other entry byte for byte, swap the texts from main, upload the zip and a new `.sha256` with `gh release upload --clobber`, then download both from the public link and compare. Done once: `hud-v0.3.0` on 2026-12-03 (the rewritten Chinese of `INSTALL.txt` and `CHANGELOG.md`; same DLL and skins), so that zip is not what the tag's workflow builds.
