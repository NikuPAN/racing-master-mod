---
name: meters-rally
description: Telling the rally event apart, so the pro skin's power can show the real push there and the engine's power elsewhere; what the car's state does not hold, the log-only probe of 2026-12-03 that found the game's Rally_C (removed before 0.4.0), and the game runs that confirmed it
type: project
---

**The owner's instruction (2026-12-03):** "Let's show real push numbers in rally mode, if you can ever detect rally mode, otherwise engine power."
The real push is the car's mass times how fast its kinetic energy grows over a quarter second (`src/meters/gamemem/push_power.h`, tested in
`meterstest_push.cpp`); the engine's power is `GetEnginePower` (state +0xF5D4), what the skin shows in every other event. Why the two differ: `meters-capture.md`, "The
power number against the real push".

**Why:** the rally event's boost moves the car with up to 530 kW while the engine number reads 23-71 kW at those moments, which the owner noticed as
"about 50-80 kW while the car went faster". In the other events the owner wants the engine number kept.

**How to apply:** built on 2026-12-03 (branch `meters/rally-power`): `CarFinder::CheckRallyEvent` (below) decides, and in the rally event, with the
car's mass read through `GetCarMass`, the power figure shows the push, the torque shows the push over the engine's angular speed (0 below 600 rpm),
and the bar still compares with the car's claimed maximum. Every other event shows the engine's number as before. The log says which, once per
change ("the power figure shows ..."). **Seen in the game (2026-12-03, 21:58-22:03):** in a rally stage `GetCarMass` decoded at 0xD960, the car
read 1188 kg, "this drive is the rally event (... 6 of the 6 cars ..., the player's car among them)" and then "the power figure shows the push the car
really gets"; the owner: "the number looks okay". A second drive, alone on the track at 892 kg, read "not the rally event (0 of the 1 car)" and kept the
engine number. The first "the power figure shows the engine's number" line of a rally drive comes a few milliseconds before the sweep decides; expected.

## What the car's state does not hold (verified on the capture of 2026-12-03, 17:17-20:43)

The three rally stages (20:36, 20:37, 20:41, the Maxi 5 Turbo, 892 kg) and the other drives were compared field by field over the 223 whole-state
copies. Nothing in the car's state is set in the rally stages and clear elsewhere, except the motor limit of 8000 rpm at +0xF688 and the tuning key 1205
in the tuning string (+0xDBF1), and both belong to that car, not to the event (the car was only driven in the rally event). Two Xsara WRC drives at
17:19 and 17:27, alone on the track with pauses, may have been the rally tryout and show neither. The drift settings block (+0x45334..+0x45370,
`GetDriftingSpeedMultiplier` +0x4536C) stayed at its defaults in every copy. So the event has to be found outside the car.

## The probe (2026-12-03, `src/meters/gamemem/scene_probe.cpp`, log only; removed before 0.4.0)

Lines in `mod.log` that start with `meters probe:`. **Removed again for the 0.4.0 release** once `Rally_C` was found and confirmed: it wrote about
130 lines of names into every game run's log and swept the object table at every drive for nothing the skin used. It is in commit 0e11be7 if an
event ever needs telling apart again (bring it back on a branch, never in a release). `UeReader::ForEachName`, its name pool walk, stays (tested in
meterstest); the stand-in game keeps the world and game mode named "Rally" as decoys the rally check must not fall for.

- **Once per game run, when the game's tables are found:** every name in the name pool that holds `rally`, `lali` (拉力 in pinyin, only where a word part
  starts, because `HorizontalAlignment` holds it too), `wrc`, `drift` or `boost`, with a count per word (at most 100-200 listed per word). Enum values
  show up here as `ESomething::Rally`, properties as `bIsRally`, classes as `BP_Rally..._C`.
- **At the first reading of every drive (at most 16 per game run):** a sweep of the object table logging every `World` object with its package (the
  map's path, e.g. `/Game/Maps/...`), the number of `Level` objects, every game mode and game state object (classes deriving from `GameModeBase` or
  `GameStateBase`) with its class chain, and every object whose name or class holds a probe word, grouped by class with three examples and their
  outer objects. Default objects (`Default__...`) are skipped. The sweep's time is logged (expected: a few ms at 30,000-60,000 objects).

## What the first run must show, and what each answer means

The owner's run: one rally stage and one ordinary race on the throwaway account, then `mod.log`.

| What the probe shows | Detector | Next step |
| --- | --- | --- |
| A world, package or game mode name that differs between the rally stage and the race and names rally | that name, read once when a car is found | wire the push in for it |
| Only names in the pool (an enum value, a property) | the property holding the event type | find the object that has it, read its value; one more run |
| Nothing that differs | none | ask the owner; the engine number stays |

## The answer of the first probe run (2026-12-03, 21:37-21:44: one rally stage, one ordinary race)

- **The detector:** in the rally stage every car on the track (6 of 6) held an object of the class `Rally_C` (`/Game/EGO/AssistConfig/Rally`,
  the game's rally driving-assist configuration) whose outer is named `EGOVehicle`, with `LaunchController_Rally_C`, `SteerSpeed_Rally_C` and
  `DriftState_Rally_C` beside it. In the ordinary race no car held one (0 of 8; they hold `DriftState_C` instead). `CheckRallyEvent` sweeps for it at
  the first reading of a drive and again 15 s in (about 15-25 ms at 66,000-82,000 objects).
- **Not usable:** the game mode is `RaceGameMode` in both; the rally stage's map is `/Game/gr/maps/offroad_demo/...` (no "rally" in it) and the race's
  `/Game/gr/maps/harbin/...`; the rally UI widgets, fonts and textures stay loaded into the next race.
- **The vocabulary:** the name pool holds only six names with "rally" (`GenerateRallyTimerPointsTransform`, `RallyBuff...` UI names); 128 with
  "drift"; 16 with "boost" (`SetBoostingPatch`, `GetBoostEffect`, `checkUUBoosting`, `TurningBoost` and the engine's charge getters). The rally boost
  itself was not looked for further: the push shows its effect whatever it is called.
- **Open:** whether `Rally_C`'s outer is the same object as the vehicle component the finder reads (the log line says "the player's car among them"
  or not), and whether other events (the Xsara WRC tryout, ice drift races) give their cars a `Rally_C` too.
