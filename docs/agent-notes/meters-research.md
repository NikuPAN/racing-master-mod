---
name: meters-research
description: What the 2026-11-25 investigation found about getting speed and RPM out of Racing Master for custom meter skins, what is verified and what is not, and why every source except reading the picture was set aside
type: reference
---

The owner wants their own speedometer and tachometer skins (a second mod, `src/meters/`, in the same
`version.dll`). Everything below was read from files on disk on 2026-11-25; **nothing came from the
running process**. Build `43bf8d49b58...` of 2026-10-09 (see `game-facts.md`).

## Verified

- **No continuous speed or RPM in the game's log.** `Saved\Logs\g112.log` only has a debug burst
  after a wall hit (`carDriveOpt startHitWall`, then five `new speed = 49.7...` lines, 20 lines in a
  whole session). The log does show the Lua car modules (`carGearBoxLogic`, `CarAssistParam`) and
  that cars are Blueprint actors named by car code (`BP_10022_C`).
- **The content paks cannot be listed with standard tools.** `Content\Paks\*.pak` end with a
  modified footer: the standard Unreal pak magic `0x5A6F12E1` is absent from the last kilobyte, the
  tail names `oodle` and `Zlib`. Pulling the UI out of them is a reverse-engineering job and is not
  needed for drawing our own skins.
- **The executable exports 963 functions** (`g112-Win64-Shipping.exe`, PE export table read on disk):
  391 are the Wwise audio engine's, the rest are NVIDIA Blast/PhysX, libpng, Opus, LZ4, msgpack and
  AMD AGS. **No Lua C API is exported**, so the game's scripts cannot be reached that way.
- **The Wwise exports include the query side:** `AK::SoundEngine::Query::GetRTPCValue` (by id, by
  name in char or wchar form), `GetPosition`, `GetListenerPosition`, `GetActiveGameObjects`,
  `GetPlayingIDsFromGameObject`, `GetGameObjectFromPlayingID`, `GetSwitch`, `GetState`, and
  `AK::MemoryMgr::Malloc/Free/Realloc` (an `AkArray` handed back by `GetActiveGameObjects` has to be
  freed with the engine's own allocator). Set-side exports exist too (`SetRTPCValue`, `PostEvent`).
- **The executable's reflection names show an in-game dashboard system and vehicle getters:**
  `EDashboardElementType` (DIAL, FLOATNUM, MARQUEE, MI, PROGRESS_BAR, TEXT), `EDashboardDataType`
  (`EDET_RPMPERCENT`, `EDET_TURBOMAP`), and functions `GetSpeedKPH`, `GetSpeedKPHSigned`,
  `GetForwardSpeedKM`, `GetEngineRPM`, `GetCurrentGear`, `GetRPMRange`, `GetWheelRPM`, `MaxRPM`,
  `CurrentSpeedKM`. They belong to the game's object model; reaching them from the mod means reading
  game memory.
- **`ENGINE_RPM` is not a data feed.** It is one category of the game's own physics debug overlay
  (category list `CAR, WHEEL, ... ENGINE, ENGINE_RPM, DETONATION ...`, text "Engine RPM : %.1f",
  plugin name `EGOFPS`), and it only appears once in the executable.
- **The game's HUD text uses an SDF text plugin** (`Plugins/SDFTextWidget` in `Engine.ini`), UMG and
  Lua (`ui_widget`), with a DPI scale curve (`onViewPortResize ... dpiScale: 1.81` was logged for a
  1411x750 viewport). A meter on screen is therefore resolution- and UI-scale-dependent.

## Not verified (do not assume)

- What the in-race meter looks like, whether the game's own HUD shows RPM, where it sits and how it
  scales. The owner's album (`Pictures\RacingMasterAlbum`) only holds promotional share screens. The
  first step of the build is race screenshots from the owner.
- Whether Wwise's engine-RPM parameter can be read from outside: parameter names are hashed in
  sound banks we cannot read, per-object values need the car's game-object id, and the car may not
  be among the active game objects under a name we could tell.
- The ban risk of anything here. It is unknown for Racing Master, as for the music panel.

## What was decided (owner, 2026-11-25) and why the others were set aside

**Read the game's own meter from the finished frame** (the back buffer the mod already sees), with
one `version.dll` and one switch per feature, and the game's own meter left in place with the skin
shown elsewhere. Reason: the README promises the mod never reads or writes game memory, never
changes game files and never goes online, and the owner earlier declined memory-reading telemetry.
Reading the picture is what a screen recorder does and adds no new access.

| Source | Verdict |
|---|---|
| Read the meter from the back buffer | chosen |
| Wwise Query calls (`GetPosition` of the car's game object for speed, `GetRTPCValue` for RPM) | **kept as a documented option, not built.** Read-only calls into the game's own export table, nothing patched. Needs: the car's game-object id from `GetActiveGameObjects` (ABI risk with `AkArray`, which has to match Wwise 2022.1.12 exactly), a guess at the RPM parameter's name, and the owner's decision on the README wording about memory. The owner approved calling exported Wwise functions once before (the game-music mute, 2026-11-15); it was removed only because it had no effect |
| Inline hook of `SetRTPCValue` | rejected: patches game code, the anti-cheat's ground |
| Reflection getters (`GetSpeedKPH`, `GetEngineRPM`) | rejected: game memory; the owner declined it |
| Editing paks or Lua | rejected: game files, anti-tamper (`hash_with_size.txt` check at launch) |
| Network capture, audio-pitch estimate | rejected: encrypted / imprecise |

**Design rule for skins:** a skin only re-draws what the game already shows. No shift lights, no data
the game's own meter does not display.

**How to apply:** do not reopen the memory or hooking routes without the owner. Build the reader
against real screenshots (never from guesses about the layout), learn the digit shapes on the
player's PC at calibration (the game's glyph images are NetEase art and are never shipped), and
write what a new HUD layout would change in this note.
