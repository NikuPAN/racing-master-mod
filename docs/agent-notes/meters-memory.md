---
name: meters-memory
description: How the meters mod reads the player's car from the game's memory (src/meters/gamemem), what was verified on the installed build and what only the first real run can confirm, the log lines to read, and what to do after a game update
type: reference
---

**Decision (owner, 2026-11-27):** the README's "no game memory" promise was made for the music player and does not bind the meters.
The meters read the player's car from the game's memory, read only. The earlier plan to read the game's own meter off the screen
(plan steps 6-9: capture ring, digit learning, calibration window) is therefore not built; it would return only as a fallback if a
game update broke this route. Background and rejected routes: `meters-research.md`.

## What the car looks like in this build (verified on disk, 2026-11-28)

Build `43bf8d49b58 2f4624708 202610090008`. The executable keeps a table of native functions (pairs of a name pointer and the exec thunk).
`GetEngineRPM`, `GetEngineRevLimitRate`, `GetSpeedKPH`, `GetCurrentGear`, `IsPlayer` and 632 other functions belong to one native class,
a car object whose pointer at `+0x38` leads to the car's physics state. Each exec thunk calls a getter of a few instructions. Read from
those instructions (and reproduced by `out\gamecheck.exe`):

| Number | Where | Unit |
|---|---|---|
| engine speed | `*(float*)(state + 0xF618)` | rad/s; times 9.549296 = rpm |
| rev limit | `*(float*)(state + 0xF50C)` | rad/s; times 9.549296 = rpm |
| speed | `*(float*)(state + 0x10888)` | m/s; times 3600 then 0.001 = km/h (two multiplies in a shared conversion) |
| gear | `*(int32*)(state + 0xF7B0)` | the game's own number; `GetIsUsingReverseGear` is `== 10`, `GetIsUsingTopGear` compares with `state + 0xF7C8` |
| player | `*(int32*)(*(*(*(object + 0x40) + 0x8B8) + 0x2E8) + 0x698) == 0` | `IsPlayer`; the other cars are not the player's |

`state` is `*(object + 0x38)`. These numbers are for this build only: the mod does not contain them, it decodes them at run time
(`car_decode.cpp` recognises the few instruction shapes the getters use), so a game update that only moves fields is followed.

## How the mod finds the car (`car_source.cpp`, `ue_reader.cpp`)

1. **The tables.** Unreal 4.26's name pool (`FNamePool`) and object array (`GUObjectArray`) are not exported. Both are found in the
   executable's writable data by shape and then checked by content: block 0 of the name pool starts with the names `None` and
   `ByteProperty`; the object array's chunks hold objects whose names resolve through the pool. The object layout (name at 0x18, class
   at 0x10, outer at 0x20) is confirmed by finding the class `Object` as an instance of `Class`; the super-class field of a class is
   calibrated against the chain Class > Struct > Field > Object (0x40 in 4.26).
2. **The getters.** The five names are searched in the executable's non-code sections (each preceded by a 0 byte), then the pointers
   to them; a pointer pair whose second word is a thunk that decodes counts (the game also has construct stubs under the same names,
   which do not decode and are passed over).
3. **The class.** The function objects of those names in the object table; the class that owns the most of them, confirmed when the
   function object holds the decoded thunk's address.
4. **The car.** Objects of that class or a subclass (memoised super-class walks) that have a state behind them (the class's default
   object has none); among them the one the game's `IsPlayer` test says is the player's. If that test is not recognised, or flags
   nobody, the car whose engine is running is taken and the log says it could not tell.
5. **Sampling.** About 120 times a second: guarded reads of four numbers, plausibility ranges, published to `Channel` (one writer).
   Every 250 ms the object is checked to still be in the table; a car that left the table (race over) is let go and the sweep for a new
   one repeats every 2 s. The thread runs at below-normal priority and never touches the game's frame thread.

Everything is read only through `ReadMemory` (structured exception handling around a copy): a stale pointer is a `false`. Nothing
writes, hooks or calls game code. A fault cannot reach the game; a bug can only make the skin show nothing.

## What the first real run must confirm (nothing below has run inside the game yet)

The stand-in game of the tests uses the layouts below; only the game can say whether it matches. The log says exactly which step failed:

- `the game's memory: name table found` / `object table found (N objects)` / `object layout confirmed (...)`. If a step fails the log
  says which table was not found or which calibration failed; the mod then retries every few seconds (20 s after five failures) and the
  skin shows nothing. Assumed: `FNamePool` block pointers at +0x10, entries as this build has them (read from the owner's first run, 2026-11-29: a 4-byte id, a 2-byte header with bit 0 wide and the length in the bits above it, the characters, the next entry on a 4-byte boundary, an index counts 4 bytes; standard 4.26 differs and is not recognised any more); `FUObjectArray.ObjObjects` at +0x10 (objects, preallocated, max, num, max chunks, num chunks), items of 24 bytes in chunks of 65536;
  `UObject` name at +0x18, class at +0x10, outer at +0x20, index at +0x0C; `UStruct` super-class at +0x40; `UFunction` keeps its native
  function pointer within 0xF0 bytes after +0x30 (used only to confirm the class; without it the class is chosen by name).
- `the car's class is "..." (its functions point at the code found)`. The class name is the first real piece of information; if it says
  `matched by name only` the `UFunction` layout assumption did not hold, which does not break anything.
- `car 1: "<object>" of class "<class>", ... <- read`: every car with a state, whether the game says it is the player's, its engine
  rpm. **The meaning of `IsPlayer` is read from code, not observed**: it is `value == 0` of an integer three pointers away. If it flags
  every car, or none, the log shows it and the fallback (the running engine) applies.
- `first reading from the game: V km/h, R rpm, rev limit L rpm, gear G (the game's own number)`. Compare with the game's own meter. The
  gear mapping in `ToGear` (0 neutral, 1-9 forward, 10 reverse = -1) is **assumed** from `GetIsUsingReverseGear`; the skin's gear shows
  whatever that gives, so check neutral, first gear and reverse against the game's own digit.
- `the car is gone (...)`: the race ended; the next car is found by the sweep.

**First real run, 2026-11-29 (owner, throwaway account): the skin did not appear.** `mod.log` said `the name table was not found in the executable's data`, repeating every few seconds, so UE 4.26's `FNamePool` shape (lock, current block, cursor, block pointers at +0x10) is not what this build has (or its first names are not `None` then `ByteProperty` in the 2-byte-header form). The program's sections: `.data` is 220 MB (mostly zero-filled), plus `.detourd`, `.msvcjmc` and a writable `.7w11` (protector sections). Nothing else of the chain ran. Since then the first failure also writes a one-time report (`UeReader::DiagnoseNamePool`): it searches every committed writable region of the process for `None` and `ByteProperty` side by side and for pointers to them, and logs lines starting `meters: name table clue:` (where the names are, where the pointer to them is, and the bytes around both). What they showed: the pool is in the program's data at the 4.26 offsets (current block and cursor, then the block pointers at +0x10; 13 blocks of 0x40000 bytes), only the entries differ (see "Assumed" below); the finder was changed to that format the same day. Second run (same day): the name table, the object table (27 thousand objects and more as the game loads) and the five getters were found; `UStruct`'s super-class field is at 0x50 here, not 0x40 (calibrated), and the offsets from the getters are the ones `gamecheck.exe` printed (rpm 0xF618, limit 0xF50C, speed 0x10888, gear 0xF7B0). Finding the car's class then failed without a word because the outer-object field is not at 0x20 either: it is now calibrated against the package of the root class, and the failure paths log the first bytes of an object. The next unconfirmed steps are the class, the cars and `IsPlayer`.

**Fourth run, 2026-11-29: it works in a race.** The outer-object field is at 0x28 (calibrated), the car was found, and in a race the skin showed 210 km/h and gear 5, matching the game's own HUD. The lobby has no car at all until a race loads; after a race the garage/results scene holds a car whose engine reads 0 rpm and speed 0 and the skin showed there too. The first rule (hide at 0 rpm and 0 km/h) was not enough: the owner's next run showed the skin in the garage, whose car idles at about 800 rpm in neutral (gear 0, 7 forward gears) at 0 km/h, with a 0.2 s blip into gear 2; on the grid the race car is in gear 1 at 864 rpm. Now `CarLooksDriven` (`car_source.h`) says a car that is moving, or has a gear other than neutral and a live engine, is driven; a neutral car that is not moving is not; `DrivenFilter` shows after 400 ms of driven and hides after 300 ms of not. A race car stopped in neutral therefore hides the skin until it moves (to confirm in the game). Odd, and left alone because it reads correctly: the "car class" chosen is `CarBlueprintFunctionLibrary` and the candidates are objects of unrelated blueprint classes (`HallBehaviour_C`, `Offroad_C`...) that have a car state behind pointer +0x38; the game's own IsPlayer test still picks the right one. Not yet seen: neutral and reverse gear numbers, a second race in the same session (it did find the next car), other cars (AE86, electric).

**Kind-of-car getters (2026-11-29, owner's request: D for an electric car, V for a variable gearbox, a speedometer scale per class).** The finder also looks for `GetTopGear`, `GetMaxSpeed`, `GetEstimatedTopSpeed` and `GetCarClass` (optional; `gamecheck.exe` prints each). On the installed build only `GetTopGear` decodes: an int at +0xF7C8 of the state, read as the car's number of forward gears; one forward gear shows as D (`kGearDrive`). The other three are not native getters of this shape (not decoded), so the speedometer scale is guessed from the speed reached (`EffectiveTopSpeed`), and V (a variable gearbox) has no source yet. The log now prints `this car: forward gears N, class N, GetMaxSpeed, GetEstimatedTopSpeed` at the first reading and `gear is now N in the game's numbers (forward gears of this car: N)` for the first 40 gear changes; one lap in an electric car and one in a variable-gearbox car, then a look at those lines, tells what V needs. Not yet seen in the game.

**What the 2026-11-29 test session showed (owner, throwaway account) and what was read from the game's code.** Skin works in races with a normal car, an electric car with one gear (shows D),
a two-speed electric car (the Audi, real rpm, shows 2) and reverse (R). The game's own display shows V for a Honda Fit (CVT): the car state has 6 forward gears and the gear stays 1, so V cannot be told
from the gear fields; `GetTopGear` is 1 for the one-gear electric car, 2 for the Audi, 6 or 7 for ordinary cars. The one-gear electric car (Pininfarina Battista-like) reads 0 engine rpm while moving; its motor's speed
is a float at +0xF66C of the state and the motor's limit at +0xF688 (also the byte at +0xF668 is "electric engine enabled"), found by reading `GetElectricalEngineRotationRate` and `GetElectricalEngineMaxRotationRate` in the executable
(`tools/` Python with capstone, read only, nothing run); the finder decodes those two as optional getters and a moving car whose engine reads under 50 rpm takes the motor's speed and limit. `GetCarClass` is a member of
the actor object (the object whose pointer at +0xC0 is the car state): it copies a string from +0x1278 (pointer) and +0x1280 (count); the finder sweeps the object table for that actor and logs the text as
`this car's class text (GetCarClass)`. The game has four classes (the owner's garage tabs): Extreme (極限組), Performance (性能組), Sport (運動組) and Off-road (越野組, "rally"); some tracks allow only some. The text's mapping to those is unknown until the next log.
The first reading of each car (ten at most) also writes `state dump N +offset: hex` lines, the car state from +0xF3C0 to +0xF9C0, so a variable-gearbox car can be compared with ordinary ones offline (tell which car was which).
Skin gear glyphs: D (one forward gear) works; V does not yet. The tachometer's electric fallback is untested in the game.

**Other players on the track (owner, 2026-11-29: the skin showed another player's rpm and speed).** The IsPlayer test is true for every car the finder lists, so the choice fell to the highest rpm. The game's own record is used now: the native function `GetPlayerVehicle` returns a pointer at +0x68 of its manager object (decoded from its code; the finder finds the manager class through the function's object and the manager's instance in the object table) and that vehicle reaches the car state through either the car object's pointer (+0x38) or the actor's (+0xC0); whichever leads to a state that reads like a car is used. Once this route has worked in a run, an empty manager (between races) never falls back to the IsPlayer test. The log says `the local player's vehicle is the one the game's own GetPlayerVehicle holds` with the object, its class and which pointer was used; if that line is missing the old route is in use. Tested against the stand-in game with a rival that also claims to be the player and revs higher; not yet seen in a real multiplayer race. Class text seen in the owner's run: `A` and `B` (from `EGOVehicle`).

**Race finished (owner, 2026-11-29: the gauge should stop when the race is over or the driver is out of the car).** `GetIsFinished`'s exec thunk reads a byte at +0x6B8 of an object of its owner class (decoded from the thunk's code, which has the read inside it); the finder finds the owner class through the function object, picks the object whose pointer at the actor's state offset is the car's state (else the only object), and reads the byte with each sample. The flag is trusted only after it has been seen off while the car moved (at least 5 km/h): an object that merely looks like it would otherwise hide the skin in a race. Once trusted, a flag that turns on hides the skin until the next car is found. The log says which object it reads (`the race-finished flag ...`) and `the race-finished flag is now N (trusted ...)` on each change. The game also has `InPlayerVehicle`, `InCar` and `SetInCarViewMode` names (not decoded: the driver leaving the car is not detected yet except by a neutral, standing car). Not yet seen in a real race.

**Which car is the player's: what the 2026-11-29 multiplayer logs showed, and the rule now (owner: "I just want effective result", no guessing).** Facts from the log: a multiplayer race has 8 vehicle components (`EGOVehicleComponent`, found as the owner of `GetIsFinished`) with a car state each; the IsPlayer test is true for every object the old search listed, so the old guess (highest rpm among them, taken once when the race loads) landed on whichever car it landed on; the PlayerController holds a `DefaultPawn` (a spectator pawn), not a car, so possession is not the way; `GetPlayerVehicle` belongs to the class `EGORacingProgress` (2 objects in the lobby, then 1), whose +0x68 held nothing in the lobby, and its value during a race has not been seen yet. The rule now (`FindByRacers`): list the vehicle components with a plausible state; if the race-progress object holds a vehicle that is one of them, or the pawn/actor that owns one (the component's first 0x400 bytes hold it) or that holds one (its first 0x1000 bytes), that car is the player's; if there is exactly one car and the record names nothing, it is the player's; otherwise **nothing is shown** (`N cars are on the track and none can be told as yours yet`). The IsPlayer guess is only used when no component can be listed at all. The log at the first reading and 15 s into a race lists every car (`racer N: ... km/h, rpm, limit, gear`), what each race-progress object holds and how it relates to the cars, and what the camera manager's actors are (`view target:` lines: the standard "what the camera looks at"). **Verified in the owner's first multiplayer test of the rule (2026-11-29, 8 cars):** the race-progress object held the actor `BP_10022_C`, which relates to exactly one of the 8 components both ways (the component's first bytes hold it, at +0x28 it holds the component); that car was read from the first reading to the finish (the same one at 15 s), its finished flag turned on at the finish and the gauge went away on the podium. The camera manager's actors are camera and controller actors (`BP_PlayerCameraManager_C`, `RaceController`, `CineCameraActor`/`EGOCameraActor`), not the car, so the view target is no signal (its diagnostics were removed). After a race the 8 components stay but their states stop reading like cars, which made the old IsPlayer guess pick UI objects (`UIComp_GradesResult_...`): the guess is now gone entirely (no car is shown unless the record names it or it is the only car). Still to verify: a second race, a race where the same car is driven by others, and a lone-car mode (time attack with a recorded rival).

**A race restarted from the pause menu (the owner's run of 2026-12-04, 0.5.0 with `display=frame`): the gauge stayed hidden until he left the race.**
`mod.log`: at the restart (20:50:45) the race-finished flag of the car read turned on at 174.8 km/h, the car stayed alive and readable, its
numbers froze (51 km/h for 40 s, the pause detector's "stopped changing"), and the 250 ms check (the race-progress object still holds the same
vehicle pointer) never fired; only leaving the race (20:52:07) let the car go. So the game keeps the record's object and its vehicle and gives
the player a new car beside the old one; which shape exactly is **not verified** (no log showed the objects during the restart). Two shapes are
handled (`PlayerCarChanged`, `ChooseByManagers`, both in the fake game's `SetFakeRestart`): the same pawn now holding only a new component while
the old component still points at the pawn (RelateToRacers then takes the one the held object holds itself, bit 4), or a second race-progress
object naming a new car (the one whose race-finished flag is off is taken). While the skin is hidden for any reason the reading thread asks once
a second whether the record now leads to another car and switches to it as a new drive. 5 s after the skin hid it also writes the racer lines
once per drive, so the next restart's log shows the objects if neither shape matches.

**Car class letters (owner's answers, 2026-11-29):** `GetCarClass`'s text (read from the vehicle component at +0x1278, an FString) is `A` for an Extreme (極限組) car and `B` for a Performance (性能組) car. `C` is Sport (運動組, the owner's third race of 2026-11-29); the Off-road (越野組) letter has not been matched yet. The reading's top speed comes from it (`ReadingFromSample`): A gives 360 km/h, B 300 and C 260 (the owner's scales, 2026-11-29), so the skins' speedometer scales (`top_speed_range`) follow the class; any other letter leaves the speed-based guess in place. When a Sport or Off-road car is driven, note the letter in the log.

**Garage and the variable gearbox (owner's run, 2026-11-29, 24 screenshots/logs).** In the garage the gauge showed while he picked cars: the showcase car is the lone car with a state, and the lone-car rule accepted it (the record is empty there). A lone car is no longer taken unless the record names it; time attack with a shadow rival has 2 cars and the record names the player's (seen). The Honda Fit (V in the game's HUD, 6 forward gears, class C) showed gear 1: comparing the 1536-byte state dumps of the Fit with those of an Extreme (7 gears), a Performance (6), a Sport (5), two garage cars (7, 2 gears), the only dword that is 1 for the Fit and 0 for all six others in the region near the gear is at 0xF7D8 (0x10 beyond the forward-gear count at 0xF7C8; the float at 0xF7D4 differs per car, 0.315 for the Fit). No instruction in the game's code reads 0xF7D8 (searched every disp32 form), so it is an observation from one variable-gearbox car, not a decoded field: `CarSample::gearboxFlag` reads it relative to the decoded gear-count field and a flag of exactly 1 shows V (`kGearVariable`); the log prints it for each car (`variable-gearbox flag N`) and with each gear change. To confirm: every car the game shows V for must read 1, every other car 0. Dumps 3, 5 and 7 of that log were UI objects picked by the old guess (the guess is gone).

If the game updates: run `out\gamecheck.exe` first (it maps the installed executable's file and runs step 2; no game needed). `5 of 5
getters recognised` means the code shape is unchanged and the offsets it prints are the new ones. A getter that is `NOT RECOGNISED`
means its instructions changed shape: read the getter in a disassembler and extend `car_decode.cpp` with the new shape (and a test
using the real bytes, as `meterstest_decode.cpp` does).

## Tests

`meterstest.exe`: `meterstest_decode.cpp` (the real instruction bytes of this build, moved fields, changed shapes) and
`meterstest_gamemem.cpp` (guarded reads, the tables, the class, the cars, loss and recovery, the player flag moving, sample to reading).
The stand-in game (`tools/testhost/meters/fake_game.cpp`) has the table shapes above, getters with other offsets (engine speed at
0x1618, not 0xF618), a decoy table entry under each name, a class derived from the car class, a default object without state, an AI car
and the player's car. Host run 55 runs the mod's thread against it and checks the skin pixel by pixel as run 49 does, with no demo and no
typed rev limit. A deliberately inverted `IsPlayer` test fails 6 of the cases (checked once).

## The game update of 2026-12-02: one shift for every field is wrong

The game was updated on 2026-12-02 (19:54). The engine speed went from 0xF618 to 0x13668 in the car's state (all fields from the engine on moved by 0x4050,
which the pro skin's "layout moved by the same distance as the engine speed" rule followed), **but the acceleration vector (0x4B0) and the car's axes
(0xD9A0...) did not move**, so the G meter, which had been shifted with the rest, read nothing and stayed hidden. Found by reading `GetLateralG` in the new
executable (exec thunk, getter `mov rcx,[rcx+0x38]` ... `jmp body`, body `cmp byte [rcx+flag],0` / `movups xmm2,[rcx+axis]` / `movups xmm1,[rcx+accel]` ... `divss xmm0,[rcx+divisor]`)
and confirmed on a capture of that build (axes unit length in all 1326 records, lateral G -6.7 to +5.7).
Since then: `DecodeLateralGetter` (`car_decode.cpp`) reads those four places from the game's own code, `CarFinder` uses them (log line "the G-force is read from the
places GetLateralG uses"), and without the decode `ProLayoutFor` keeps the acceleration and the axes unmoved and shifts only the divisor and the flag. The flight
recorder follows the same rule since 2026-12-03 (`RecorderWrite`'s `shift`, `CarFinder::LayoutShift`): the blocks of the engine's fields (1, 4, 8, 9, 10) are read
at the studied place plus the shift, the others stay put, the whole-state copy grows by the shift, and the capture's header says `layout shift:` with every
block's real base, which `tools/analyze-capture.py` reads (run 55b checks it against the stand-in game's shift of -0xE000). After any game update run
`out\gamecheck.exe` and compare its GetLateralG line.

## Risks the owner has accepted

The ban risk of reading game memory is unknown (NEProtect watches this game; a read from inside the process is something it can see).
The mod never writes game memory, never hooks game code, never calls game functions and never tries to hide; if the game blocks the DLL,
stop and tell the owner (`CLAUDE.md`, "No anti-cheat bypass").

**The game update of 2026-12-03 (the executable dated 01:32): back at the studied places.** `out\gamecheck.exe` on it: the engine speed at 0xF618 again, 5 of 5 getters, GetLateralG decoded at the studied places (acceleration +0x4B0, axes +0xD9A0, flag +0x453D0, divisor +0x453D4), the extras' layout moved by 0. The owner's run of 2026-12-03 17:17 logged "GetLateralG was not decoded" in the game although the same file decodes in gamecheck; with a shift of 0 the fallback reads the same places, so the G meter is right on this build, but after a future move the in-game decode must be checked (cause not found yet).
