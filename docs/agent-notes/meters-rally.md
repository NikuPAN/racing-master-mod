---
name: meters-rally
description: Telling the rally event apart, so the pro skin's power can show the real push there and the engine's power elsewhere; what the car's state does not hold, the log-only probe of 2026-12-03, and what its first game run must show
type: project
---

**The owner's instruction (2026-12-03):** "Let's show real push numbers in rally mode, if you can ever detect rally mode, otherwise engine power."
The real push is the car's mass times how fast its kinetic energy grows over a quarter second (`src/meters/gamemem/push_power.h`, written and tested
but not yet wired in); the engine's power is `GetEnginePower` (state +0xF5D4), what the skin shows today. Why the two differ: `meters-capture.md`, "The
power number against the real push".

**Why:** the rally event's boost moves the car with up to 530 kW while the engine number reads 23-71 kW at those moments, which the owner noticed as
"about 50-80 kW while the car went faster". In the other events the owner wants the engine number kept.

**How to apply:** nothing switches to the push until a rally detector is proven in a real game run. Until then the skin shows the engine number in
every event, and that is correct by the owner's instruction.

## What the car's state does not hold (verified on the capture of 2026-12-03, 17:17-20:43)

The three rally stages (20:36, 20:37, 20:41, the Maxi 5 Turbo, 892 kg) and the other drives were compared field by field over the 223 whole-state
copies. Nothing in the car's state is set in the rally stages and clear elsewhere, except the motor limit of 8000 rpm at +0xF688 and the tuning key 1205
in the tuning string (+0xDBF1), and both belong to that car, not to the event (the car was only driven in the rally event). Two Xsara WRC drives at
17:19 and 17:27, alone on the track with pauses, may have been the rally tryout and show neither. The drift settings block (+0x45334..+0x45370,
`GetDriftingSpeedMultiplier` +0x4536C) stayed at its defaults in every copy. So the event has to be found outside the car.

## The probe (2026-12-03, `src/meters/gamemem/scene_probe.cpp`, log only)

Lines in `mod.log` that start with `meters probe:`.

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

## What is ready for the switch

`push_power.h` (`PushPower`, tested in `tools/testhost/meters/meterstest_push.cpp`, both untracked until they are wired in), the car's mass at state
+0xD960 (`GetCarMass`, a float in kg; its getter is `48 8B 41 38 48 85 C0 75 04 0F 57 C0 C3 F3 0F 10 80 60 D9 00 00 C3` on the build of 2026-12-03
01:32, the same shape as the other float getters without a scale), and the owner's earlier choice of the push for the power figure, its bar (over the
claimed maximum) and the torque (push divided by the engine's angular speed).
