# Racing Master Mod

Unofficial mod for the PC version of Racing Master (巔峰極速, NetEase, internal name `g112`).
One DLL loaded into the game that will carry an in-game music panel and NVIDIA DLSS.
Free, MIT, README in Traditional Chinese and English. The repository is **public** (seen on
2026-11-15 at the 0.3.2 release): everything committed is visible to anyone, so personal details
and owner-only notes stay in `docs/agent-notes/local/`.

@docs/agent-notes/README.md

## Start here (handover, 2026-12-22)

The owner is away from the main PC for five weeks from 2026-12-22 and may work from another laptop. Read these first:
`docs/agent-notes/working-with-the-owner.md` (how the owner works with agents: short answers, the question tool, no workflows or
sub-agents, small commits) and `docs/agent-notes/other-pc-setup.md` (building elsewhere, and what lives only on the main PC).
The owner starts a new session with the prompt in `docs/agent-notes/handoff-prompt.md`; update that prompt whenever this section changes.

- **Branch:** `meters/before-smooth-motion` (pushed 2026-12-22, GitHub's build passed on bea8d35; `main` is meters 0.7.0 and the music player 0.4.0, both released).
  It holds the 0.7.1 diagnostics and test switches below. Nothing on it is released; `main` and tags move only on the owner's word.
- **Open work, in order:**
  1. **The Smooth Motion blink in `[meters] display=frame` (0.7.1).** The next step is the owner's game test of the three-buffer switch
     (built 2026-12-16, never run in the game). It needs the main PC (an NVIDIA RTX card with Smooth Motion, the game, the throwaway
     account). The owner's `settings.ini` there is already set for it. The owner's steps: (a) copy the build:
     `Copy-Item "<repo>\out\hud\version.dll" "C:\Program Files (x86)\g112\Binaries\Win64\version.dll" -Force` (`<repo>` is this repository's folder;
     rebuild first if `out\` is older than the branch); (b) start the
     game, and close it at once if the picture stutters or looks wrong; (c) race once with a Game Bar recording; (d) close the game and
     tell the agent. Then read `mod.log` (what it must show: `present-probe.md`, "Three buffers"), count the recording's blinks with
     `tools\count-blinks.py` and the pacing with `tools\frame-pacing.py`. Blinks gone: make 3 buffers automatic once Smooth Motion is
     seen (a default change: agree it with the owner). Unchanged: stop the Smooth Motion work. Either way the test switches are then
     cleaned up (`present-probe.md`, "The test switches' fate"; the owner decides) and the owner's `settings.ini` loses its test lines.
  2. **The fade (decided 2026-12-16):** the meters fade in when they appear and out when they go, **0.5 s**, for **every** show and
     hide: a race starting or ending, the pause menu, and the Ctrl+Shift hotkeys. Not built. Works without the game (demo and test host),
     so it can be built on a laptop; both displays (window and frame).
  3. **The skin guide** `docs/skins.md`, Chinese first (see "Next" below). Also laptop work.
  4. Then a 0.7.1 release, only on the owner's word.
- **Last full suite:** 1123 of 1123 checks on 2026-12-22, on the three-buffer commit; each of the three test-switch
  commits ran the whole suite. `out\hud\version.dll` on the main PC was built from that commit (2026-12-22 23:10).

## Current state (2026-12-22)

- **Meters 0.3.0 (tag `hud-v0.3.0`, 2026-12-03, the owner's word: "merge and do a proper release"):** `meters/readout` merged into main
  (with `restructure` and `fix/smooth-motion`, whose game test is still pending; the dev-build prerelease now carries them). 0.3.0 adds the `pro`
  skin (combined tachometer, tyres, boost gauge in bar or psi, G meter to 5 G, power bar to the car's claimed maximum power, torque), the hotkeys
  (`[meters] hotkeys`, Ctrl+Shift+S/G/B/T/P), 60 % opaque faces in both skins, and follows the game update of 2026-12-02 (G-force places from
  `GetLateralG`, `meters-memory.md`). Release notes `docs/release/CHANGELOG-hud.md`, install text `docs/release/INSTALL-hud.txt`. The README is
  now a landing page plus `docs/music-player.md` and `docs/meters.md`. Not yet confirmed in the real game: the retry-race fix, the hotkeys
  themselves, electric cars' power on the grid. The owner's two videos (2026-12-03) are on the meters page: a 12 s looping GIF each in
  `docs/screenshots/meters-{pro,normal}.gif` (GitHub plays inline video only for files dragged into its web editor) and the full clips, sound
  removed, as assets of the `hud-v0.3.0` release. Every frame was checked for the player ID and name first; do the same for any new footage.

- **Meters 0.4.0 released (tag `hud-v0.4.0`, 2026-12-04, the owner's word):** the rally power; main pushed. The public zip was downloaded
  and checked (SHA-256, FileVersion 0.4.0; the music player stays Latest).
- **Meters 0.5.0 released (tag `hud-v0.5.0`, 2026-12-05, the owner's word; main pushed; the public zip was downloaded and checked: SHA-256, FileVersion 0.5.0, both skins with the shift lights, the music player stays Latest). Built on branch `meters/in-frame` from 2026-12-04:** an opt-in `[meters] display=frame` for the hud build so screen sharing
  and recordings see the meters (the owner's choice; `docs/agent-notes/meters-in-frame-option.md`). Built: `src/core/frame_draw` (the panel's
  frame steps, shared), `src/core/smooth_motion`, `src/meters/frame/meter_frame.cpp`, the hud worker's frame path, hotkeys in both modes;
  runs 56d-56e. Page and changelog written. **Two game tests (2026-12-04, Smooth Motion on):** drawn, no fault, Discord's game-window share
  shows the gauge. A race restarted from the pause menu once kept the old car (fixed: `PlayerCarChanged`, `meters-memory.md`; the second
  restart reused the car and the gauge came back). The whole gauge still blinks now and then with Smooth Motion on although the 30 s frames
  line shows every game frame drawn (3600 of 3600): the blink is Smooth Motion's in-between frames, which the mod cannot reach within the
  rules; the changelog no longer claims a fix (`meters-in-frame-option.md`). Shift lights on the tachometer of both skins (normal since 2026-12-04, the owner's
  request), second round after the owner's look: dashed yellow line on the rim 1000 rpm before the red zone, solid arcs inside the dial in line with the zones (yellow steady
  and lit from there up, red flashing 8 times a second; no glow on either, the owner's call after the game; `lit_radius`, `lit_glow`, `lit_above` in `meters-skins.md`, run 53k shows the
  redline). The owner agreed the release (2026-12-04), held it (2026-12-05) for Smooth Motion and the A80, then released it the same day
  ("Release 0.5.0 now"; the A80's two cockpit turbo dials, 0 to 1.3 and -0.5 to 2.0 bar, against the engine model's one turbo of 1.0 bar,
  wait for a later version: `meters-capture.md`). Smooth Motion in 0.5.0: `src/core/layer_search` looks for NVIDIA's stand-in in memory,
  log only (run 56f); attaching to the candidate it found (cae6df6) crashed the game and was reverted (dfaf501); the one-second gap when
  NVIDIA moves its presents to another thread is fixed (50 ms, 715afd0); the occasional blink stays (`present-probe.md`). The hud build's
  version is 0.5.0 (`RMM_HUD` block of `version.rc`, `worker_hud.cpp`, the suite's check).
- **Meters 0.6.0 released (tag `hud-v0.6.0`, 2026-12-06, the owner's word: "The retry is fixed so I think we can release as 0.6.0"; branch
  `meters/a80-dials` fast-forwarded into main and pushed; full suite 1092 of 1092; the public zip was downloaded and checked: SHA-256, FileVersion
  0.6.0, the pro skin as in the repository, the music player stays Latest).** The A80's second turbo: the output multiplier at state `+0xF55C` (1.4 in,
  1.0 out; `meters-capture.md`, "Found"); the owner's design: on a twin-turbo model (from its first kick-in until the game closes) the pro skin gets a
  second boost gauge above the first, -0.5 to 2.0 bar, needle at -0.5 while the second turbo is out and 2.0 while in (`source=boost2`; the first try,
  one gauge with a red `type=arc`, was turned down after the owner saw it in the game; the three small gauges 10 px apart; `meters-skins.md`;
  screenshots `out\screens\meters-pro-twin-{out,in}.png`). Seen in the game (2026-12-05 21:11, the two-gauge skin): the second turbo detected at
  5837 rpm. Retry fix: a retry with the same car after a long wait on the results screen kept the gauge hidden (its finished flag stayed 1); the race
  clock `+0xF430` starting again with the car standing now counts as a new attempt (`SameCarRestarted`; seen in the game 2026-12-05 20:45). The
  even spacing was checked in the test host only. The Chinese of the 0.6.0 changelog and the meters page went out without the owner's separate read
  (the owner had said "looks good so far"). `capture=1` is still set in the owner's `settings.ini` (old copy `settings.ini.before-capture`).
- **Meters 0.7.0 released (tag `hud-v0.7.0`, 2026-12-13, the owner's word: "it looks like the mod is good to release"; branch `meters/power-lamp`
  fast-forwarded into main and pushed; full suite 1095 of 1095; the public zip was downloaded and checked: SHA-256, FileVersion 0.7.0, the pro skin as
  in the repository, the music player stays Latest).** The owner, after 0.6.0: the second boost gauge was "so fake"; asked for a light that extra power
  triggered and chose, of the offered looks, the pro skin's power bar turning blue while the A80's x1.4 switch is on (A80 switch only, not the drift boost
  `+0xF558`; blue over purple, green and red). `picture_extra=` on a bar (`meters-skins.md`), `power_fill_extra.png`, the second gauge's four elements
  removed; seen in the game runs of 2026-12-07 and 2026-12-13. The 0.6.0 text was corrected and pushed on 2026-12-06 (22a7cd9: an A80-only switch drawn
  as a gauge, not a second turbo; one boost gauge does not mean one turbo). The changelog says the Smooth Motion blink in `display=frame` is not fixed.
- **0.7.1 step 1 built (branch `meters/before-smooth-motion`, 2026-12-13, not pushed):** the owner chose "Draw before Smooth Motion"
  (draw into the game's frame before NVIDIA's layer takes it). First a log-only `[debug] d3d11_probe=1` (`src/core/d3d11_probe.h`, run 56g) to
  learn how the layer takes the frame; one race from the owner, then step 2 is designed from the log. Found in the test host: d3d11 keeps
  the immediate context's function table inside the object and rewrites it at every present and every `SwapDeviceContextState`, so a hook
  there must be put back after each (`present-probe.md`, "The d3d11 probe"). **The owner's race of 2026-12-13 19:53:** meters drawn into
  3598 of 3598 presents and still blinking; NVIDIA's thread only waited, signalled and flushed on the game's context (never bound a
  target), but the copy and draw entries were put back between every two presents, so copies were not seen. **Round 2 of the probe**
  (same branch, log only): re-watching inside the hooks d3d11 leaves in place, fences with values, the game's own full-size render
  targets; one more race from the owner, then step 2 (`present-probe.md`, "The game run of 2026-12-13" and "Round 2").
  **Round 2's race (20:23):** still no copy or draw by NVIDIA, and the game never uses that context: the swap chain the mod draws into
  is on NVIDIA's own device, the game renders on another one the mod cannot reach within the rules, so "draw before Smooth Motion" is
  not possible as planned. The owner chose "test the cover-up guess": **round 3** (log only) samples every fence's progress at each
  present, before and after the meters, plus a fence of the probe's own signalled after them (`present-probe.md`, "Round 3").
  **Round 3's races (21:15-21:27):** every present drawn, the probe's own fence after the meters never late, and the owner's two
  recordings of them show 0 and 2 frames with the whole gauge missing, against 114 and 47 in the 0.7.0 recordings. The one drawing change
  round 3 made was that fence signal, so it is now the candidate fix: `[debug] signal_after_draw` (default 1) in `frame_draw.cpp`; the
  owner's next recorded race with the probe off confirms it (`present-probe.md`, "The game runs of round 3").
  **Since then (2026-12-13 to 2026-12-16, all on the same branch; details and numbers in `present-probe.md`):** the fence signal did not
  fix it (worse by eye; the round-3 recordings had misled, Game Bar keeps about one frame in two). The frame list (`[debug] frame_list=1`,
  1d746a3) matched against PresentMon showed every present Windows saw went through the hook with the meters drawn. A 2 ms delay before
  drawing (`draw_delay_us`) did not help, a 5 ms delay made it worse; NVIDIA's fences were already complete at drawing, so a GPU wait on
  them was dropped; waiting until the card had finished the meters before passing the frame on (`wait_for_draw_us`, 12,546 waits, none
  late) still blinked. The open guess: NVIDIA's other device writes the next picture into a buffer of the 2-buffer swap chain that still
  waits to be shown. The test: `[debug] swap_chain_buffers=3` (host run 56j passes; the game run is "Start here", step 1).
- **Next: 0.7.1, the Smooth Motion blink (the owner, 2026-12-13: "focus on fixing this flickering issue ... our research direction could be wrong").**
  The owner's two Game Bar recordings of 2026-12-13 were measured frame by frame (`present-probe.md`, "The recordings of 2026-12-13"): the whole gauge
  is missing in single frames, about one every 1.3 s and one every 3.4 s, and those frames show a different picture of the road than their neighbours.
- **Next after the flicker fix (the owner, 2026-12-13):** the meters fade in when they appear and fade out when they go (a race starts
  or ends, the pause menu, a hotkey). The owner's answers of 2026-12-16: 0.5 s, and every show and hide fades. Not built yet.
- **Next (the owner, 2026-12-05):** a skin-making guide for players, `docs/skins.md`, Chinese first
  (folder layout, every `skin.ini` key with an example, testing with `demo=1`): the format then becomes a public promise to keep compatible.
- **Rally power (branch `meters/rally-power`, 2026-12-03, not pushed):** the owner: "show real push numbers in rally mode, if you can ever detect rally mode, otherwise
  engine power". Built: the rally event is told by the game's rally assist object (`Rally_C`) on the cars of the drive (`CheckRallyEvent`; found by the log-only
  probe `scene_probe.cpp`, removed again before the 0.4.0 release, kept in commit 0e11be7: 6 of 6 cars in a rally stage, 0 of 8 in a race); there, with the mass from `GetCarMass`, the pro skin's power is
  the push (`push_power.h`: mass x growth of speed squared over 250 ms) and its torque the push over the engine's angular speed; elsewhere the engine's number.
  Also on the branch: the flight recorder follows the layout shift; the G meter really uses GetLateralG's places (the decode had been copied after the choice);
  `tools\run-host-test.ps1 -Scope meters`. **Seen in the game (2026-12-03, 21:58-22:03):** a rally stage
  (6 of 6 cars, 1188 kg, the push shown; the owner: "the number looks okay") and a drive alone on the track (892 kg, not rally, engine number). Before merging: the whole suite (the last full run was before the probe commit). Details: `docs/agent-notes/meters-rally.md`.
- **Meters mod, in progress (branch `meters/readout`, from `fix/smooth-motion`, 2026-11-25):** custom
  speedometer and tachometer skins, `src/meters/`, the second mod in the same `version.dll`. The
  owner's choices: **first read the game's own meter from the finished frame** (chosen 2026-11-25 while the music
  player's "no game memory" promise was assumed to cover this mod; the owner corrected that on 2026-11-27, see below), one DLL with a switch per feature (`[meters] mode`, off by default),
  the game's own meter left in place and the skin shown elsewhere. Research and every rejected
  route: `docs/agent-notes/meters-research.md`. **Built (plan steps 0-4, runs 48-54, about 0.01 ms a frame):** the skeleton,
  `[meters]` settings (`mode`, `skin`, `demo`, `corner`, `scale`, `margin`, `rev_limit`), the lock-free reading channel, the demo drive, the
  skin format with its loader (`meters-skins.md`), skins drawn through the panel's ImGui frame (checked pixel by pixel in the
  host against the demo drive), and a sample skin (`skins/classic`, its tachometer with real numbers, 0 to 9 for x1000 rpm, and a red zone at the limit). With `demo=1` a skin moves; with
  `demo=0` nothing is drawn and the log says the game's own meter cannot be read yet. **Not in the real game yet.**
  **The owner sent eight race screenshots (2026-11-27); measured in `meters-hud.md`:** the game shows speed (km/h, three digits,
  dim leading zeros), the gear and an rpm bar (white fill from the left, all red at the redline) at the top centre in every
  camera view, so the screen reader (plan steps 6-9) is unblocked. Still unseen: reverse and neutral, mph, other window sizes.
  **Rpm numbers (owner, 2026-11-27):** a skin may give the tachometer real revolutions (`unit=rpm`: the bar's fill times the car's rev limit)
  and draw a red `zone` at the limit; the owner approved this as an exception to "a skin only re-draws what the game already shows". The limit is typed
  by the game (the car's own rev limit); the typed `[meters] rev_limit=` (1000-40000) is the fallback; with neither the element stays hidden and the log says so; the demo pretends 8500.
  **The meters mod reads the game's memory (owner, 2026-11-27; built the same day, `src/meters/gamemem`, notes `meters-memory.md`):** the "no game
  memory" promise is the music player's, not the meters'. With `demo=0` a thread finds Unreal's name and object tables in the executable's data,
  finds the car's five native getters (`GetEngineRPM`, `GetEngineRevLimitRate`, `GetSpeedKPH`, `GetCurrentGear`, `IsPlayer`) and decodes from their code
  where each number lives (so a game update that only moves a field is followed), picks the player's car by the game's own `IsPlayer` test and
  publishes speed, rpm, the car's own rev limit and gear about 120 times a second. Read only: no write, no hook, no game code runs. The typed
  `rev_limit` is only the fallback. Tests: a stand-in game in `tools/testhost/meters/fake_game` (run 55, `meterstest` cases) and
  `out\gamecheck.exe`, which runs the getter search on the installed executable's file without starting the game (5 of 5 recognised on
  build `43bf8d49b58`). **Not yet run inside the real game**: the Unreal table layouts, the gear numbering (reverse = 10 is known, the rest is
  assumed) and which car `IsPlayer` flags are only confirmed by the owner's first run on the throwaway account; read the `meters:` lines of `mod.log`.
  The screen reader of the original plan (steps 6-9: capture ring, digit learning, calibration window) is no longer needed and is not built;
  it would only come back as a fallback if a game update broke the memory route.
  **Waiting on the owner:** (1) the in-game test on the throwaway account (steps handed over; the `meters:` lines of `mod.log` are the
  next input). (2) the meter settings row in the panel (plan step 5): a layout change, so the design needs the owner's agreement; until
  then everything is set in `settings.ini`. (3) How skins reach players (release zip, install line), and the README: its "never reads
  game memory" line is untrue for a DLL that contains the meters, so its wording is the owner's to decide before any release. The plan is
  `~/.claude/plans/do-i-need-to-fluffy-scone.md` (on the main PC only, and history now: its screen reader was never needed). The branch contains `fix/smooth-motion` (the owner's game test of that is
  still pending) and is not merged.
- **Source grouped by mod (branch `restructure`, 2026-11-18, not merged into main):** the owner
  asked for the repository to be laid out for more than one mod. Files moved only, one folder
  per commit (see "Layout"); after every move the DLL's code section had the same symbols at
  the same addresses as main and the host suite passed (489 of 489). `fix/smooth-motion` was
  rebased onto it, so the owner's next game test covers both. The DLSS branches still use the
  old folders: merge `restructure` into them (git follows the renames) before resuming, and add
  `src\dlss` paths to `build.ps1` as they are. Pushing main publishes the development build,
  so main moves only on the owner's word.
- **Version 0.4.0 (released 2026-11-17 as "Music player 0.4.0", tag `music-v0.4.0`)**: shuffle
  for "My files" after the owner's game test ("Shuffle looks okay"). A new feature bumps the
  minor version (the owner's rule, 2026-11-17: 0.4.0, not 0.3.3); fixes bump the patch.
- **Shuffle (0.4.0, merged into main):** fair shuffle for "My files", the owner's choice
  of 2026-11-15: every song once per round, songs not heard lately first (a song counts as heard
  after 30 s; `P` lines in playlist.tsv), the same artist never back-to-back, the next round made
  while the last song plays so rounds never open with the same song. Button after Repeat, F10,
  `[music] shuffle`. Spotify's Smart Shuffle adds recommended songs; that needs the internet,
  which this mod never uses. Details: `music-engine-playlist-table.md`, `music-panel.md`.
- **Smooth Motion, second fix (branch `fix/smooth-motion`, 2026-11-19, not merged; needs the
  owner's game test):** the owner chose "go straight to the big fix" after the shimmer below. The
  mod now watches swap chains as they are made (`src/core/creation_watch`), and when the game is
  handed another program's layer instead of a swap chain of DXGI's (NVIDIA Smooth Motion's
  `NvPresent64.dll` does that) the frame hook attaches to the layer's own table: the panel is drawn
  in the game's own frame, on the game's render thread, before the layer sees it, and the layer's
  presents of the real swap chain are passed on untouched. Works against the test host's stand-in
  layer (run 47). **Not verified against NVIDIA's real layer**: whether the watch is handed the
  stand-in depends on how NvPresent64.dll sits in DXGI. What the next `mod.log` must show, and
  what each outcome means: `present-probe.md`, "The second fix".
- **Smooth Motion, first fix (same branch):** in the owner's game run of
  2026-11-18 23:22 the fix was active and every present had the panel drawn, and the owner still
  saw some flickering; the cause of the rest is open (`present-probe.md`, the 2026-11-18 entries
  and the proposed second probe). What the fix does:
  the 0.4.0 game runs showed every frame presented by NVIDIA's thread (`NvPresent64.dll`) and
  the panel drawn there while the game draws on its own thread, so the two collided on the
  immediate context (the blink, and a crash risk). With Smooth Motion seen, the panel now takes
  turns with the game under Direct3D's own lock. Details and numbers: `present-probe.md`,
  "Findings so far". The README's "turn Smooth Motion off" tip stays until the game confirms it.
- **Version 0.3.2 (released 2026-11-15, merged into main)**: the owner's decisions
  after the 0.3.0 game run of 15:40 (`design-decisions.md` 14-16): six places, each flush with the
  screen edges (top centre added); a compact one-row panel (`[panel] compact=`); the panel as two
  windows so the bar never moves; times never cut off and centred on the bar's line; other apps
  by a readable name (`src/music/remote/app_names.cpp`; "Chrome", never "Chrome.UserData.Profile1");
  the test's fake media players ignored outside the test host, and `tools\run-host-test.ps1`
  refusing to start while the game runs (the owner's panel had followed a suite's fake players).
  Details: `music-panel.md`, `media-remote-design.md`, `test-host.md` item 15. Later on the same
  branch, for the public release: the marker square only as a test probe
  (`RACING_MASTER_MOD_TEST_MARKER`), minimal mode `mode=keys` (global hotkeys, no window
  procedure takeover), display mode removed, `stage` plain on/off, the game-music mute removed
  (it had no effect in the game; do not re-add it), a 250 ms fade on pause, stop and song
  change (`music-engine.md`, "Fades"), "Same volume for every song" (`even-volume.md`: each
  song measured once with EBU R128 on a background thread, played at -14 LUFS, on by default),
  a volume slider on the compact panel, and the README rewritten short with Chinese first. Suite
  462/462 (2026-11-15). Merged into main only after the owner's game test (the owner's choice).
- **DLSS (paused):** branches `dlss/capture` and `dlss/plugin`, unmerged. `dlss/plugin` ends in a
  WIP checkpoint (6ff77f9) holding what used to be uncommitted in its old worktree folder.
- **Version 0.3.1 (branch `fix/0.3.1`, merged into main; test host only)**: the fixes for what the
  owner's 0.3.0 game runs of 2026-11-15 showed. The final music save at a normal close (window
  procedure passes the close to the worker, bounded 0.5 s wait after `WM_DESTROY`) and a save of
  the place every 10 s (`integration.md`, "Shutdown"); the panel at the bottom centre by default
  with the list growing upward (`music-panel.md`); the mod draws only on the thread that presents
  the game's frames (NVIDIA Smooth Motion presents from more than one); a Smooth Motion log line and the opt-in
  `[debug] present_probe` (`present-probe.md`); one blank line between `settings.ini` sections.
  After two adversarial reviews of the branch: `settings.ini` swapped in with one rename (it could
  go missing when the process ended mid-save), a failed `[music]` save retried, the one-thread
  drawing rule above (the first draft's try-lock still let a driver thread draw on the game's
  context), the probe per thread and for callers in no module, whitespace-only lines as blank in
  the panel's joins, the status lines above a bottom-anchored bar. Each fix has a check that
  failed before it. 46 hidden runs, 387 checks. **Not in the real game yet**: the owner's in-game
  test steps for 0.3.1 (Smooth Motion off, then on with `present_probe=1`) go with the branch.
- **0.3.0 ran in the real game on 2026-11-15 (throwaway account):** facts from its `mod.log` and
  the owner: twice, closing with the window's X ended the process before the 0.3.0 window watch
  fired (no final save; the list was intact next start), the top-right panel covered the diamond
  counter, with Smooth Motion on the hook saw 120 presents/s (game capped at 60) and the panel
  blinked as a whole (off: steady; no fault in about 8 min), and `settings.ini` lost the blank
  line before `[music]`.
- **Version 0.3.0 on main (integrated on branch `integrate`, fast-forwarded to main on
  2026-11-15), test host only.** The music panel (`src/music/panel`), the music engine (`src/music/engine`) and the media remote
  (`src/music/remote`) are wired into one `version.dll`: 44 hidden runs, 344 checks in
  `tools\run-host-test.ps1`, including two end-to-end runs (40 "My files", 41 "Other app" against
  the silent fake player). How the parts are wired: "How the parts are wired" below and
  `docs/agent-notes/integration.md`. **Not in the real game yet**: the owner tries it on the
  throwaway account (steps were handed over with the integration); `mod.log` from that run is the
  next input.
- **Loader 0.2.0** (inside 0.3.0): forwards the 17 real `version.dll` functions, wakes up only
  inside `g112-Win64-Shipping.exe` (or `testhost.exe` with the test flag), hooks
  `IDXGISwapChain::Present`/`Present1`, binds to the game's one swap chain, and writes
  `%LOCALAPPDATA%\RacingMasterMod\mod.log`. Its marker square left the product in 0.3.2 (the
  owner: the loader had proven itself in three game runs); the host tests that look for it turn
  it on with the `RACING_MASTER_MOD_TEST_MARKER` environment variable.
- **0.2.0 ran in the real game on 2026-11-14 (23:55-23:58, throwaway account):** steady 60 fps,
  no fault, and the game's own log shows a normal exit request. 0.2.0 logged nothing about window
  changes, so whether the owner's resize / mode-switch / alt-tab steps happened cannot be told
  from that log; 0.3.0 adds a "game window:" line for exactly that (integration.md). 0.2.0
  applies the loader review (`docs/agent-notes/loader-hardening.md`) and its follow-up.
- **Loader 0.1.0 verified in the real game (2026-11-14, throwaway account):** the game loads the
  DLL, the launcher leaves the file in place, the marker shows on the login screen, about 60 fps.
  Swap chain: 2558x1360, DXGI format 24 (R10G10B10A2_UNORM), 2 buffers, swap effect 4
  (FLIP_DISCARD), windowed. The game's own log shows no reaction. This does not rule out a ban
  issued later.
- **Media remote built and verified in the test host only** (`src/music/remote`, branch
  `music/remote`, 2026-11-14): reads Windows media sessions and sends play, pause, stop,
  next, previous and loop to other apps, tested against a silent fake player (runs 15-22 of
  `tools\run-host-test.ps1`). Whether it works from the elevated game is open
  (`docs/agent-notes/media-remote-elevated-game.md`).
- **Music engine built and tested silently** (branch `music/engine`): `src/music/engine`,
  MP3/FLAC/WAV/OGG/Opus/M4A, gapless, playlist and settings saved crash-safe, drop-in folder,
  file picker. `tools\run-host-test.ps1` run 23 (`out\musictest.exe`) checks it with no sound and
  no window.
- **Music panel built on branch `music/panel` (2026-11-14), merged with the engine on branch
  `integrate` (2026-11-15).** Dear ImGui 1.93.0 drawn from the Present hook, window-procedure
  subclass for clicks and hotkeys, the bar / list / settings row, English and a DRAFT Traditional
  Chinese table. Runs 25-38, PNGs in `out\screens`; end-to-end PNGs in `out\preview\integrated`.
  See `docs/agent-notes/music-panel.md` for what is verified and what is not.
- **In design:** DLSS (verified design briefs in `docs/agent-notes/local/design/` of the main
  repository).

## Order of work

1. Loader test in the real game (the owner, throwaway account). Read `mod.log` afterwards.
2. In-game music panel: Dear ImGui drawn from the Present hook; local files (MP3, FLAC, WAV,
   OGG) and remote control of other players through Windows media sessions; play, pause, stop,
   skip, loop one, loop all; English and Traditional Chinese.
3. DLSS 4.5 Super Resolution / DLAA through NVIDIA's official DLSS SDK on Direct3D 11,
   replacing the engine's TAA pass.
4. DLSS 5, only from NVIDIA's official release, only after step 3 works.

## Rules that must not be "fixed" away

- **Small, logical commits, one concern each.** Every commit builds with `build\build.ps1` and
  passes `tools\run-host-test.ps1`; tests land with the code they test. Each piece is committed
  the moment it builds and passes, never split out of finished work afterwards. Feature work
  happens on a branch, switched to in this one folder: **no git worktrees** (the owner,
  2026-11-15: "why separate working folders when not needed"; the old `../racing-master-mod-wt/`
  folders were removed, their branches kept). Work-in-progress checkpoints are
  replaced by logical commits before merging; pushed history is never rewritten. Subagents
  that commit are told this rule explicitly.
  **Exception for moves (the owner, 2026-11-18):** a commit that only moves or renames files,
  with the include paths, build lists and docs that name them, needs the build and a check
  that the DLL's code is unchanged; the full suite runs once, on the last commit of the series
  (the restructure ran the 4-minute suite after each of five moves and learned nothing from
  it). The check: keep `out\version.map` from before the first move and compare the lines of
  the code section (`0001:`) after each build, with the per-file hash in unnamed-namespace
  names (`?A0x` and eight hex digits) blanked: same symbols, same addresses. Read-only data
  may shift when a source path inside a message changes length.
  **Meters-only commits (the owner, 2026-12-03):** a commit that changes nothing outside
  `src\meters`, `tools\testhost\meters`, `skins` and docs runs `tools\run-host-test.ps1 -Scope meters`
  (meterstest and runs 48-56c) instead of the whole suite. The whole suite still runs before any
  merge, push or release, and for any commit that touches the loader, `src\core`, the music
  player, the test host itself or the build. Reason: three small meters commits each re-ran the
  music, panel and media runs (about 25 minutes each) that no meters change can affect.

- **No anti-cheat bypass, ever.** No hiding the module, no unhooking the game's checks, no
  injector that opens the game process from outside. If the game blocks the DLL, stop and
  tell the owner. This was promised to the owner and is stated in the README.
- **No leaked or unofficial NVIDIA binaries.** Only the public DLSS SDK. The community
  "DLSS 5 one-click" tools use a leaked build; do not build on them.
- **Never test in the real game on the owner's main account**, and never copy the DLL into the game
  folder yourself. Hand the owner the exact steps instead.
- **Never touch the running game process from outside** (no attaching, no injector, no memory reads by a tool of
  mine). Analysis of the game is read-only and on disk. Exception by the owner's decision of 2026-11-27: the **meters**
  code inside `version.dll` may read the game's memory (`src/meters/`); nothing else in the DLL may, and the music
  player's promise of no game memory is unchanged.
- **The mod stays dormant outside the game.** `UniCrashReporter.exe` and other programs in the
  game folder also import `version.dll`; they must get plain forwarding and nothing else. That
  is why `version.dll` statically imports **KERNEL32 only**; everything else is delay-loaded.
  `build.ps1` fails if any other DLL appears in the import table, if the import dump did not
  list KERNEL32 at all (an empty dump must not pass), or if the delay-load list differs from
  `$delayLoads` in `build.ps1` (today USER32, ole32, SHELL32, MFPlat, MFReadWrite, d3dcompiler_47;
  each must be there, which also proves the music engine and the panel are still linked in). Every system DLL a later feature
  needs gets its own `/DELAYLOAD:` line and an entry in that list, or is loaded with
  `LoadLibraryW` from the worker thread. `tools\run-host-test.ps1` checks a bystander program.
  Media Foundation must stay delay-loaded: Windows "N" editions lack it, and a normal import
  would stop the game from starting there.
- **No start-up constructors in the mod's own code** (build gate 3: no `??__E` symbol from our
  objects in `version.map`). Anything like that runs inside every program that loads the DLL.
  Use function-local statics or constant initialisation; the music engine object is created on
  first use and never destroyed.
- **Third-party C is compiled with `/DNDEBUG`** (a live `assert()` shows a message box and ends
  the game) and never with opus's `ENABLE_HARDENING`/`ENABLE_ASSERTIONS` (they call `abort()`).
- **Nothing is held across frames** that would block the game's `ResizeBuffers` (no cached
  back buffer references). Everything the per-frame code acquires goes into `FrameRefs`
  (`src/core/frame.h`), never into a local below the guard.
- **The helper window stays an ordinary top-level window** (`dxgi_probe.cpp`). The review
  offered a message-only window (not enumerable); the owner has not chosen that, and the
  "no hiding" promise argues against it. The hook works identically either way.
- **The README is split by mod (the owner, 2026-12-01):** `README.md` is a short landing page (a link per mod, the account-risk warning, build, licence; since 2026-12-03 no mod's details, downloads or screenshots, the owner's call), `docs/music-player.md` and `docs/meters.md` are one page per mod, each Chinese first and English below. A new mod gets its own page and a row in the landing table. The Chinese was rewritten from the idea (the owner found the first text unnatural); do not translate it back from the English. The meters page describes the `pro` skin, which only exists in the hud release after the owner's next game test; do not push main with it before that release is agreed.
- The README must keep the account-risk warning at the top, in both languages. Chinese is
  written by hand as Traditional Chinese for Taiwan/HK players, never machine-translated.
  Since 0.3.2 (the owner): Traditional Chinese first, short and plain, only what players need;
  no status or progress section, no "what it does / never does" list (one plain line instead),
  no developer detail beyond a two-line build note. Screenshots go in `docs/screenshots/` with
  the player ID and in-game name pixelated before they are committed.

## Commands

```powershell
powershell -ExecutionPolicy Bypass -File build\build.ps1          # out\version.dll, testhost.exe, bystander.exe, musictest.exe, meterstest.exe, gamecheck.exe
                                                                   # and three DLLs, each named version.dll in a folder named for what it holds: out\all (music + meters,
                                                                   # the same as out\version.dll), out\music (no meters), out\hud (meters only, no hook at all).
                                                                   # The owner copies from out\<name>\. docs/agent-notes/builds.md.
powershell -ExecutionPolicy Bypass -File tools\run-host-test.ps1  # hidden runs, 1123 checks (2026-12-22), exit 0 = pass (about 30 min)
powershell -ExecutionPolicy Bypass -File tools\run-host-test.ps1 -Scope meters  # meterstest + runs 48-56c only, for meters-only commits (see the rules)
python -I tools\frame-pacing.py <frames-*.csv>                                   # a frame list's spacing ([debug] frame_list=1)
python -I tools\match-presentmon.py <frames-*.csv> <presentmon.csv>               # the frame list against PresentMon's list of the same race
python -I tools\count-blinks.py <ffmpeg.exe> <recording.mp4> <out.txt> [crop]     # frames of a recording with the gauge's print missing (numpy)
```

The test script refuses to start while the game runs (exit code 3): its fake media players are
visible to every program on the PC, the game's panel included (`test-host.md`, item 15). Never
run a build or a suite while the owner plays, and only one at a time.

The test script copies the panel screenshots to `out\screens\*.png` (bar, list, settings row,
"Other app", each text size, English and draft Chinese, four resolutions, minimal mode, after a
fault). Look at them with the Read tool after any panel change; the owner reviews the Chinese there.
The two end-to-end screenshots (the engine's songs with the marker; "Other app" with the fake
player) go to `out\preview\integrated\`.

`build\fetch-deps.ps1` downloads the Windows SDK (Microsoft NuGet packages, SHA-256 pinned in
the script) into `.deps\`, the music libraries: miniaudio 0.11.26, stb_vorbis 1.24, libogg
1.3.6, opus 1.6.1, opusfile 0.12, and libvorbis 1.3.7 (test program only), each pinned to one
SHA-256, and Dear ImGui 1.93.0 (13 files from the tagged source tree, each SHA-256 pinned;
staged in `imgui-1.93.0.partial` and renamed only when every file matched). Licences and the
notices that must ship with the DLL: `THIRD_PARTY.md`. The Xiph libraries are built once into
`out\obj\xiph.lib` (and `vorbisenc.lib` for the tests); a stamp file rebuilds them when the
recipe changes. With `-MsvcCrt` it also
downloads the Visual C++ runtime headers and libraries; `build.ps1` asks for that automatically
when Visual Studio has the compiler but no
headers. The build also writes `out\version.pdb` and `out\version.map` for turning a fault
offset from the log into a source line. **Never ship the PDB next to the DLL.**

**GitHub Actions and releases** (owner's request, 2026-11-15: release the music player and the DLSS
plugin as separate downloads). `.github/workflows/build.yml` builds with every gate on each push
and keeps `version.dll` as a 7-day artifact; it does not run the host test (Direct3D output and
media sessions are not dependable on GitHub's server runners), so the local suite stays the gate
before every commit. `.github/workflows/release-latest.yml` runs on every push to **main**: build, then replace a single
rolling **prerelease** tagged `dev-build` ("Development build (main)", asset
`racing-master-music-player-dev.zip`, never marked Latest) with the zip + SHA-256, so there is
always one downloadable DLL of the newest main without a manual tag (this is the owner's request,
2026-11-15: "build automatically when main is pushed"); `build.yml` therefore ignores main to
avoid building it twice. Until 2026-11-15 it was tagged `latest` and titled "Latest build
(main)": the owner found that confusing next to GitHub's green Latest label, and the workflow
still deletes that old one. `.github/workflows/release-music.yml` runs on a `music-vX.Y.Z` tag:
build, refuse if the DLL's FileVersion is not X.Y.Z, zip `version.dll` +
`docs/release/INSTALL-music-panel.txt` (as INSTALL.txt, both languages) + LICENSE +
THIRD_PARTY.md as `racing-master-music-player.zip` (no version in the name on purpose: the
music page's download link (`docs/music-player.md`) is `releases/latest/download/racing-master-music-player.zip`), attach it
and its SHA-256 to a release titled "Music player X.Y.Z" (the owner's name for it, 2026-11-15)
and mark it Latest. The DLSS plugin gets its own workflow and `dlss-v` tags when it exists. A
`music-v` tag publishes a stable release: only on the owner's say-so (music-v0.3.2 was approved
on 2026-11-15, music-v0.4.0 on 2026-11-17). Before tagging, set the version in
`src/loader/version.rc` (both numeric and string fields), `kVersion` in `src/core/worker.cpp`
and the version check in `tools/run-host-test.ps1`. The `dev-build` prerelease updates on its own with every main push, so merging
to main makes an unreviewed build downloadable — keep that in mind before pushing. README
screenshots live in `docs/screenshots/` (player ID and in-game name masked before commit; the
ID shows faintly even through the panel's background, so check a contrast-boosted copy).

Both scripts run from the repo root. To inspect the DLL's imports by hand use the MSVC linker as
dumpbin: `link.exe /DUMP /NOLOGO /IMPORTS out\version.dll` (the fetched SDK has no `dumpbin.exe`).

## Settings

Two files, both optional, same `[mod]` key (`stage`: 0 off, 1 on, the default; an older file's 2 is read as on; the loader-only stage and `marker_seconds` were removed for the public release). The music
engine keeps its own `[music]` section in the first one (volume, loop, pause_when_game_unfocused,
current, position_ms, even_volume) and rewrites only that section, in UTF-8, keeping the `[mod]` lines; the
loader skips `[music]` without logging "changed nothing". While a song plays, `current` and
`position_ms` are saved every 10 s, and only when they changed (`music-engine.md`).

1. `%LOCALAPPDATA%\RacingMasterMod\settings.ini` (no administrator rights, survives game updates)
2. `racing-master-mod.ini` next to `version.dll` (overrides 1 when present)

The reader (`src/core/settings.cpp`) accepts UTF-8 with or without a byte order mark and
UTF-16 with one in **either byte order** (all five encodings Windows Notepad offers), CR LF, LF
or CR-only line endings, `;`/`#` comments, digits-only numbers. Keys before the first `[heading]`
count as `[mod]`, so a file that is just `stage=0` works. A missing file means defaults. A file
that is present but unreadable, or a `stage` that is not 0 or 1 (2 is read as 1), switches the mod **off** with
a log line that quotes the value (fail-closed). A file whose lines were all ignored (only a
heading other than `[mod]`, no `key=value` lines) is applied as empty but gets a log line saying
so and naming `[mod]`; it does not switch the mod off. `GetPrivateProfile*` is not used: it
misses a section after a BOM and turns `-1` into 4294967295.

The music panel adds two sections (a bad value keeps the default and gets a log line quoting it;
it never switches the mod off):

```ini
[panel]
mode=on              ; off | on | keys   (keys: drawn, F5-F9 as global hotkeys, not clickable, the game
                     ;                     window procedure is never replaced - the smallest footprint)
language=auto        ; auto | en | zh-TW    (auto: Windows UI language zh-TW, zh-HK or zh-MO -> Chinese)
text_size=medium     ; small | medium | large  (never pixels)
pause_when_unfocused=0
source=my_files      ; my_files | other_app
corner=bottom-centre ; top-left | top-centre | top-right | bottom-left | bottom-centre (default since 0.3.1)
                     ; | bottom-right; bottom-center and top-center also read. Stored as UiCorner (settings.h):
                     ; the corners 0-3 as in 0.3.0, bottom centre 4, top centre 5 (0.3.2). Every place is flush
                     ; with the screen edges it touches (0.3.2). At the bottom the list and settings row open
                     ; above the bar.
compact=0            ; 1 = the compact panel: one row (previous, play/pause, next, song, times, a short
                     ; time line, the button back to the full panel). 0.3.2; the panel writes it back.
[keys]
panel=Insert         ; the owner's choices; [Ctrl+][Shift+][Alt+]Name, or none
stop=F5
previous=F6
play_pause=F7
next=F8
loop=F9
media_keys=1         ; the keyboard's media keys, only while "My files" is the source
[debug]
present_probe=0      ; 1 = the present probe (0.3.1, docs/agent-notes/present-probe.md): a block of
                     ; "present probe" lines in mod.log every 30 s. Diagnostic for the owner's runs only.
d3d11_probe=0        ; 1 = the d3d11 probe (2026-12-13, src/core/d3d11_probe.h; hud build with [meters] display=frame only, once Smooth
                     ; Motion is seen): log-only hooks in Direct3D 11's immediate context table record how NVIDIA's layer takes the
                     ; game's frame ("d3d11 probe" lines every 30 s). Diagnostic for the owner's runs only (present-probe.md).
signal_after_draw=1  ; 1 (default) = with NVIDIA Smooth Motion seen, the meters' and the panel's drawing is followed by a fence signal of
                     ; the mod's own on the presenting context (frame_draw.cpp, 0.7.1 candidate fix for the blink; present-probe.md, "The game
                     ; runs of round 3"). 0 = as before 0.7.1, for comparing recordings; one log line says it is off. It made the
                     ; blink worse by eye (2026-12-13): the owner's settings have 0; its default or its removal is still to decide.
frame_list=0         ; 1 = every present the frame hook sees, with three performance-counter times, the swap chain, the thread and what the
                     ; mod did, written to frames-<date>-<time>.csv beside mod.log (src/core/frame_list.h, at most 200 MB; run 56h).
                     ; Compare with PresentMon's list (tools\match-presentmon.py) and see the spacing (tools\frame-pacing.py). Diagnostic.
draw_delay_us=0      ; 0 to 8000: the frame thread busy-waits that long before the mod draws into a game frame (present_hook.cpp, the
                     ; owner's test of 2026-12-13/15; 2 ms did not help, 5 ms made the blink worse). Test switch; run 56h uses 2000.
wait_for_draw_us=0   ; 0 to 8000: with Smooth Motion seen, after drawing the frame thread waits until the card has finished the meters (at
                     ; most this long) before passing the frame on, with a "draw wait:" line every 30 s (frame_draw.cpp; 2026-12-15:
                     ; none late, still blinking). Test switch; run 56i.
swap_chain_buffers=0 ; 0, 3 or 4: swap chains for a window (flip model, at least 320x200) asked for with fewer buffers are made with this
                     ; many (creation_watch.cpp, the owner's choice of 2026-12-16 for the blink; run 56j). Not yet run in the game.
[meters]
mode=off             ; off | on (default off). The meters (src/meters) are drawn through the panel's frame, so
                     ; they stay off, with one log line saying why, when [panel] mode=off.
skin=                ; the name of a folder under %LOCALAPPDATA%\RacingMasterMod\skins (plain name, no path; a bad one
                     ; is refused with a reason). Empty: none chosen, the log says how to choose one.
demo=0               ; 1 = the skin follows a made-up drive (src/meters/demo_source.h) instead of the player's car read from
                     ; the game's memory (the default). For skin makers; the log says it is on.
display=auto         ; auto | window | frame. window (the game's default since 2026-11-29): the skin is drawn by a thread of its own into a transparent,
                     ; click-through window above the game window (src/meters/window): nothing goes through the game's frames, so NVIDIA Smooth Motion
                     ; cannot flicker it. frame: drawn into the game's own frames (for streaming and recording, and exclusive full screen, where a
                     ; window is not seen): through the panel's frame in the all build, through src/meters/frame in the hud build, which installs the
                     ; creation watch and the frame hook only then (0.5.0, the owner, 2026-12-04, meters-in-frame-option.md). The test host's default
                     ; is frame (the all build); in the hud build auto is window.
corner=bottom-right  ; the same six places as [panel] corner (default bottom-right since 2026-11-29)
scale=100            ; 25 to 400: the skin's size in percent of its design size
margin=24            ; 0 to 500 pixels from the screen edges the place touches
capture=0            ; 1 = the flight recorder (src/meters/gamemem/flight_recorder.h, docs/agent-notes/meters-capture.md): raw windows of the player's car memory,
                     ; four times a second while driving, into %LOCALAPPDATA%\RacingMasterMod\capture\*.bin (read only, at most 96 MB). A diagnostic for the owner's runs only.
hotkeys=on           ; on | off (the owner, 2026-12-02): Ctrl+Shift+S next skin (every folder of skins\ with a skin.ini, sorted, wrapping round), Ctrl+Shift+G / B / T / P hide or show the G meter, the
                     ; boost gauge, the tyres, the power and torque (the elements whose requires= has that bit). Session only, nothing is saved. Polled with GetAsyncKeyState on the meter
                     ; window's thread while the game window is in front (no keyboard hook; window display only, so not display=frame); never in the test host.
boost_unit=bar       ; bar | psi (the owner, 2026-12-01): the boost gauge is numbered in bar (0 0.5 1.0 ...) or psi (0 6 12 ... 30); a skin may give a second face
                     ; picture for it (`picture_psi=` on an image element) so its unit word changes too. The needle follows whichever range is chosen.
rev_limit=0          ; 1000 to 40000: the car's rev limit in rpm, a fallback for when the game's own cannot be read (0 = none: a
                     ; tachometer with unit=rpm then stays hidden and the log says what to write)
```

The panel writes `language`, `text_size`, `pause_when_unfocused`, `source`, (since 0.3.1)
`corner` and (since 0.3.2) `compact` back to the per-user `settings.ini` when the player changes them (`src/music/panel/ui_settings.cpp`: own thread, every
other line kept, written to `settings.ini.new` and swapped in). It never writes the ini beside the DLL.
The engine's I/O thread rewrites `[music]` in the same file, so **both writers hold
`SettingsFileLock`** (`src/core/settings_file_lock.h`) from reading the file until the new copy is
in place, and log only after letting go. A new writer of `settings.ini` must take it too. Neither writer replaces a
`settings.ini` it could not read (held by another program, or larger than that writer reads: 16 KB
for the panel, 1 MB for the engine):
writing only its own section would drop the others, so it leaves the file as it is and logs why.
Both writers keep exactly one blank line between their own section and the ones around it, and
treat a line of only spaces or tabs as blank (0.3.1;
0.3.0 wrote "mode=on\r\n[music]" when `[music]` was last, and the panel put missing keys after the
blank line ending `[panel]`). They differ in what else they keep: the **panel's writer** copies
every other line byte for byte (its own line ending, a byte order mark if the file had one) and
uses CR LF only for the lines it adds; the **engine's writer** (`WriteMusicSection`) rewrites the
whole file as UTF-8 without a byte order mark and joins every kept line with CR LF. Musictest case
420 and run 38 check the joins. The engine swaps `settings.ini` in with a single rename and keeps no
backup of it (`music-engine.md`; nothing reads a `settings.ini.bak`).

`settings.ini` (any letter case) **next to `version.dll` is not read**: the owner put one there
once and it was silently ignored. `ReadSettings` now logs one line naming it as ignored, with the
full paths of `racing-master-mod.ini` beside the DLL and the per-user `settings.ini` (run 42).

## Layout

**One folder per mod** (the owner, 2026-11-18: the repository is "Racing Master Mod", not one
mod, so the source is grouped by topic). What every mod shares is in `src/loader/` and
`src/core/`; everything of the music player is under `src/music/`; the meters are `src/meters/`;
DLSS arrives as `src/dlss/`
when its branch merges. A new mod gets `src/<name>/` and its test files `tools/testhost/<name>/`.
The restructure moved files only: `src/core/worker.cpp` and `src/core/present_hook.cpp` still
call the music player by name, and all mods are still linked into the one `version.dll` (the
game folder has room for one). Object files are named by file name alone in `out\obj`, so two
source files must not share a name, whatever their folders. Until 2026-11-18 the folders were
`src/music` (now `src/music/engine`), `src/ui` (`src/music/panel`), `src/remote`
(`src/music/remote`) and `src/third_party` (`src/music/third_party`); older commits, branch
names and the notes in `docs/agent-notes/local/` use those names.

- `src/loader/` — `version.dll` stand-in: `dllmain.cpp` (decide and start the worker, nothing
  else), `proxy.cpp` (table of the 17 real functions), assembly forwarding stubs, export list,
  version resource.
- `src/core/` — `log` (UTF-8 log, no flush, dated archives, `mod.<pid>.log` fallback),
  `settings`, `vtable_patch` (the only place that writes into a foreign function table),
  `dxgi_probe` (finds DXGI's swap chain table with a throwaway device), `creation_watch` (notes
  every swap chain as it is made, from the mod's start, and hands another program's layer to the
  frame hook), `present_hook` (hook,
  swap chain binding, fault guard, counters), `frame.h` (`FrameRefs`), `worker` (start-up
  order, watchdog, periodic status line, the NVIDIA Smooth Motion line), `game_close` (the close
  messages the window procedure hands to the worker, and the bounded wait for the final save),
  `layer_search` (2026-12-05: looks in the process's memory for a driver's layer the creation watch did not see; log only),
  `present_probe` (the `[debug] present_probe` diagnostic: interlocked tables on the presenting
  threads, the block written by the worker).
- `src/music/engine/` — the music engine (`docs/agent-notes/music-engine.md`): `player.h` is the
  public interface the panel codes against, `picker.h` the file dialogs, `player.cpp` the threads
  and playback, `audio_output` the ring/callback/device, `source*.cpp` one file per decoder
  family, `playlist_logic.h` the state machine, `playlist_store` the file formats, `testing.h`
  test-only hooks.
- `src/music/remote/` — remote control of other music apps through Windows media sessions.
  `remote.h` is the panel's interface (plain types; `Snapshot` with a `Message` id for
  translation); `remote.cpp` is the only file that includes the WinRT ABI headers;
  `app_names.cpp` turns Windows' app ids into the names the panel shows (also linked into
  `musictest.exe`, cases 800-801). See
  `docs/agent-notes/media-remote-design.md`.
- `src/music/panel/` — the music panel. `overlay` (start-up, per-frame sequence inside a swapped device
  context state, input feed, fault latch, test layout file), `panel` (the only file that calls
  ImGui widgets: bar, list, settings row, notices, what hotkeys do), `input_wndproc` + `input_queue.h`
  (window-procedure subclass, lock-free hand-off), `hotkeys`, `fonts` (mapped Windows fonts),
  `scale`, `strings.h` (every visible word; Chinese column is a DRAFT), `ui_settings` (writes
  `[panel]` back), `imgui_errors` (assert and error policy), `imconfig_mod.h`, `media_api.h` (the
  panel's one include for the music engine and the media remote), `other_app` (the panel's way to
  the media remote, with an example app in the test host). The stand-in music player the panel
  was first built against (`src/ui/standalone/`, in the panel's old folder) was removed once the
  panel ran on the engine.
- `src/music/third_party/` — the one translation unit each for miniaudio and stb_vorbis.
- `tools/testhost/` — `testhost.cpp`: Direct3D 11 program with a never-shown window that stands
  in for the game (game layout, worker render thread, checks T1-T8; `media` mode for the remote; `panel`
  mode with the scripts `shots`, `shot1`, `resize`, `fault`, `display`, `input`, `panel-off`, and the
  end-to-end `integrated` and `other-real`);
  `bystander.cpp`: a kernel32-only console program that must see plain forwarding and nothing
  else. Both are shared by every mod.
- `tools/testhost/fake_layer.cpp` — a stand-in for a driver's layer between the game and its
  frames (NVIDIA Smooth Motion's shape): answers the host's request for a swap chain with an
  object of its own, hands out a hidden back buffer, and shows every frame twice through the real
  swap chain from its own thread (run 47). Nothing of NVIDIA's is used.
- **Three builds** (the owner, 2026-11-29; `docs/agent-notes/builds.md`): `build.ps1` links `out\all`, `out\music` and `out\hud`. `worker.cpp` built with
  `/DRMM_NO_METERS` is the music build; `src/core/worker_hud.cpp` replaces `worker.cpp` in the hud build (no music, no panel, no Present hook, no creation
  watch, no window procedure; the meter window finds the game window itself) and `meters.cpp`/`meter_window.cpp` are rebuilt there with `/DRMM_HUD_ONLY`.
  Each variant has its own delay-load list in gate 1 (hud: USER32, d3dcompiler_47). Releases: `music-v` tags carry `out\music`, `hud-v` tags
  (`release-hud.yml`) carry `out\hud` and are never marked Latest (the music page's download link depends on that). Tests use `out\version.dll` (all);
  run 56c loads the hud DLL.
- `src/meters/` — the meters mod (`docs/agent-notes/meters-research.md`): `meters.h/.cpp` start it from the
  worker after the panel (`MetersStart`), `telemetry.h` is the reading type (`Reading`: speed, rpm fraction,
  gear, which fields are valid) and `Channel`, a lock-free one-writer channel (sequence counter around plain
  words; no lock, no allocation, safe for the frame thread), `demo_source` a made-up drive that is a pure
  function of time (six gears, 40 s lap), `skin.h` + `skin_parse.cpp` + `skin_load.cpp` the skin
  format (a folder with `skin.ini` and PNGs; every mistake is reported with its line, in plain words;
  fatal problems stop the skin, notes do not; strict limits on sizes and memory; picture names stay
  inside the skin's folder; `docs/agent-notes/meters-skins.md`), `third_party/stb_image_impl.c` the PNG
  decoder (PNG only, from memory), `skin_draw.cpp` the drawing: it registers with the panel's frame as an
  `OverlayClient` (`src/music/panel/overlay.h`: device changed, wants a frame, draw), uploads each picture to the GPU
  once per skin and device on the frame thread, and draws dials (a needle turned about its pivot), digit atlases and
  bars with ImGui's background draw list (behind the panel, never clickable). A skin shows only while there is a
  reading (the demo, later the screen reader): no reading, no ImGui frame, no cost. Planned inside it: `readout` (reads the game's
  meter from the back buffer: capture ring, digit and arc matching, calibration), `skin` (skin folder
  loader, stb_image PNGs, drawing through the panel's ImGui frame) and a telemetry type shared by
  the demo and the screen reader. Its tests are `tools/testhost/meters/` (`meterstest.exe`, run 48: pure logic, no GPU).
- `src/meters/gamemem/` — reading the player's car from the game's memory (`docs/agent-notes/meters-memory.md`): `memread` (guarded reads,
  PE sections), `car_decode` (recognises the getters' instructions: where each number lives, from the game's own code), `ue_reader` (the name
  pool and object array found by shape in the executable's data, layout calibrated against Object/Class/Struct/Field), `car_source` (finds the
  getters through the table of native functions, the car class through its function objects, the player's car through `IsPlayer`; the thread
  that publishes to the channel). Everything read only; nothing here runs game code or writes. Tests: `meterstest_decode.cpp` (the real
  instruction bytes of build `43bf8d49b58`), `meterstest_gamemem.cpp` + `fake_game.cpp` (a stand-in game: table shapes, getters with other
  offsets, a decoy table entry, AI and player cars), run 55, and `gamecheck.cpp` (`out\gamecheck.exe`: the getter search on the installed
  game's file; run it after every game update).
- `src/meters/window/` — the meter window (`meter_window.cpp`, `docs/agent-notes/meters-window.md`): its own thread, its own Direct3D device and Dear ImGui
  context (the current ImGui context is per thread since 2026-11-29, `imconfig_mod.h`; the panel sets its own at every frame), the picture rendered off screen,
  read back and handed to `UpdateLayeredWindow` (no swap chain is made). gdi32's five functions are looked up with `GetProcAddress` (the build allows
  kernel32 as the only static import). Hidden unless the game's window is in front and there is a reading.
- `skins/` — the sample meter skin `normal` (since 2026-11-30 the only one; it replaced `classic` and `sport`; PNGs and `skin.ini`; each tachometer has four scales picked by `rev_limit_range`, see `meters-skins.md`), made by `tools/make-sample-skins.ps1` with System.Drawing:
  remake them with that script, never by hand-editing the PNGs. Original art only (nothing of the game's). Runs 53-53f load
  them at several rev limits and save screenshots (`out/screens/meters-*.png`) for the owner to look at.
- `tools/testhost/music/` — the music player's test files: `fake_player.cpp`, a silent media
  session the remote tests command (linked into `testhost.exe`), and `musictest*.cpp`, the silent
  music engine tests built into `musictest.exe` (`docs/agent-notes/music-tests.md`).
- `build/` — build and dependency scripts. No CMake, no solution file.

## Threads and what each may do

| Thread | Runs | May do | Must not do |
|---|---|---|---|
| Loader (under the loader lock) | `DllMain` | read exe name and one environment variable, load the real `version.dll`, `CreateThread` | wait, log, read files |
| Worker (`ModThread`) | start-up, settings, `PanelStart`, starting the music parts, hook install, watchdog, periodic log, watching the game window (every 250 ms, and at once when the window procedure reports a close) and the final music shutdown | file I/O, `user32`, device creation, sleeping, `Player::Start`/`Shutdown`/`SaveNow` | touch the game's device context or swap chain |
| Game's present thread | `HookedPresent` -> `GuardedOnFrame` -> `PanelOnFrame` | Direct3D on the swap chain it was handed, ImGui, popping the input queue, calling the players (quick calls only), atomics, a one-off log line | file flushes, sleeping, periodic logging, waiting on a lock the worker holds during slow work |
| Game's window thread | `PanelWndProc` (subclass) | atomics, pushing the input queue, `PostCommand`, `Player::OnGameFocusChanged` (posts to the engine under its command lock, held for one `push_back`), `SetEvent` for a close, and one wait of at most 500 ms after the game's `WM_DESTROY`/`WM_ENDSESSION` for the final save | ImGui, Direct3D, files, other locks, per-message logging, any other wait |
| Panel settings writer | `WriterThread` in `ui_settings.cpp` | read and rewrite `settings.ini` under `SettingsFileLock`, log after releasing it | anything else |
| Any game thread | forwarding stubs | jump | anything else |
| The thread that makes a swap chain | `HookedCreate`/`HookedCreateForHwnd` (`creation_watch.cpp`) | call the original, note the result in a fixed table, `PatchSlot` on a layer's table | log, allocate, wait (the worker writes the lines) |
| Media (`MediaThread`, created by `Remote::Start`) | every WinRT call, session reading, commands | COM in the multithreaded apartment, waits with deadlines, logging | leave the apartment in the game (`RoUninitialize` is test host only) |
| Windows' COM threads | media change notices | set an event and return | anything else |
| Frame / panel code | `GetSnapshot`, `Play`, `Pause` ... | copy the snapshot, queue a command | call WinRT, wait for the media thread |
| `rmm-player` (music, once started) | commands, decoding into the ring, the device, the snapshot | file reads of the music | tag reads, scans, saves |
| `rmm-io` (music) | folder scans, tags, crash-safe saves | file I/O | the ring or the device |
| miniaudio device thread | the audio callback | copy, gain, atomics | locks, allocation, system calls |

The frame thread may call every `music::Player` method: each only posts a command (Pause, Stop
and SetVolume also store one atomic), and `GetSnapshot` holds a lock only for a few assignments.
The panel reads the engine through `CurrentSnapshot()` in `panel.cpp` (one snapshot kept across
frames, refreshed with `GetSnapshotInto`, so the song list is copied only when it changed); never
call it again while still using a reference from an earlier call.

## How the parts are wired (0.3.0)

Details and the reasons: `docs/agent-notes/integration.md`.

- **Other mods draw through the panel's frame** (2026-11-25): `OverlayClient` in `overlay.h` is the seam. The overlay calls
  `ClientsDeviceChanged` (at start-up and whenever the game changes its Direct3D device, null first so a client lets go),
  `ClientsWantFrame` (every present, in the "does the panel need a frame" decision) and `ClientsDraw` (after the panel's
  widgets, before `ImGui::Render`). Clients are added by the worker before the frame hook (`MetersStart`) and never
  removed (4 at most). A client draws only with the background draw list, holds no back buffer, and follows the frame
  rules; a fault in it is the frame guard's fault. Moving the overlay out of `src/music/panel` stays deferred.
- `ModThread`: identity line, settings, stage checks, `InstallCreationWatch` (before the game has
  its window, so the game's own swap chain is seen as it is made), wait for the game window, `PanelStart`
  (hotkeys, shader compiler, delay-load resolution, settings writer), then `StartMusicParts`:
  with `[panel] mode=off` nothing of the music starts (one log line says so); otherwise
  `music::Player::Get().Start()` (logs the music folder's full path) and, when `source=other_app`
  was the last choice, `other_app::Start()`. Then the Present hook, then `WatchFrames`.
- Per frame (`OnFrame`, inside `GuardedOnFrame`'s fault guard): the marker first, then
  `PanelOnFrame` (hotkeys every frame, ImGui only while something is shown).
- Focus: `WM_ACTIVATEAPP` in the panel's window subclass -> `Player::OnGameFocusChanged`; the
  engine pauses only when "pause when the game is not in focus" is ticked, and resumes on return.
  No subclass in `mode=keys`, so no focus pausing there.
- Add files / Add folder: the picker gets `GetAncestor(window, GA_ROOT)`; both buttons are greyed
  with the reason while a file window is open and in exclusive full screen.
- Shutdown (0.3.1, `integration.md`): in `mode=on` the window procedure passes the close to the
  worker at once (`src/core/game_close.h`): a request (`WM_CLOSE`, `SC_CLOSE`,
  `WM_QUERYENDSESSION`) saves the song and its place (`Player::SaveNow`) and the music plays on;
  the window going (`WM_DESTROY` of the panel's window, `WM_ENDSESSION`) stops and saves, and the
  window procedure waits for that at most 500 ms after the game handled the message. Backstop,
  and the only path in `mode=keys`: `WatchFrames` checks every 250 ms whether the window is gone
  and no frame arrived for a second. While a song plays its place is saved every 10 s. Then
  `Player::Shutdown()` (fade, final save) and `other_app::Shutdown()`. Nothing runs from `DllMain`. Whenever the panel is off for the session
  (a fault in the per-frame code, an ImGui assertion, or a fault in the window procedure, which
  also closes the panel) the worker pauses the music once (nothing could control it any more) and
  says why (`PanelSwitchedOff()`; runs 36, 43, 44).
- `src/music/link_anchor.cpp` (the engine's old folder) is gone: the engine is really called now, and gate 1 still sees its
  DLLs.

## Gotchas

- The test host only activates the mod when `RACING_MASTER_MOD_TEST_HOST=1` is set **and** the
  executable is named `testhost.exe`. Under another name the mod stays dormant and every marker
  check reports "not found", which looks like a hook failure.
- `tools\run-host-test.ps1` points `LOCALAPPDATA` at a temp folder for every run, one folder per
  run. Never run `testhost.exe` with the test flag against the real `LOCALAPPDATA`: `LogOpen`
  archives the existing `mod.log`, which may be the evidence from a game run.
- Reading a flip-model frame back in a test: one ordinary `Present` first, then clear buffer 0 and
  `Present(0, DXGI_PRESENT_DO_NOT_SEQUENCE)`, then copy buffer 0. See `docs/agent-notes/test-host.md`.
- `/W4 /WX` is on for the mod and the test programs: warnings fail the build.
- The mod is linked with `/MT` so players need no Visual C++ redistributable.
- `__try/__except` guards the per-frame code; keep C++ objects with destructors out of
  `GuardedOnFrame` (C2712). After a fault the mod releases `FrameRefs`, writes one log line
  (exception code, module, offset) and stays off until the game restarts. It does not retry.
- **A layer before the frames comes first** (2026-11-19, `present_hook.h`): when the creation
  watch has handed the frame hook another program's layer, the game's presents arrive through
  the layer's table (`HookedLayerPresent`, `viaLayer`) and the frame work runs there. A present
  that reaches DXGI's table while such frames arrived within the last 2 s is the layer showing a
  frame the panel is already in: `FrameWork` passes it on **before** taking `g_frameBusy`
  (outcome "shown by the layer below"), so it can never make a game frame go without the panel.
  A frame through the layer takes the binding over at once from a swap chain bound at DXGI's
  table. `PresentHookFrameIsGames()` tells the panel not to take turns there. Never draw on both
  paths, and never attach to a layer after the fact by searching memory for it: the watch at
  creation is the only place the object is seen. **Exception in progress (the owner, 2026-12-05):** NVIDIA's
  layer sits on top of the watch in the owner's game, so `src/core/layer_search` looks for it in memory, log
  only for now (`present-probe.md`, "Finding the stand-in in memory"). An attach was tried on 2026-12-05 and reverted: confirming the
  candidate through its own QueryInterface crashed the game 3 of 3 times (its entry 0 is not QueryInterface). Never call or patch
  an entry of an object found in memory. The layer's hooks pass everything on until
  `InstallPresentHook` has finished (`g_hookReady`).
- **The mod draws on one thread only** (0.3.1): the per-frame work runs only on the thread that
  presents the bound swap chain (`g_frameThread` in `present_hook.cpp`, set when the swap chain
  is bound). Presents of that chain from any other thread go straight to the original Present,
  untouched, counted in `otherThreadPresents`; the frames move to another thread only after the
  owner has shown no game frame for 1 s (`kFrameThreadQuietMs`, a game that moves its rendering);
  with NVIDIA Smooth Motion seen, 50 ms (`kFrameThreadQuickMs`, 2026-12-05: the owner saw the gauge gone for that second when
  NVIDIA moved its presents to another thread; the drawing there already takes turns under Direct3D's lock; run 45/46 check K7).
  Behind that, `g_frameBusy` (one interlocked compare-exchange, never a waiting lock) keeps two
  threads out of the work at once (`concurrentSkips`). Reason: with NVIDIA Smooth Motion on, the
  owner's game run saw 120 presents/s and the driver may present from its own thread while the
  game's render thread is using the immediate context, which is not thread-safe. The try-lock
  alone (first 0.3.1 draft) only kept the mod's own drawing apart: run 45 against it saw the game
  thread's pipeline state changed after 60 of 2057 of its presents. Smooth Motion does wrap the
  swap chain (the owner's probe run, 2026-11-18): the game's own presents never reach the hook,
  NVIDIA's thread presents the real chain and becomes the owner, and the game keeps drawing on
  its own thread. So **with `NvPresent64.dll` in the process the panel takes turns with the
  game**: Direct3D's own lock (`ID3D11Multithread`) is switched on for the device and held from
  the panel's first state swap until the game's state is back (`TakeTurnsWithGame`,
  `overlay.cpp`). Never draw on another thread's presents without it; if the device has no such
  lock the panel is not drawn. Test: the host's K6 in run 46 (`present-probe.md`). The worker logs the second thread and a move once each and adds
  the counts to the 30 s "running" line.
- `PatchSlot` (`vtable_patch.cpp`) publishes the original pointer **before** switching the table
  entry. Every later hook goes through it; do not inline a table write elsewhere.
- **Direct3D 11's immediate context table does not stay patched** (2026-12-13, run 56g): it sits inside the context object and
  d3d11 rewrites it at every DXGI present and every `SwapDeviceContextState`. The d3d11 probe puts its entries back after each
  (`present-probe.md`, "The d3d11 probe"); any later hook there must do the same or it silently stops seeing calls.
- Any delay-loaded function the frame thread or the window thread calls must be resolved on the
  worker first. `ModThread` warms up `GetWindowThreadProcessId`, `GetClientRect`,
  `IsWindowVisible`; `PanelStart` then resolves **all** of user32 and d3dcompiler_47 with
  `__HrLoadAllImportsForDll`, whose DLL-name match is **case-sensitive** (the names tried are
  `USER32.dll`/`user32.dll` and `d3dcompiler_47.dll`/`D3DCOMPILER_47.dll`; a miss is logged).
  `d3dcompiler_47.dll` is loaded by full path from System32 first, so a missing file is a log
  line, not a delay-load fault.

## Music panel (src/music/panel)

- **Owner's rules the code follows, do not "fix" them back to the design brief:** clicks outside
  the panel go to the game (the brief's "panel owns the mouse" was turned down); keyboard is only
  taken for hotkeys and while a panel text field has focus; Insert toggles; F5-F9 stop, previous,
  play/pause, next, repeat. Details and the other choices: `docs/agent-notes/music-panel.md`.
- **Click pass-through** = hit test on the window thread: the frame thread publishes the
  rectangles of the panel's clickable ImGui windows (client coordinates, popups included) after
  each frame; a mouse message inside one is queued and consumed, anything else is forwarded. A
  drag stays with the side that got its button-down. A button let go outside the game window
  (windowed mode) never sends its up here, so every mouse message's button flags are compared
  with who holds what, and a held button whose flag is clear is released there (run 38, I19-I21). A heartbeat (last drawn frame < 500 ms)
  hands the mouse back whenever the panel is not being drawn.
- **Drawing:** `SwapDeviceContextState(ours)`, stock DX11 backend, `ClearState()`,
  `SwapDeviceContextState(game's)`, then `refs.gameState` is released and **nulled**: the fault
  handler's `RestoreGameStateAfterFault` acts only while it is non-null (between the swaps). Never
  leave `gameState` set after the second swap, or a later fault would `ClearState` the game.
- The panel also draws on `DXGI_PRESENT_DO_NOT_SEQUENCE` presents (start-up waits for an ordinary
  one). The test host's read-back rule depends on it; Unreal does not use that flag.
- **ImGui error policy** (`imgui_errors.cpp`): `IM_ASSERT` logs once and switches the panel off;
  the `ErrorCallback` is mandatory with the three recovery outputs off (else ImGui asserts every
  frame, in the game only). The test host sets `ConfigErrorRecoveryEnableAssert` so mistakes fail
  tests; every panel run checks its log for `IMGUI ASSERT` and "reported a mistake".
- **"My files" = the real music engine** (`src/music/engine`, `media_api.h` includes its headers).
  The panel's own test runs give it generated tone WAVs in the run's music folder
  (`docs/agent-notes/test-host.md`, item 9); in the test host it plays through the null device.
- **"Other app" = the real media remote** (`src/music/remote`), reached only through `other_app.cpp`.
  `other_app::Start()` (one log line) runs from the worker at start-up when "Other app" was the
  saved choice, and from the panel when the player picks it; nothing else starts it in the game.
  With `RACING_MASTER_MOD_TEST_REMOTE=real` in the test host it follows only the app in
  `RACING_MASTER_MOD_TEST_MEDIA_APP` (the fake player). In the **test host** `other_app`
  uses an example app instead (a web browser that allows play and pause; logged as `test app:`),
  because the real remote reads every media session on the PC and panel screenshots would show the
  developer's own music. `RACING_MASTER_MOD_TEST_REMOTE=real` switches the host to the real one;
  the remote's own tests (runs 15-22) do not go through `other_app`. The remote's status line is
  shown by its `Message` id from the table in `strings.h` (a `static_assert` in `panel.cpp` keeps
  the count in step with `remote::Message`).
- The panel calls `SetPauseWhenGameUnfocused` on its first frame (its `[panel]` value wins over
  the engine's `[music]` one). The picker's `done` callback may run on any thread.
- The panel and Dear ImGui are compiled with the core's flags (`/EHs-c- /D_HAS_EXCEPTIONS=0`,
  `/W4 /WX`) plus `/DIMGUI_USER_CONFIG=<imconfig_mod.h>` and the ImGui folders, so the standard
  library types the panel shares with the engine and the remote are built the same way on both
  sides. Before the merge the panel used `/EHsc`; do not switch it back.
- **Test-only switches** (read only with the test-host flag): `RACING_MASTER_MOD_PANEL=open`,
  `_LANG`, `_TEXT_SIZE`, `_SOURCE`, `_LIST=open`, `_SETTINGS_ROW=open`, `_TEST_PANEL_FAULT=<panel
  frame>`, `_TEST_PANEL_OFF=wndproc|assert` (the first F12 faults the window procedure, or raises
  an ImGui assertion on the next panel frame), `_TEST_TEXT_FIELD=1` (adds a text field to the settings row), `_TEST_REMOTE=limited|full|none|real`
  (the example "Other app", or the real remote), `_TEST_PICKER_FILES=<path>|<path>` (a suppressed
  file dialog reports these instead of a cancel), and for `testhost.exe` itself
  `_TEST_FAKE_PLAYER=1` (panel mode publishes the silent fake player) and
  `_TEST_FAKE_PLAYER_ID` (the fake player's app id, new for every run; see the media gotcha below),
  `_TEST_EXIT_AFTER_CLOSE=1` (the host ends its process straight after closing its window),
  `_TEST_HIDE_TEST_PLAYERS=1` (the remote hides the fake players as it does in the game, run 22b),
  `_TEST_DEMO_TIME=<seconds>` (freezes the meters' demo drive at that moment), `_TEST_DEMO_RPM=<fraction>` (holds its rpm, run 53k), `_TEST_DEMO_BOOST2=0|1` (the demo car has a second turbo, out or in, runs 53m-53n), `_TEST_METERS_SCALE`, `_TEST_METERS_CORNER`,
  `_TEST_METERS_MARGIN`, `_TEST_METERS_EXPECT=good|nothing` (what the host's `meters` script expects; the host reads them
  too, to know where the skin must be),
`_TEST_LAYER=1` (the host puts its stand-in layer into DXGI's factory table) with
  `_TEST_CREATION_GATE=<event name>` (the mod waits up to 10 s for that event before its creation
  watch, so the stand-in is in place first; the host sets it),
  `_TEST_PROBE_SECONDS` (the present probe's block interval) and `_TEST_SMOOTH_MOTION_DLL` (the
  DLL the Smooth Motion check looks for instead of `NvPresent64.dll`). In the test host the mod writes `%LOCALAPPDATA%\RacingMasterMod\test-layout.txt`
  (state, window rectangles, widget centres) whenever it changes; the host reads it to aim its
  posted messages. Never in the game.
- The test host's own window procedure counts what "the game" receives; panel runs also check 14
  pieces of the host's pipeline state after every Present.
- No `%ls` under `src\`: `build.ps1` refuses it. Wide strings go through `LogUtf8()` and `%s`
  (the static CRT's default locale drops a whole `vsnprintf` line on a Chinese path).
- `Log()` must not be called while holding another lock, and no lock may be held across a call
  that can fault (a fault inside the guard leaves the lock held forever).
- The watchdog line 10 s after attaching reads the two counters: `hook calls` (every Present that
  reached the hook) and `game frames` (frames of the bound swap chain). Both zero points at an
  overlay or another mod the hook does not see; only `game frames` zero means no window qualified.
  The line is worded for the owner (overlay examples, no "hook" or "wrapper DLL"); keep it so.
- The first line of every `mod.log` is the "loaded into" identity line; the settings lines come
  after it. `ModThread` logs the identity before `ReadSettings` on purpose.
- `Invoke-Run` in `tools\run-host-test.ps1` lowers `$ErrorActionPreference` to `Continue` around
  the program call: under `Stop`, one line a test program writes to its error stream would abort
  the whole script with no summary.
- Media sessions use the **raw WinRT ABI headers** (the SDK's `winrt` include folder), not
  C++/WinRT: C++/WinRT needs `/EHsc` and adds four static imports. Every combase, shell32 and
  advapi32 function is resolved with `GetProcAddress` on the media thread; calling one directly
  fails the link or the KERNEL32-only gate.
- **Outside the test host the remote ignores every session whose app id starts with
  `RacingMasterMod.TestHost.`** (0.3.2): the suite's fake players are visible to every program on
  the PC, and the owner's in-game panel followed them once. `media-remote-design.md`.
- **No command may reach a real media session while testing.** In the test host,
  `Engine::Send` (the only function that sends) refuses every app id except
  `RACING_MASTER_MOD_TEST_MEDIA_APP` (the fake player). New command paths go through it. Each
  media test run makes the fake player Windows' current session for a few seconds (media keys
  point at it); nothing is shown or heard.
- `remote::Remote::Shutdown()` in the game only lets go and sleeps; it never calls
  `RoUninitialize`, because the mod may have created the process's multithreaded apartment that
  other game threads now belong to. Do not "complete" it into a full stop.
- Track titles and artists never go into `mod.log`; the run-host test fails if the fake title
  appears. App ids and names may.
- The PowerShell tool in this environment may start in the game folder (`C:\Program Files
  (x86)\g112`): always call the scripts by absolute path, never by `build\build.ps1`.
- The music engine refuses WASAPI whenever `RACING_MASTER_MOD_TEST_HOST=1` (null device instead),
  and the picker then never calls `Show()`. `musictest.exe` sets that flag for itself. Never run
  the engine with a real device in an automated test on this PC.
- In engine tests, call `testing::Sync` after a command before pulling audio with
  `testing::Render`: silence pulled before the player thread acted consumes nothing and makes
  positions look late.
- Fixture and test strings use neutral Chinese text ("測試"), never a real artist or song name.
- **Every media run's fake player has its own app id** (`RacingMasterMod.TestHost.FakePlayer.<12
  hex>`, from `New-FakeId` in the script). Do not go back to one fixed id: Windows tells sessions
  apart by app id only, so a fake player from another test run on this PC took the run's commands.
  That was the cause of the intermittent failures in runs 15-22 and 41 (2026-11-14/15; reproduced
  with a second fake player: 14 checks failed). Before each media run the script waits up to 10 s
  for other runs' fake players to leave and otherwise prints a plain NOTE in the summary. Details:
  `docs/agent-notes/test-host.md`, items 12-14. Still run only one suite at a time on this PC.
- Two engine test cases failed once or twice each on 2026-11-15 (a missing `testing::Sync`, a
  50 ms window misread at a loop restart) and were fixed in their own commits.
- Two host checks depended on timing until 2026-11-18 and each failed once that day with unchanged
  binaries: I13 (a drop-down click sent in one burst; it now retries like I23) and run 46's "the
  caller is the host program" (the script ended before a probe block covering its last step was
  written; it now waits for that block). A single odd failure of another check is worth one
  re-run before suspecting the change under test, and a look at the script's timing after that.
- Every panel run (25-38, 40, 41) waits after the host closes its window for the music shutdown
  lines ("music: stopped and saved"), so the panel runs take a few seconds longer than before.
