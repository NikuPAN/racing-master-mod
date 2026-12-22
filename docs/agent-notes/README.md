# Agent notes

One fact per file. Machine-specific notes live in `local/` (gitignored).

- [working-with-the-owner.md](working-with-the-owner.md) — how the owner works with agents (short answers, the question tool, no workflows or sub-agents, small commits, testing on the owner's PC), for a PC without the owner's personal agent rules (2026-12-22)
- [handoff-prompt.md](handoff-prompt.md) — the prompt the owner pastes into a new agent session to continue at once (kept in step with CLAUDE.md's "Start here")
- [other-pc-setup.md](other-pc-setup.md) — building and testing from another PC, and what lives only on the owner's main PC (local notes, game logs, recordings, the test settings)
- [game-facts.md](game-facts.md) — what the game is built on and how it is protected (verified on disk, 2026-11-14)
- [design-decisions.md](design-decisions.md) — decisions the owner made and why
- [dlss-status.md](dlss-status.md) — what DLSS 4.5 and 5 officially require, and what that means here
- [dlss-research.md](dlss-research.md) — prior art (Luma Framework), SDK and licence facts, UE 4.26 TAA internals, risks
- [loader-hardening.md](loader-hardening.md) — what the loader review found in 0.1.0, what 0.2.0 changed, and what was deliberately left alone
- [test-host.md](test-host.md) — how the hidden test host checks the loader and the panel, the conditions that make a flip-model frame readable, the stand-in layer of run 47, and why every media run has its own fake player id
- [music-panel.md](music-panel.md) — the in-game music panel: departures from the design brief, choices for the owner, what is verified and what is not
- [media-remote-design.md](media-remote-design.md) — how src/music/remote controls other music apps, and the choices that must not be undone
- [media-remote-tests.md](media-remote-tests.md) — the silent fake player, the test guard, the media scenarios and their side effect on the PC
- [media-remote-elevated-game.md](media-remote-elevated-game.md) — open question: media sessions from the elevated game, and the log lines that answer it
- [music-engine-playlist-table.md](music-engine-playlist-table.md) — the 50-row playlist state machine table and where each row is tested
- [opus-decoder.md](opus-decoder.md) — why Opus uses libopus + libopusfile + libogg, how they are built without CMake, why .webm is left out
- [music-engine.md](music-engine.md) — how the music engine (src/music/engine) is built: threads, gapless, the gate, fades, files on disk, start-up rules
- [even-volume.md](even-volume.md) — "Same volume for every song": EBU R128 measuring on a background thread, the L lines in playlist.tsv, gain at decode time, -14 LUFS
- [music-engine-review.md](music-engine-review.md) — what the unbuilt first draft of the engine got wrong and what changed (do not bring it back)
- [music-tests.md](music-tests.md) — how musictest.exe checks the engine without sound or windows, its fixtures, what only a person can check
- [music-engine-open-items.md](music-engine-open-items.md) — what the engine still needs after integration and what stays unverified until an in-game run
- [present-probe.md](present-probe.md) — the [debug] present_probe diagnostic for the NVIDIA Smooth Motion blink, its log block, what each finding would mean, the two fixes, the d3d11 probe of 0.7.1 (how NVIDIA takes the game's frame; d3d11 rewrites its context table at every present), round 3's recordings, the fence signal, the frame list against PresentMon, the delay and wait tests that did not fix it, the three-buffer test and what its game log must show
- [integration.md](integration.md) — how 0.3.0 wires the panel, the engine and the media remote into version.dll, and why
- [meters-research.md](meters-research.md) — the meter skins investigation (2026-11-25): where speed and RPM could come from, what is verified, what was decided and why every other source was set aside
- [meters-skins.md](meters-skins.md) — the meter skin format (skin.ini and PNGs): every key, the checks and limits the loader applies, and the rules for adding a key
- [meters-hud.md](meters-hud.md) — the game's own in-race meter measured from the owner's screenshots (2026-11-27): where speed, gear and the rpm bar sit, their colours and states, and what the screen reader can rely on
- [meters-memory.md](meters-memory.md) — how the meters mod reads the player's car from the game's memory: the layout verified on the installed build, the log lines the first real run must show, what to do after a game update (gamecheck.exe)
- [meters-window.md](meters-window.md) — the meter window: why the skin has a window of its own (Smooth Motion flicker), how it draws, the per-thread ImGui context, what is verified
- [builds.md](builds.md) — the three builds (all, music, hud): what each holds, the macros and files that make the difference, how each is released and why the hud release is not marked Latest
- [meters-capture.md](meters-capture.md) — what else the game's car holds (boost, tyre temperature, G-force, suspension) from its own getters, and the `[meters] capture=1` flight recorder that captures it
- [chinese-wording.md](chinese-wording.md) — the Chinese terms and style the docs use, and the phrasings the owner found unnatural (2026-12-03)
- [meters-rally.md](meters-rally.md) — telling the rally event apart so the power can show the real push there: what the car's state does not hold, the log-only probe that found the game's `Rally_C` (removed before 0.4.0), and the game runs that confirmed it
- [meters-in-frame-option.md](meters-in-frame-option.md) — the owner's decision of 2026-12-04: an opt-in `display=frame` for the meters-only build so screen sharing and recordings see the meters; the window stays the default
