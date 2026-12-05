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

**First capture (2026-11-30, hud 0.2.0, four drives: class A limit 7000, B 7300, C 9000 twice; 1759 records, 7.3 minutes):**
- **Lateral G**: the game's formula applied to the blocks gives -4.1 to +4.5 g with a divisor of 9.81 and a mean near 0: plausible, not yet checked against a known corner.
- **Boost**: `GetEngineChargeMaxBoost` read 1.6, 0.9, 2.0, 2.0 for the four cars (rpm of the peak 3250, 2300, 1000, 1000). In three of the four drives a group of floats in the state (`+0xF580`, `+0xF588`, `+0xF590`, `+0xF598`, `+0xF5AC`) goes from 0 to exactly that car's max boost and rises with rpm; `+0xF588` is the likeliest live boost (it is 2.00 almost whenever the car is on the throttle above the boost rpm). In the class A car's drive all of them stay 0 although its max boost reads 1.6: either that car has no turbo (the max-boost number is then not a "has a turbo" flag) or its boost lives elsewhere. Open.
- **Tyre array**: not at car `+0xD0`: that place holds pointers, so the code's `this` for `GetTyreStateInfos` is another object. The recorder now also reads the car object's outer object (its actor) and a tyre array at its `+0xD0`, more of the state, and the whole state block every 4 s, to find tyre temperatures as slow floats.
- **Suspension, downforce, acceleration windows**: no obvious per-wheel suspension numbers yet; the car object's `+0xFE4` region moves but is unlabelled.
- Reading cost in the real game: 0.001 ms a sample; the meter window 0.53 ms of work a frame, about 114 frames a second.

**Second capture (2026-11-30, 21:43-21:58, 4 drives, 1833 records, 115 whole-state dumps, 48 MB):**
- **Tyre temperatures found.** Not in the tyre array (neither the car object's nor its actor's `+0xD0` is an array). In the whole-state dumps, four groups of three floats start at about 298 K
  (25 C) and rise to 330-361 K: **state `+0xF9B8`, `+0xFD78`, `+0x10138`, `+0x104F8`** (wheel structures `0x3C0` apart, three temperatures at +0, +4, +8: probably inner, middle and
  outer of the contact patch; the game has `tyre_patch_temp_*` rates). One drive: wheels 0 and 1 reached 88 C (peak 101 and 108 C), wheels 2 and 3 57 C (peak 74 and 82 C): front pair and rear pair,
  so the first guess was front left, front right, rear left, rear right. **Corrected the same evening (third capture, RX-7 drifting):** each wheel structure holds the wheel's local position (a float at `-0x1C0` before the first temperature is its x, one at `+0x1F8` its y): wheels 0 and 1 sit at x = -1.08 to -1.5 m and wheels 2 and 3 at +1.24 to +1.62 m, and the rear-drive RX-7's wheels 0 and 1 ended at 75 and 69 C against 55 and 51 C for wheels 2 and 3 after a drift run. With +x forward that makes wheels 0 and 1 the REAR pair and 2 and 3 the FRONT pair (left before right, from the y sign: wheel 0 -0.8, wheel 1 +0.8). So the order is rear left, rear right, front left, front right, and a skin draws them in that order. `tools/analyze-capture.py wheels` prints them.
- The same wheel structures hold more per-wheel numbers, not yet named: floats up to 13000-16000 at `+0x1C` and `+0x20` (loads or forces in newtons), `+0x1B8`/`+0x1BC` (+-15000, forces),
  `+0xFE0` of the structure's neighbour (0 to 619, rises with speed), `+0xFE4` (a rate that differs front and rear). Suspension travel is not identified.
- Whole-state dumps also hold the race clock (a float counting up from 4.16) at `+0xF430` and `+0x10720`.
- Class A drive: an electric car (engine rpm 0, rev limit 17000, motor up to 18546 rpm); the gauge was drawn to 24000 (the motor's own limit).

**Boost, as it will be read (owner's decision, 2026-11-30: follow what the capture shows).** A car has a turbo when `GetEngineChargeMaxBoost` (state `+0xF2F8`) is above 0; the electric cars and the naturally
aspirated Veneno read 0.00, so no boost gauge for them. The live boost is a chain of three floats that reach that maximum in stages: `+0xF588` (equal to `+0xF590`, jumps to full almost at once, the
target), `+0xF598` (fills in about a second), `+0xF5AC` (the slowest, the closest to a real spool-up; `+0xF580` is `min(1, +0xF5AC)` and `+0xF584` about 1.12 times it). The gauge is to read `+0xF5AC`
divided by the maximum. Every turbo car seen (max 0.9, 2.0, 2.3; the RX-7 among them) has all three, with no second turbo anywhere in the recorded windows. Cars that spool more slowly exist in the game
but not on the owner's throwaway account, so they are untested: the chain should simply fill more slowly there. The one exception seen (class A, limit 7000, max boost 1.6, live boost 0 all drive)
is still unexplained. Hidden for a car with no turbo.

**The engine-charge block and live torque (2026-11-30, third capture; offline decode of the game's own getters, then checked against 11 drives).** The state holds the whole engine-charge
model as plain fields: `GetEngineChargeType` int `+0xF2E0`, `AlsTimer` `+0xF2E4`, `BlowOffThreshold` `+0xF2E8`, `Gamma` `+0xF2EC`, `LagDown` `+0xF2F0`, `LagUp` `+0xF2F4`, `MaxBoost` `+0xF2F8`, its rpm `+0xF2FC`,
`RpmCoe` `+0xF300`. **Type 1 on every car whose boost moved** (max 0.9, 2.0, 2.3, 2.0; the RX-7 among them) and **type 0 on the electric cars, the Veneno and the Ford GT** (class A, limit 7000, max boost
1.6 at 3250 rpm left over in its parameters, live boost 0 the whole drive, twice, in two sessions). So the game does not boost the Ford GT whatever the real car does, and the rule for a boost gauge is
the game's own flag: **show it when the charge type is not 0**. That settles the one unexplained car.
Live engine numbers are plain fields too: `GetEngineTorque` float `+0xF5D8` (Nm), `GetEnginePower` float `+0xF5D4` (W), `GetEngineMaxmumTorque` `+0xF608`, `GetEngineHorsepower` = `+0xF6A8` + `+0xF60C` + `+0xF6F0`
(times a constant). The Ford GT's live torque went to 1403 against a listed maximum of 1073 and the RX-7's to 807 against 529, so live torque includes something beyond the listed curve (a power scale, or boost):
it cannot be turned into a boost figure, and does not need to be, because the boost chain is read directly. Torque and power can be shown as they are.

**Toyota Supra A80 (2026-12-05, `capture-20261205-111205.bin`, two drives: the test drive with ECU 5 and one with ECU 3).** The owner
found the boost gauge wrong ("scale is wrong", "full boost too early"): the game's cockpit shows two turbo dials, 0 to 1.3 bar and -0.5
to 2.0 bar, the second staying down while drifting, and the car "accelerates faster" when that second one comes in. **The engine model
holds one turbo:** charge type 1, MaxBoost 1.0 bar at 3000 rpm, LagUp 0.6, LagDown 0.01, Gamma 1.25, BlowOff 0.5, RpmCoe 12000, the same
in both drives (the ECU level changes none of them). The live chain goes from 0 to exactly 1.0, full by about 3000 rpm, never below 0
and never above 1.0; the 40 whole-state dumps hold no second float that behaves like boost (searched for anything between -1 and 3 that
moves). The executable's dashboard data types are only `EDET_RPMPERCENT` and `EDET_TURBOMAP`, and no reflected property uses either
enum (the dashboard is probably driven by the game's scripts). So the mod's gauge (1.0 bar, full early) is what the engine does, and
the cockpit's two dials are the dashboard's own drawing, computed where the mod cannot see yet. **Open** (the owner chose to hunt the
dials, after the Smooth Motion work): where the dials' values come from. **A lead for the harder pull (a first look, few samples
below 4500 rpm):** with the boost full, the live torque (`+0xF5D8`) peaks at about 490 Nm between 4000 and 4499 rpm (3 samples), then at
1130 to 1190 Nm from 4500 rpm up (hundreds of samples), against a listed maximum (`+0xF608`) of 760 Nm. So the "second turbo" looks
modelled as a step in the engine's torque near 4500 rpm, not in the boost chain; a pull from low rpm in a high gear would show where.
**Second look (2026-12-05, evening), the lead is weak:** bucketed by 250 rpm, the capture has 1 to 7 samples per bucket below 4500 rpm
and the throttle is unknown, and a sample at 2750 rpm already reads 913 Nm, so the "step at 4500" may be throttle, not rpm. Read from
the game's own code on disk (the native (name, function) pairs in the executable, disassembled with capstone; offline, the game not
running): `SetTurboEnginePower` writes the float at state **`+0xF56C`**, and in all 440 A80 records it equals 1 + the live boost
(1.0 to 2.0): the turbo's effect is a torque multiplier, i.e. the boost again, not a second turbo. `+0xF570` is a second 0-to-1 float
that moves on its own (often 0.6-0.9 with the boost full); unidentified (throttle is a guess). The scripts can switch on a "TurboEx"
(`EnableTurboEx`/`IsUseTurboEx` on the vehicle component, Lua only): it is the byte at state **`+0x4549C`**, and it is 0 in every
whole-state copy of every capture, the A80's 40 included, so the game does not use it for these cars. The other turbo names in the
executable (`TurboValue`, `TurboRPM`, `TurboBlowoffStrength` of `FCarEngineState`; `turbo_pressure`, `turbo_spindle_rpm`) are Lua
and audio names with no native getter. **Next input:** the owner's cockpit-view video of the A80's two dials recorded while `capture=1`
runs (idle, a pull from low rpm in a high gear, a lift, a drift), so each dial's needle can be matched frame by frame against the boost
chain, `+0xF56C`, `+0xF570` and the torque.

**Found (2026-12-05, night): the A80's second turbo is the engine output multiplier at state `+0xF55C`** (no video was needed). The
game's output code (the function at 0x55d8bd0 of the image) multiplies `+0xF540`, `+0xF5D0`, `+0xF61C`, `+0x45364`, `+0xE804` (when the
byte at `+0x45480` is set) and `+0xF544` to `+0xF568`; two functions that read like the interface's (0x1c7e740, 0x2c40410) group five of
those as a "boost" product (`F55C F558 F560 F568 F564`) and five as a "cut" (`F548 F544 F54C F554 F550`). In every A80 record `+0xF55C`
is 1.4 or 1.0, and the owner's two power levels (about 610 kW on one turbo, about 720 kW on both; the owner read 614 and 729 at ECU 5)
split exactly on it: in at about 5500-5800 rpm with throttle, out on a lift or below about 5000 rpm. Every other captured car reads 1.0
there all the time. Nothing in the executable writes it by its address (the scripts probably set it through an index). Two neighbours:
`+0xF558` is a drift boost (1.11 to 1.325 on many cars), `+0xF54C` a 0.5-1.0 cut while drifting (all cars). **The ECU:** ECU 5 and ECU 3
give the same `F55C` (1.4) and nearly the same `F558` (1.31, 1.30); the peak differs (729.6 against 674.7 kW) while the listed maximum
(451 kW, 760 Nm) and every multiplier stay the same, so the ECU acts on the engine's base output. ECU 0 and 1 were not measured; an in/out
gauge does not need them. The second turbo has no pressure of its own in the state, so the mod shows it as in or out:
`ProLayout::secondTurbo` (moves with the layout), `ProData::secondTurboFactor`, `TwinTurboMemory` in `car_source` (a car model counts as
a twin from its second turbo's first kick-in until the game closes, the owner's choice; keyed by the class of the vehicle the
race-progress object holds, e.g. `BP_13212_C`; a car chosen another way is a twin for that drive only), `Reading::boost2` (1 in, 0 out)
with `kHasBoost2`. How the pro skin shows it: `meters-skins.md`.

**G-force, checked against the third capture (2026-11-30).** The state holds the car's acceleration vector at `+0x4B0` (about 16 m/s2 in size; it is what `GetLateralG` reads, so my first note had the two vectors the wrong way
round) and three unit vectors that turn with the car at `+0xD9A0` (right), `+0xD9B0` (up, the one that moves least) and `+0xD9C0` (forward), 16 bytes apart. G on an axis = dot(acceleration, axis) / the divisor at
`+0x453D4` (9.81). **Forward G** (axis `+0xD9C0`) follows the change of speed with a correlation of +0.63 to +0.67 at 4 samples a second, so the vectors are right; **lateral G** (axis `+0xD9A0`) is the game's own
formula; **vertical G** (axis `+0xD9B0`) moves with bumps. Ranges seen: lateral -5 to +7 g, forward -6.8 to +3 g (walls and collisions included; a dot display should cap near 2 g). Open: the sign convention
(which way is positive when turning right) needs a known turn, and suspension travel per wheel is not identified (the per-wheel structures hold loads and forces, which may be shown instead).

**Built (2026-12-01): the data layer and the `pro` skin.** `src/meters/gamemem/pro_data.*` reads boost (`+0xF5AC` over the maximum, only when the charge type is not 0), the four tyre temperatures (mean of three kelvin
readings each, rear left, rear right, front left, front right), G-force (acceleration `+0x4B0` against the axes `+0xD9A0/B0/C0` over 9.81, forward and lateral) and live power and torque, all relative to the engine speed's place in
the state. The four fields that have the game's own getters (charge type, max boost, power, torque) must sit where the layout says, moved by the same distance as the engine speed, or the extras are switched off and the log
says so (`gamecheck.exe` prints the same check for a game update). The owner's layout decisions: dial in the middle, extras around it; tyres blue under 60, green 60 to 95, red over 95; power bar under the speed with the figure
under the bar; boost gauge numbered; tyres as a two by two FL, FR, RL, RR under the boost gauge; G meter on the dark face under them; no boost gauge for a naturally aspirated or electric car. Not yet confirmed on a real
screen. The G dot's direction (and so `flip_x`, `flip_y`) waits for the owner's known left and right turns.

- **Electric motor power (2026-12-02):** the engine's power (+0xF5D4) reads 0 on an electric car, so the skin showed 0 kW. The motor's own power is a float in watts at **+0xF670** and its torque at **+0xF674** (the electric speed is +0xF66C): in two electric drives F670 rose to 1669 kW and 2167 kW and fell again with speed as the torque fell, and it is exactly 0 on every combustion car in all six captures (whose engine power reaches 1236 kW, so the old three-digit display was cutting real numbers). `ProData.powerW` is the engine's plus the motor's. The pro skin shows four digits and its bar spans 1000 kW (a fuller bar is clamped; the number is not).
- **Electric car on the grid (2026-12-02):** its engine reads 0 rpm even standing, so `CarLooksDriven` hid it until it moved. A car in gear with a motor limit (`elecMax` 500 to 40000, which no combustion car has) now counts as driven. Not yet known: whether an electric car in the garage is in neutral (gear 0, still hidden); the "not being driven" log line now prints gear, rpm, motor limit and speed so the next run shows it.

**Maximum power (2026-12-02).** The car's claimed maximum power: `GetEngineMaxmumPower` (state +0xF60C in the studied build), `GetElectricalEngineMaxmumPower` (+0xF6A8) and `GetSecondElectricalEngineMaxmumPower` (+0xF6F0), in watts; the game's `GetEngineHorsepower` adds the three. Seen in the captures: 417.6 and 1213.3 kW on combustion cars, 1669.1 kW on the motor of an electric car (equal to the peak of its live motor power), a second motor of 40.3 kW once. Live power stays below the claim (997 kW against 1213 kW). The pro skin's power bar fills live power over this sum (`max_value=auto`).

**The power number against the real push (2026-12-03, the owner's capture of 17:17-20:43: three rally stages of the new rally event and six normal drives, 3566 records).** The owner saw the pro skin's power at about 50-80 kW while the rally event's boost made the car faster. The capture shows this is neither the boost nor the rally: `GetEnginePower` (state +0xF5D4) is the engine model's own output, and the game moves the car with more than that on straights in every race. The push the car really gets was worked out from the speed change and the car's mass (`GetCarMass`, state +0xD960, a float in kg; `GetCarInvMass` +0xD964): over all records with the car above 20 km/h and not braking, the engine number runs slightly against it (correlation -0.15 to -0.25 on the rally car, 892 kg, claimed 393 kW; -0.31 to -0.48 on 1380 and 1700 kg cars). Examples: the rally car gaining 4-5 m/s2 at 60-110 km/h (100-160 kW of push) while the engine reads 11-38 kW at full boost; the 1700 kg car pushed with 400-500 kW on a straight while the engine reads 70-80 kW, and the other way round out of corners (engine 290-350 kW, the car barely gaining speed). The real push stayed below each car's claimed maximum. Guess, not verified: the game's arcade layer adds the push outside the engine model; its code has `SetStraightawaySpeedUp` (writes a clamped float at +0xC4C of the object the car keeps at +0x40), `m_straightawayBuffMultiplier` and `m_enginePowerMultiplier` in the car's dynamics specs, and `GetDriftingSpeedMultiplier` (state +0x4536C, the last of a 60-byte block of drift settings at +0x45334 that the car copies to its component; it stayed 1.0 in every whole-state copy of the rally stages, as did the byte at +0x4527C (1) and the float at +0x45280 (1.0)). `GetWheelLongitudinalForce` (state +0xFB70 + wheel x 0x3C0) reads 0 in every copy: the game does not fill it in play. Analysis scripts of that evening read the file with `tools/analyze-capture.py`'s reader; what the power number should show is the owner's decision.
