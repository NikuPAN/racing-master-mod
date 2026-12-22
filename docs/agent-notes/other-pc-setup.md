---
name: other-pc-setup
description: Working on this repository from a PC other than the owner's main one: what to install, what only lives on the main PC, and what can and cannot be tested there
type: reference
---

Written 2026-12-22, when the owner left the main PC for five weeks and asked for the project to be workable from another laptop.

**Why:** everything below lived only on the main PC or in an agent session, and a cold agent elsewhere would not know it is missing.

**How to apply:**

## Getting the code building

1. `git clone` the repository and `git switch meters/before-smooth-motion` (the branch with the newest work, see `CLAUDE.md`,
   "Start here"). `main` is the released state.
2. Install Visual Studio 2022 or newer with **Desktop development with C++** (`build\build.ps1` finds it with `vswhere`). A partial
   install with the compiler but no headers also works: the build then fetches Microsoft's runtime headers itself (`-MsvcCrt`).
3. `powershell -ExecutionPolicy Bypass -File build\build.ps1` from the repository root. On first use it runs `build\fetch-deps.ps1`,
   which downloads the Windows SDK, the music libraries and Dear ImGui into `.deps\`, each pinned to a SHA-256. Every gate of the build
   must pass (`CLAUDE.md`, "Rules that must not be fixed away").
4. `powershell -ExecutionPolicy Bypass -File tools\run-host-test.ps1`: the full suite, about 30 minutes, needs a Direct3D 11 GPU
   (any vendor) and runs everything hidden. It refuses to start while the game runs. Exit 0 is a pass.
5. The analysis scripts (`tools\analyze-capture.py`, `tools\frame-pacing.py`, `tools\match-presentmon.py`) need Python 3 only;
   `tools\count-blinks.py` also needs `numpy` and an ffmpeg (`pip install numpy imageio-ffmpeg`; the ffmpeg is inside that package).

## What can be tested where

- **Anything in the test host** works on any Windows PC with a GPU.
- **The Smooth Motion blink** (the open 0.7.1 work) can only be tested in the real game, on a PC with an NVIDIA RTX 40 or 50 series
  card and Smooth Motion switched on for the game in the NVIDIA app, with the game installed and the throwaway account. The owner's
  main PC has that (RTX 4090, game at `C:\Program Files (x86)\g112\`). On a laptop without it, the 0.7.1 test waits for the owner's
  return; work on what does not need it (the fade, the skin guide, both `CLAUDE.md`, "Next").
- The rule stands on any PC: never copy the DLL into a game folder yourself, and never touch the running game.

## What only exists on the owner's main PC (not in git)

- **The owner's personal agent rules** (`~/.claude/CLAUDE.md`). Their project part is copied into `working-with-the-owner.md`. To have
  the full file on the laptop, the owner copies it there by hand (it holds private details, so never into this public repository).
- **`docs/agent-notes/local/`** (gitignored): the DLSS design briefs (`design/dlss-*.md`), the Spotify playlists brief
  (`design/spotify-playlists.md`), the other first design briefs, the 2026-11-15 backlog (all of it done or carried into `CLAUDE.md`),
  and the PC's own facts (`this-machine.md`). Needed only when DLSS or Spotify playlists resume; the owner copies the folder by hand.
- **The owner's game files and evidence**, in `%LOCALAPPDATA%\RacingMasterMod\` on the main PC: `settings.ini` (with the test lines,
  see below, and its `.before-*` copies), `mod.log` and its dated archives, the frame lists `frames-*.csv`, PresentMon's
  `presentmon.csv`, the flight recorder's `capture\*.bin`, the music list `playlist.tsv`. The Game Bar recordings are in the owner's
  `Videos\Captures`. Their findings are written in `present-probe.md` and `meters-capture.md`, so the files themselves are only needed
  to re-measure.
- **The owner's `settings.ini` on the main PC is still set for the three-buffer test** (2026-12-16): `[meters] display=frame`,
  `capture=1`, and under `[debug]` `present_probe=1`, `d3d11_probe=0`, `signal_after_draw=0`, `frame_list=1`, `draw_delay_us=0`,
  `wait_for_draw_us=0`, `swap_chain_buffers=3`. After the test, the debug lines and `capture=1` come out (the old copy before the
  tests is `settings.ini.before-d3d11-probe`; before the flight recorder, `settings.ini.before-capture`).
- **The game folder's `version.dll`** on the main PC is the hud build the owner copied last (2026-12-15, the 5 ms delay test, or the
  three-buffer build if the owner copied it later).
- The old meters plan named in `CLAUDE.md` (`~/.claude/plans/do-i-need-to-fluffy-scone.md`) is history: its screen reader was
  replaced by the memory route on 2026-11-27, and everything since is in `CLAUDE.md` and the notes.
- An agent session's scratchpad is temporary. Scripts worth keeping go into `tools\` (done for the analysis scripts on 2026-12-22).

## Branches

On GitHub (2026-12-22): `main`, `meters/before-smooth-motion` (pushed that day) and the old `fix/0.3.1`, `integrate`,
`meters/readout`, `meters/rally-power`. The other local
branches of the main PC (`dlss/capture`, `dlss/plugin`, `fix/smooth-motion`, `restructure`, the merged `meters/*` and `music/*`
branches) are not pushed: everything of them that shipped is in `main`; the two DLSS branches (paused) exist only on the main PC.
