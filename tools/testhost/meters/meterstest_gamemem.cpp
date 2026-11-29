// Reading the car from the game's memory (src\meters\gamemem), against the stand-in game (fake_game.h): the
// same table shapes as Unreal Engine 4.26 and getter code of the shape the game has, with other offsets.
#include "meterstest.h"

#include "fake_game.h"

#include "meters/gamemem/car_source.h"
#include "meters/gamemem/memread.h"
#include "meters/gamemem/ue_reader.h"

#include <windows.h>

#include <cmath>
#include <cstring>

namespace mtr {

namespace {

bool Near(float a, float b, float tolerance) {
    return std::fabs(a - b) <= tolerance;
}

}  // namespace

void TestGameMemory() {
    using namespace meters;
    using namespace meters::gamemem;

    // ---- guarded reads: a stale pointer is a false, never a crash ----
    uint32_t local = 0x12345678;
    uint32_t copy = 0;
    Check(ReadMemory(reinterpret_cast<uintptr_t>(&local), &copy, 4) && copy == local, "memory: a valid address is read");
    Check(!ReadMemory(0, &copy, 4) && !ReadMemory(8, &copy, 4) && !ReadMemory(~uintptr_t(0) - 2, &copy, 4),
          "memory: null, tiny and wrapping addresses are refused");
    void* page = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD old = 0;
    VirtualProtect(page, 4096, PAGE_NOACCESS, &old);
    const bool refusedNoAccess = !ReadMemory(reinterpret_cast<uintptr_t>(page), &copy, 4);
    VirtualFree(page, 0, MEM_RELEASE);
    const bool refusedFreed = !ReadMemory(reinterpret_cast<uintptr_t>(page), &copy, 4);
    Check(refusedNoAccess && refusedFreed, "memory: a page with no access, and a freed page, are refused without a fault");

    ImageInfo image;
    bool writable = false, executable = false;
    const bool parsed = MainImage(&image);
    for (int i = 0; i < image.count; ++i) {
        writable = writable || image.sections[i].writable;
        executable = executable || image.sections[i].executable;
    }
    Check(parsed && image.count >= 3 && writable && executable && image.Contains(reinterpret_cast<uintptr_t>(&TestGameMemory)),
          "memory: the program's own sections are read from its headers (code and writable data found)", "count=%d", image.count);

    // ---- the tables ----
    BuildFakeGame();
    Range writableRanges[ImageInfo::kMaxSections];
    int count = 0;
    for (int i = 0; i < image.count; ++i) {
        if (image.sections[i].writable) writableRanges[count++] = image.sections[i].range;
    }
    UeReader ue;
    const bool found = ue.Find(writableRanges, count);
    Check(found && ue.Ready() && ue.NumObjects() == 6000, "game memory: the name table and the object table are found in the program's data, and the layout is confirmed",
          "found=%d objects=%u", found, ue.NumObjects());
    char name[64] = "";
    Check(ue.NameString(0, name, sizeof(name)) && std::strcmp(name, "None") == 0 && ue.NameString(3, name, sizeof(name)) &&
              std::strcmp(name, "ByteProperty") == 0,
          "game memory: names resolve through the pool (\"None\" at 0, \"ByteProperty\" at 3)");
    Check(ue.Layout().objOuter == 0x30, "game memory: the outer-object field of an object is calibrated against the package of the root class (0x30 here)", "got 0x%X", ue.Layout().objOuter);
    Check(ue.Layout().structSuper == 0x40, "game memory: the super-class field of a class is calibrated (0x40)", "got 0x%X", ue.Layout().structSuper);
    const uintptr_t carClass = ue.FindObject("FakeCar", "Class");
    const uintptr_t blueprint = ue.FindObject("FakeCar_BP_C", "Class");
    Check(carClass != 0 && blueprint != 0 && ue.IsSubclass(blueprint, carClass) && !ue.IsSubclass(carClass, blueprint),
          "game memory: a class derived from the car class is recognised as one, the base class is not taken for the derived one");

    // Nothing to find in a region without the tables: no crash, no invention.
    UeReader empty;
    static uint8_t blank[1 << 16];
    Range blankRange = {reinterpret_cast<uintptr_t>(blank), reinterpret_cast<uintptr_t>(blank) + sizeof(blank)};
    Range unreadable = {0x10000, 0x20000};
    Check(!empty.Find(&blankRange, 1) && !empty.Ready() && !empty.Find(&unreadable, 1),
          "game memory: a region with no tables, and one that cannot be read, find nothing");

    // A build whose pool sits differently (a name block pointed to from a table at another offset): the shape scan
    // finds nothing, and the clue report finds the names and the pointer to them wherever they are.
    static uint8_t oddBlock[64];
    static uint64_t oddTable[8];
    const uint16_t noneHeader = 4 << 6, byteHeader = 12 << 6;
    std::memcpy(oddBlock, &noneHeader, 2);
    std::memcpy(oddBlock + 2, "None", 4);
    std::memcpy(oddBlock + 6, &byteHeader, 2);
    std::memcpy(oddBlock + 8, "ByteProperty", 12);
    oddTable[4] = ~uint64_t(0);   // not the words UE 4.26 keeps before its block pointers, so the shape scan must pass this by
    oddTable[5] = reinterpret_cast<uint64_t>(oddBlock);
    UeReader odd;
    Check(odd.DiagnoseNamePool(writableRanges, count) >= 1,
          "game memory: when the name table has another layout, the report finds the first two names and the pointer to them in writable memory");

    // ---- the car ----
    FakeCar me;
    me.speedKph = 100.0f;
    me.rpm = 6000.0f;
    me.revLimitRpm = 9000.0f;
    me.rawGear = 4;
    SetFakePlayerCar(me);
    SetFakeManagerHoldsPlayer(false);   // the first checks are of the IsPlayer test; the game's own record of the player's vehicle comes after
    SetFakeControllerHoldsPlayer(false);
    CarFinder finder;
    const bool discovered = finder.Discover();
    Check(discovered && finder.Discovered() && finder.HasRevLimitGetter(),
          "car: the getters are found through the table of native functions (a decoy entry for the same name is passed over), decoded, and the car class is found");
    Check(finder.FindCar() && finder.HasCar() && finder.Candidates() == 2 && finder.IdentifiedPlayer(),
          "car: of two cars (the class's default object has no state and is not one) the player's is chosen by the game's own IsPlayer test",
          "candidates=%d", finder.Candidates());
    CarSample sample;
    const bool sampled = finder.Sample(&sample);
    Check(sampled && sample.hasSpeed && sample.hasRpm && sample.hasRevLimit && sample.hasGear && Near(sample.speedKph, 100.0f, 0.1f) &&
              Near(sample.rpm, 6000.0f, 1.0f) && Near(sample.revLimitRpm, 9000.0f, 1.0f) && sample.rawGear == 4,
          "car: speed, rpm, rev limit and gear come out in the right units from the offsets the getters gave",
          "speed=%g rpm=%g limit=%g gear=%d", static_cast<double>(sample.speedKph), static_cast<double>(sample.rpm),
          static_cast<double>(sample.revLimitRpm), sample.rawGear);

    me.speedKph = 212.5f;
    me.rpm = 7345.0f;
    me.rawGear = 6;
    SetFakePlayerCar(me);
    finder.Sample(&sample);
    Check(Near(sample.speedKph, 212.5f, 0.1f) && Near(sample.rpm, 7345.0f, 1.0f) && sample.rawGear == 6, "car: a later sample follows the car");

    // The car leaves the object array (a race ended): the next alive check notices and lets go.
    RemoveFakePlayerCar();
    Sleep(300);
    const bool gone = !finder.Sample(&sample) && !finder.HasCar();
    Check(gone, "car: when the car's object leaves the object table the sample fails and the car is let go");
    Check(!finder.FindCar() ? false : finder.Candidates() == 1 && !finder.IdentifiedPlayer(),
          "car: with the player's car gone only the AI car is left, and it is not taken for the player's (it is the only running car, so it is used, and the log says it could not tell)",
          "candidates=%d", finder.Candidates());
    finder.Lose();
    RestoreFakePlayerCar();
    Check(finder.FindCar() && finder.IdentifiedPlayer() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f),
          "car: the player's car back in the table is found again");

    // The player's flag moves to the other car: the game's own test decides, not the order or the speed.
    SwapFakePlayerFlags();
    finder.Lose();
    Check(finder.FindCar() && finder.IdentifiedPlayer() && finder.Sample(&sample) && Near(sample.rpm, 4000.0f, 1.0f),
          "car: the car the game's IsPlayer test points at is the one read, wherever it is in memory");
    SwapFakePlayerFlags();

    // ---- other players on the track: the game's own record of the local player's vehicle ----
    // The IsPlayer test names every car there (the owner's multiplayer run, 2026-11-29), and the rival revs higher: only the manager's
    // GetPlayerVehicle tells which car is the local player's.
    SetFakeAiLooksLikePlayer(true);
    SetFakeControllerHoldsPlayer(false);   // the controller route has priority: the manager's own is checked with it off
    FakeCar rival;
    rival.speedKph = 200.0f;
    rival.rpm = 6500.0f;
    rival.revLimitRpm = 9000.0f;
    rival.rawGear = 5;
    SetFakeAiCar(rival);
    SetFakeManagerHoldsPlayer(true);
    finder.Lose();
    const bool viaManager = finder.FindCar() && finder.UsedManager() && finder.Candidates() == 1 && finder.IdentifiedPlayer();
    Check(viaManager && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f) && Near(sample.speedKph, 212.5f, 0.1f),
          "car: with a rival that also says it is the player's, and revs higher, the car the game's GetPlayerVehicle holds is the one read (through the actor's pointer)",
          "via=%d rpm=%g", viaManager, static_cast<double>(sample.rpm));
    // The game's own "race finished" flag, read from the vehicle object that points at this car's state.
    SetFakeRaceFinished(false);
    Check(finder.Sample(&sample) && sample.hasFinished && !sample.finished, "car: the race-finished flag is read, and it is off while the race goes on");
    SetFakeRaceFinished(true);
    Check(finder.Sample(&sample) && sample.hasFinished && sample.finished, "car: the race-finished flag turns on when the race is over");
    SetFakeRaceFinished(false);
    SetFakeManagerHoldsPlayer(false);   // between races the manager holds nothing
    Sleep(300);
    Check(!finder.Sample(&sample) && !finder.HasCar(), "car: when the manager lets go of the vehicle the car is let go");
    Check(!finder.FindCar() && !finder.HasCar(),
          "car: once the manager has named the player's vehicle, an empty manager never falls back to the IsPlayer test (it would pick the rival)");
    SetFakeManagerHoldsPlayer(true);
    Check(finder.FindCar() && finder.UsedManager() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f),
          "car: the manager holding the vehicle again is found again");

    // The standard Unreal way: the local PlayerController holds the pawn it drives, and the car's vehicle component points at that pawn.
    // It has priority over the manager (the manager's own class turned out to be a race-progress object in the real game).
    SetFakeManagerHoldsPlayer(false);
    SetFakeControllerHoldsPlayer(true);
    finder.Lose();
    const bool viaController = finder.FindCar() && finder.UsedController() && finder.Candidates() == 1;
    Check(viaController && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f) && Near(sample.speedKph, 212.5f, 0.1f),
          "car: the car whose pawn the local PlayerController holds is the one read, with a rival that also says it is the player's and revs higher",
          "via=%d rpm=%g", viaController, static_cast<double>(sample.rpm));
    SetFakeControllerHoldsPlayer(false);   // between races the controller holds no pawn
    Sleep(300);
    Check(!finder.Sample(&sample) && !finder.HasCar(), "car: when the controller lets go of the pawn the car is let go");
    Check(!finder.FindCar() && !finder.HasCar(), "car: with an empty controller there is no fallback to the IsPlayer test (it would pick the rival)");
    SetFakeControllerHoldsPlayer(true);
    Check(finder.FindCar() && finder.UsedController() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f),
          "car: the controller holding the pawn again is found again");
    SetFakeAiLooksLikePlayer(false);

    // ---- from a sample to what the skins draw ----
    CarSample s;
    s.hasSpeed = s.hasRpm = s.hasRevLimit = s.hasGear = true;
    s.speedKph = -87.4f;
    s.rpm = 4500.0f;
    s.revLimitRpm = 9000.0f;
    s.rawGear = 10;
    Reading r = ReadingFromSample(s, 8000, 123);
    Check(r.valid == (kHasSpeed | kHasRpm | kHasGear | kHasRevLimit) && Near(r.speedKph, 87.4f, 0.01f) && Near(r.rpmFraction, 0.5f, 0.001f) &&
              Near(r.revLimitRpm, 9000.0f, 0.1f) && r.gear == -1 && r.tickMs == 123,
          "reading: reverse speed shows as a positive number, rpm is the fraction of the car's own limit (not the typed one), gear 10 is reverse");
    s.hasRevLimit = false;
    r = ReadingFromSample(s, 8000, 0);
    Check((r.valid & kHasRpm) && !(r.valid & kHasRevLimit) && Near(r.rpmFraction, 0.5625f, 0.001f),
          "reading: without the game's limit the typed one is the fallback, and the reading does not claim to carry the car's");
    r = ReadingFromSample(s, 0, 0);
    Check(!(r.valid & kHasRpm) && (r.valid & kHasSpeed), "reading: no limit anywhere means no rpm, and the speed is still shown");
    s.hasRevLimit = true;
    s.rpm = 20000.0f;
    r = ReadingFromSample(s, 0, 0);
    Check(Near(r.rpmFraction, 1.25f, 0.001f), "reading: an engine far past its limit is capped at 125 percent of the scale");
    CarSample idle;
    idle.hasSpeed = idle.hasRpm = true;
    CarSample grid = idle;
    grid.rpm = 800.0f;
    CarSample rolling = idle;
    rolling.speedKph = -3.0f;
    CarSample garage = grid;   // idling at 800 rpm in neutral, not moving: the garage's car
    garage.hasGear = true;
    garage.rawGear = 0;
    CarSample start = grid;    // the same on the starting grid: first gear
    start.hasGear = true;
    start.rawGear = 1;
    Check(!CarLooksDriven(idle) && CarLooksDriven(grid) && CarLooksDriven(rolling) && !CarLooksDriven(CarSample()) && !CarLooksDriven(garage) &&
              CarLooksDriven(start),
          "reading: a car at 0 rpm and 0 km/h, and one idling in neutral (the garage), are not shown; an idling car in first gear on the grid and a car rolling backwards are");
    DrivenFilter filter;
    bool a = filter.Update(true, 1000);
    bool b = filter.Update(true, 1300);
    bool c = filter.Update(true, 1450);
    Check(!a && !b && c, "reading: a car is shown only after 400 ms of looking driven");
    bool d = filter.Update(false, 2000);
    bool e = filter.Update(true, 2100);   // a blip of 100 ms: still shown, and the 300 ms of not driven starts again
    bool f = filter.Update(false, 2200);
    bool g2 = filter.Update(false, 2450);
    bool h = filter.Update(false, 2500);
    Check(d && e && f && g2 && !h, "reading: a 100 ms blip does not hide it, 300 ms of not driven does");
    DrivenFilter blip;
    blip.Update(false, 0);
    blip.Update(true, 100);
    blip.Update(false, 300);   // the garage car in second gear for 200 ms
    Check(!blip.Update(false, 900), "reading: a blip of 200 ms never shows a car that was hidden");
    // An electric car whose engine reads 0 while its motor turns: the motor's speed and limit stand in.
    CarSample motor;
    motor.hasSpeed = motor.hasRpm = motor.hasRevLimit = true;
    motor.speedKph = 154.0f;
    motor.rpm = 0.0f;
    motor.revLimitRpm = 8500.0f;
    motor.elecRpm = 6000.0f;
    motor.elecMax = 12000.0f;
    r = ReadingFromSample(motor, 0, 0);
    Check((r.valid & kHasRpm) && (r.valid & kHasRevLimit) && Near(r.rpmFraction, 0.5f, 0.001f) && Near(r.revLimitRpm, 12000.0f, 0.1f),
          "reading: a moving car whose engine reads 0 rpm takes its electric motor's speed and limit");
    motor.rpm = 3000.0f;   // the engine is alive (the Audi's two-speed car): the engine's numbers stay
    r = ReadingFromSample(motor, 0, 0);
    Check(Near(r.rpmFraction, 3000.0f / 8500.0f, 0.001f) && Near(r.revLimitRpm, 8500.0f, 0.1f), "reading: a live engine's own numbers are used, not the motor's");
    int32_t g = 99;
    Check(ToGear(0, &g) && g == 0 && ToGear(1, &g) && g == 1 && ToGear(9, &g) && g == 9 && ToGear(10, &g) && g == -1 && !ToGear(11, &g) &&
              !ToGear(-1, &g),
          "reading: gears 0 to 9 are themselves, 10 is reverse, anything else is no gear");
}

}  // namespace mtr
