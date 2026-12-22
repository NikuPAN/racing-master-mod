---
name: handoff-prompt
description: The prompt the owner pastes into a new agent session to pick the work up (state of 2026-12-23); update it whenever "Start here" in CLAUDE.md changes
type: reference
---

**Why:** the owner works from another laptop for five weeks from 2026-12-22 and wants a new session to continue at once, without
re-explaining anything.

**How to apply:** the owner pastes the block below as the first message. Keep it short: it points into `CLAUDE.md` and the notes,
which hold the detail. When the state changes, update this block in the same commit as `CLAUDE.md`'s "Start here".

```text
You are picking up Racing Master Mod (unofficial mod DLL for the PC game Racing Master; public GitHub repo racing-master-mod).

1. Get the code: if the repository is not here yet, clone it. Then `git switch meters/before-smooth-motion` and `git pull`.
   The newest commit there should be the handover docs of 2026-12-22 or later. `main` is the released state (meters 0.7.0, music
   player 0.4.0); never push main, tag or release without my explicit word.
2. Read, in this order: CLAUDE.md "Start here (handover, 2026-12-22)", docs/agent-notes/working-with-the-owner.md (how I work with
   agents: short answers first, ask with the question tool and option lists, recommended option first, no workflows or sub-agents,
   small commits that each build and pass), docs/agent-notes/other-pc-setup.md (building on this PC, what lives only on my main PC),
   then docs/agent-notes/present-probe.md from "The 2 ms delay" to the end.
3. Tell me in a few lines which PC you are on (main PC: the game is installed at C:\Program Files (x86)\g112\ and the folder
   %LOCALAPPDATA%\RacingMasterMod has mod.log; otherwise a laptop) and whether build\build.ps1 builds here.

State on 2026-12-23: the open problem is the NVIDIA Smooth Motion flicker of the meters with [meters] display=frame (0.7.1). Ruled
out by the logs: undrawn frames, frames that bypass the hook, a late draw (we wait until the card finishes; never late), a delay
before drawing (2 ms no help, 5 ms worse). The open guess: NVIDIA writes the next picture into a buffer of the 2-buffer swap chain
that is still waiting to be shown. The test, [debug] swap_chain_buffers=3, is built and committed (host run 56j passes, full suite
1123 of 1123) but has NOT been run in the game. It needs my main PC (RTX card with Smooth Motion, the game, my throwaway account);
my settings.ini there is already set for it.

What to do next:
- On my main PC, if I have done the three-buffer race: read the newest mod.log and frames-*.csv in %LOCALAPPDATA%\RacingMasterMod and
  my newest Game Bar recording, and report per "Start here" step 1 (what the log must show, blinks counted with
  tools\count-blinks.py, pacing with tools\frame-pacing.py). If I have not, give me the exact test steps from "Start here" step 1.
- On a laptop, or while the game test waits: propose the design for the meters' fade (decided: 0.5 s, every show and hide: race
  start and end, the pause menu, the Ctrl+Shift hotkeys; both display=window and display=frame), ask me what is still open with the
  question tool, then build it on a new branch from meters/before-smooth-motion with tests. After that, the skin guide docs/skins.md
  (Traditional Chinese first, written by hand, never machine-translated).

Rules that matter most here: never copy the DLL into the game folder yourself (give me the Copy-Item line); never touch the running
game; never build or run tools\run-host-test.ps1 while the game runs; my game tests only on the throwaway account; no anti-cheat
bypass; nothing public shows my player ID or name; update CLAUDE.md and docs/agent-notes in the same piece of work as any code change;
label what is verified and what is a guess.
```
