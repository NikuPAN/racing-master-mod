---
name: meters-capture
description: What else the game's car holds (boost, tyre temperature, suspension, G-force), where its own getters read it, and the flight recorder that captures it for offline study
type: project
---

Owner's request (2026-11-30): a more professional skin may show a boost bar, tyre temperatures, suspension and G-force; first find out what can be read, with a diagnostic
mode that captures data from real runs. **Nothing below is wired into a skin yet.** It is static evidence (the installed build's code read on disk, nothing run) plus the
recorder that will confirm it.

**How it was found:** the names in the executable (strings with `Boost`, `Turbo`, `Tyre`, `Temperature`, `Suspension`, `LateralG` ...), then each native getter's exec thunk
and the function it calls, disassembled read-only (the same shapes `car_decode.cpp` already decodes). Build `43bf8d49b58`. Displacements are from that build; a game update
may move them (the recorder's block list is the one place to change).

| Wanted | What the game has | Where (state = the car object's `[+0x38]` block, car = the object) | Confidence |
|---|---|---|---|
| Boost / turbo | `GetEngineChargeMaxBoost` (float), `GetEngineChargeMax_boostRpm` (float), `GetTurboMisfiring` (byte); names `turbo_pressure`, `TurboValue`, `TurboRPM`, `turbo_spindle_rpm`, `EDET_TURBOMAP`, `CarBoostInfo` | state `+0xF2F8` max boost, `+0xF2FC` its rpm, `+0xF578` misfiring; the live pressure is NOT a getter: expected near them in the state block, found by capture | max boost and misfire: field read; live pressure: a guess to confirm |
| Tyre temperature, wear, load | `GetTyreStateInfos(wheel)` returns a 64-byte `FCarTyreStateInfo` copied from a `TArray` at car `+0xD0` (Data, Num at `+0xD8`, 64-byte entries); the struct has a `TyreTemperature` property; the physics has `tyre_patch_temp_*` rates | car `+0xD0`, 4 entries of 64 bytes | the array and its element size are read from code; which float is the temperature: capture |
| G-force | `GetLateralG` = (state `+0xD9A0` vector) dot (state `+0x4B0` vector) / state `+0x453D4`, unless the flag at `+0x453D0` is set; `GetLateralSpeed` reads `+0xD980`/`+0xD9A0`; `GetAcceleration` (a 4-vector from a function on the state); `GetPhysicsAcceleration` reads three floats at `+0xFE4`/`+0xFE8`/`+0xFEC` of another object (has `+0xC0`) | state `+0xD9A0`, `+0x4B0`, `+0x453D4`; longitudinal G is the same vector on the forward axis (to confirm) | lateral: formula read from code; longitudinal: guess |
| Suspension | `GetSuspensionOffset(wheel)` (a per-wheel lookup through the object table and `SuspensionSystemWheelData`), `GetUpwardsForceOnSuspension`, `GetCarSuspensionAddress`, `getDamageOnSuspension` | not a plain field: reached through a lookup; capture of the car's head and physics part may show an array | open |
| Downforce | `GetDownforcePressurePointOnRoad` | state `+0xE904` (float) | field read |
| Fuel engine power | `GetFuelEngineHorsepower` | state `+0xF60C` x a constant | field read, meaning unclear |
| Slip, wheel forces | `GetTyreSlipAngle`, `getTyreSlipRatio`, `GetWheelLateralForce`, `GetWheelLongitudinalForce`, `GetTyreLoadRatio` (all take a wheel) | behind a stat-counter prologue and a lookup: not decoded | open |
| Also named | `LateralSkidAmount`, `LongitudinalSkidAmount` (drift/skid), `m_tyreBurst`, `m_tyreDamage`, `SuspensionDamage`, `engineTemperatureIncreaseRate`, `EDET_RPMPERCENT` | not looked at | open |

**The flight recorder** (`src/meters/gamemem/flight_recorder.*`, `[meters] capture=1`, off by default): four times a second while a car is driven it writes fixed windows of the
player's car memory (read only, guarded; no write, no game code runs) into `%LOCALAPPDATA%\RacingMasterMod\capture\capture-<date>-<time>.bin`, at most 96 MB a run. The file lists
its own blocks in its header: state `+0xF200` (0x600 bytes), `+0xD900` (0x140), `+0x480` (0x60), `+0x453C0` (0x20), `+0xE800` (0x200); car object `+0x0` (0x100) and `+0xF00`
(0x200); and the tyre array (16-byte array header, then up to 8 x 64 bytes). Each record also has the time, speed, rpm, gear and rev limit as the skin reads them, so a number
can be told apart by how it moves against those. Test: host run 55b (the stand-in car is too small for the real windows, so only the format and the file are checked).

**What a capture run needs** (so each number shows itself): drive normally; brake hard from speed; corner hard in both directions (lateral G); accelerate hard from a standstill
(longitudinal G); drive through bumps or kerbs and a jump (suspension); drift; run several laps in one car (tyre temperature rises, then settles); one car with a turbo and one
without (boost); and a different class of car. A note of what was done when (a clock time) makes the analysis quick.

**Analysis** is offline, by correlating each float in a block against speed, rpm and their changes (a tyre temperature is a slow float of tens of degrees; a boost pressure rises with
throttle and rpm; a lateral G swings with the steering). The analysis script is written when the first file exists.

**The professional skin: what the owner has decided so far (2026-11-30), not built.** One combined dial instead of a speedometer and a tachometer: the tachometer with the gear in its
upper half and the speed as three digits in its lower half (no speed needle). Boost: a small separate gauge, drawn only for a car that has a turbo. Tyre temperatures: four small
coloured squares in the car's tyre layout (blue cold, green right, red hot), no numbers. G-force: a dot in a circle (sideways in corners, forward and back under braking and acceleration).
Each waits for the capture to confirm the numbers; the owner tests the `normal` skin first.
