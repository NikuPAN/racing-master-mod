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

    // Every name in the pool, in order, with its index; the wide name after "ByteProperty" is stepped over, not cut short at.
    struct NameWalk {
        const UeReader* ue;
        int count, fillers, mismatches;
        bool none, byteProperty, blueprint;
        uint32_t last;
    } walk = {&ue, 0, 0, 0, false, false, false, 0};
    const bool walked = ue.ForEachName(
        [](void* context, uint32_t index, const char* text) {
            NameWalk* w = static_cast<NameWalk*>(context);
            if (w->count == 0) w->none = index == 0 && std::strcmp(text, "None") == 0;
            if (w->count == 1) w->byteProperty = index == 3 && std::strcmp(text, "ByteProperty") == 0;
            if (w->count > 0 && index <= w->last) ++w->mismatches;   // indices rise
            char again[64] = "";
            if (!w->ue->NameString(index, again, sizeof(again)) || std::strcmp(again, text) != 0) ++w->mismatches;   // the index leads back to the name
            w->blueprint = w->blueprint || std::strcmp(text, "FakeCar_BP_C") == 0;
            if (std::strcmp(text, "Filler") == 0) ++w->fillers;
            w->last = index;
            ++w->count;
            return true;
        },
        &walk);
    Check(walked && walk.none && walk.byteProperty && walk.blueprint && walk.mismatches == 0 && walk.fillers > 5000,
          "game memory: the walk over the name pool gives every narrow name with the index that leads back to it, stepping over a wide one",
          "walked=%d none=%d byte=%d blueprint=%d mismatches=%d fillers=%d count=%d", walked, walk.none, walk.byteProperty, walk.blueprint, walk.mismatches,
          walk.fillers, walk.count);
    int seen = 0;
    const bool stopped = !ue.ForEachName([](void* context, uint32_t, const char*) { return ++*static_cast<int*>(context) < 3; }, &seen);
    Check(stopped && seen == 3, "game memory: the walk over the name pool stops when asked to", "stopped=%d seen=%d", stopped, seen);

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
    CarFinder finder;
    const bool discovered = finder.Discover();
    Check(discovered && finder.Discovered() && finder.HasRevLimitGetter(),
          "car: the getters are found through the table of native functions (a decoy entry for the same name is passed over), decoded, and the car class is found");
    Check(finder.FindCar() && finder.HasCar() && finder.RacerRoute() == 2 && finder.IdentifiedPlayer() && finder.Candidates() == 2,
          "car: of the two cars on the track the player's is the one the game's own race-progress record holds",
          "route=%d", finder.RacerRoute());
    // The rally event: the game's rally assist (class Rally_C) on a car of the drive. Its class object and default object alone are not one.
    const bool ordinary = !finder.CheckRallyEvent() && !finder.RallyEvent();
    SetFakeRallyEvent(true);
    const bool rally = finder.CheckRallyEvent() && finder.RallyEvent();
    SetFakeRallyEvent(false);
    const bool rallyGone = !finder.CheckRallyEvent();
    Check(ordinary && rally && rallyGone, "car: the drive is the rally event exactly while the game's rally assist object hangs off a car on the track",
          "ordinary=%d rally=%d gone=%d", ordinary, rally, rallyGone);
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

    // The cars leave the object table (a race ended): the next alive check notices and lets go.
    SetFakeVehicleComponentsListed(false);
    Sleep(300);
    const bool gone = !finder.Sample(&sample) && !finder.HasCar();
    Check(gone, "car: when the car's vehicle component leaves the object table the sample fails and the car is let go");
    Check(!finder.FindCar() && !finder.HasCar(), "car: with no car on the track nothing is chosen (the IsPlayer guess would pick one of the objects around)");
    SetFakeVehicleComponentsListed(true);
    Check(finder.FindCar() && finder.IdentifiedPlayer() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f),
          "car: the player's car back on the track is found again");

    // ---- other players on the track ----
    // The IsPlayer test names every car there and the guess took another player's car (the owner's multiplayer runs, 2026-11-29). The cars are
    // the vehicle components: with several and none named, nothing is read; the game's own race-progress object names the local one.
    SetFakeVehicleComponentsListed(true);
    SetFakeAiLooksLikePlayer(true);
    FakeCar rival;
    rival.speedKph = 200.0f;
    rival.rpm = 6500.0f;
    rival.revLimitRpm = 9000.0f;
    rival.rawGear = 5;
    SetFakeAiCar(rival);
    SetFakeManagerHolds(0);
    finder.Lose();
    Check(!finder.FindCar() && !finder.HasCar(),
          "car: with two cars on the track and the game's record empty, none is chosen (the guess would take the rival, who revs higher and says it is the player's)");
    SetFakeManagerHolds(1);
    finder.Lose();
    const bool byComponent = finder.FindCar() && finder.RacerRoute() == 2 && finder.IdentifiedPlayer();
    Check(byComponent && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f) && Near(sample.speedKph, 212.5f, 0.1f),
          "car: the car whose vehicle component the game's record holds is the one read, with a rival that revs higher and also says it is the player's",
          "route=%d rpm=%g", finder.RacerRoute(), static_cast<double>(sample.rpm));
    SetFakeManagerHolds(2);   // the record holds the pawn the component belongs to
    finder.Lose();
    Check(finder.FindCar() && finder.RacerRoute() == 2 && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f),
          "car: a record that holds the pawn the car's component belongs to names the same car");
    SetFakeManagerHolds(3);   // the record names the rival's component: the reading follows the record, not a fixed car
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 6500.0f, 1.0f) && Near(sample.speedKph, 200.0f, 0.1f),
          "car: the reading follows what the record holds (the rival's component gives the rival's numbers)");
    SetFakeManagerHolds(1);
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f), "car: the record holding the player's component again gives the player's numbers");

    // The game's own "race finished" flag, read from the vehicle component that points at this car's state.
    SetFakeRaceFinished(false);
    Check(finder.Sample(&sample) && sample.hasFinished && !sample.finished, "car: the race-finished flag is read, and it is off while the race goes on");
    SetFakeRaceFinished(true);
    Check(finder.Sample(&sample) && sample.hasFinished && sample.finished, "car: the race-finished flag turns on when the race is over");
    SetFakeRaceFinished(false);

    // The race clock, and a retry with the same car (the owner's run of 2026-12-05: the finished flag stayed on and the skin stayed hidden).
    SetFakeRaceClock(90.5f);
    Check(finder.Sample(&sample) && sample.hasRaceClock && Near(sample.raceClock, 90.5f, 0.001f),
          "race clock: read from the state where the studied build keeps it, moved as the engine speed is", "clock=%g", static_cast<double>(sample.raceClock));
    SetFakeRaceClock(-3.0f);
    Check(finder.Sample(&sample) && !sample.hasRaceClock, "race clock: a negative time is not taken as the clock");
    SetFakeRaceClock(std::nanf(""));
    Check(finder.Sample(&sample) && !sample.hasRaceClock, "race clock: a value that is not a number is not taken as the clock");
    {
        CarSample grid;   // the car back on the grid of a retry
        grid.hasSpeed = true;
        grid.speedKph = 0.0f;
        grid.hasRaceClock = true;
        grid.raceClock = 0.5f;
        Check(SameCarRestarted(true, 90.5f, grid), "retry with the same car: the race over, the clock back from 90.5 s to 0.5 s, the car standing: a new attempt");
        Check(!SameCarRestarted(false, 90.5f, grid), "retry with the same car: while the race goes on, the clock going back changes nothing (it does at every countdown's end)");
        Check(!SameCarRestarted(true, -1.0f, grid), "retry with the same car: no earlier clock, no decision");
        Check(!SameCarRestarted(true, 1.2f, grid), "retry with the same car: a clock less than a second back is not a restart");
        CarSample rolling = grid;
        rolling.speedKph = 79.0f;
        Check(!SameCarRestarted(true, 90.5f, rolling), "retry with the same car: a clock back while the car still rolls after the finish is not taken as a retry");
        CarSample later = grid;
        later.raceClock = 95.0f;
        Check(!SameCarRestarted(true, 90.5f, later), "retry with the same car: a clock that goes on counting is the same race");
        CarSample noClock = grid;
        noClock.hasRaceClock = false;
        Check(!SameCarRestarted(true, 90.5f, noClock), "retry with the same car: without a readable clock nothing changes (the old behaviour)");
    }
    SetFakeRaceClock(0.0f);

    SetFakeManagerHolds(0);   // between races the record holds nothing
    Sleep(300);
    Check(!finder.Sample(&sample) && !finder.HasCar(), "car: when the record lets go of the vehicle the car is let go");
    Check(!finder.FindCar() && !finder.HasCar(), "car: with the record empty and several cars there is no fallback to the guess");

    // A lone car is not taken unless the record names it (the garage's showcase car is a lone car, and the gauge must not show there).
    SetFakeRivalListed(false);
    Check(!finder.FindCar() && !finder.HasCar(), "car: a lone car the record does not name (the garage's showcase car) is not taken");
    SetFakeManagerHolds(1);
    Check(finder.FindCar() && finder.RacerRoute() == 2 && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f),
          "car: a lone car the record names is the player's (a time attack with no rival listed)");
    SetFakeManagerHolds(3);
    finder.Lose();
    Check(!finder.FindCar() && !finder.HasCar(), "car: a lone car is not taken while the record names some other vehicle");
    SetFakeRivalListed(true);
    SetFakeManagerHolds(1);
    SetFakeAiLooksLikePlayer(false);

    // ---- a race restarted from the pause menu (the owner's run of 2026-12-04) ----
    // The game marked the old attempt finished and gave the player a new car, while the old car's component stayed in memory, frozen, for over
    // a minute: the reading stayed on it and the skin stayed hidden until he left the race.
    SetFakeManagerHolds(2);   // the record holds the pawn, which holds its component (bits 6, as in the game)
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f) && !finder.PlayerCarChanged(),
          "restart: before any restart the record leads to the player's car and nothing has changed");
    SetFakeRaceFinished(true);
    Check(!finder.PlayerCarChanged(), "restart: a race that is simply over keeps its car (the finished flag alone changes nothing)");
    SetFakeRestart(1);   // the same pawn now holds a new component; the old one still points at the pawn
    Check(finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f), "restart: the old car's component is still alive, so by itself the reading stays on it");
    Check(finder.PlayerCarChanged() && finder.Sample(&sample) && Near(sample.rpm, 1000.0f, 1.0f) && Near(sample.speedKph, 0.0f, 0.1f) && sample.hasFinished &&
              !sample.finished,
          "restart: the new car the pawn holds is found (on the grid: 1000 rpm, 0 km/h, its race not finished)", "rpm=%g", static_cast<double>(sample.rpm));
    Check(!finder.PlayerCarChanged(), "restart: once on the new car, nothing changes again");
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 1000.0f, 1.0f),
          "restart: a fresh search takes the component the pawn holds, not the old one that still points at the pawn");
    SetFakeRestart(0);
    SetFakeRaceFinished(false);
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f), "restart: back on the player's first car");
    SetFakeRaceFinished(true);
    SetFakeRestart(2);   // a second race-progress object with a new pawn and component; the first still holds the old pawn
    Check(finder.PlayerCarChanged() && finder.Sample(&sample) && Near(sample.rpm, 1000.0f, 1.0f),
          "restart: with two race-progress objects naming different cars, the one whose race is not finished is taken");
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 1000.0f, 1.0f), "restart: a fresh search makes the same choice");
    SetFakeRestart(0);
    SetFakeRaceFinished(false);
    SetFakeManagerHolds(1);
    finder.Lose();
    Check(finder.FindCar() && finder.Sample(&sample) && Near(sample.rpm, 7345.0f, 1.0f), "restart: the stand-in game is back as before");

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
    // An electric car: 0 engine rpm even on the grid (the owner, 2026-12-02); its motor's limit and a gear engaged make it driven, neutral does not.
    CarSample electricGrid = idle;
    electricGrid.hasGear = true;
    electricGrid.rawGear = 1;
    electricGrid.elecMax = 18546.0f;
    CarSample electricGarage = electricGrid;
    electricGarage.rawGear = 0;
    CarSample deadCombustion = idle;   // a combustion car with a dead engine in gear: no motor limit, still not shown
    deadCombustion.hasGear = true;
    deadCombustion.rawGear = 1;
    Check(CarLooksDriven(electricGrid) && !CarLooksDriven(electricGarage) && !CarLooksDriven(deadCombustion),
          "reading: an electric car standing on the grid in gear (0 engine rpm, a motor limit) is shown; in neutral, or a dead combustion engine in gear, it is not");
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
    // The class the game gives the car tells the speedometer's scale: A (Extreme) 420 km/h, B (Performance) 320; other letters leave it open.
    CarSample classy;
    classy.hasSpeed = classy.hasRpm = true;
    classy.speedKph = 100.0f;
    classy.classLetter = 'A';
    Reading ra = ReadingFromSample(classy, 0, 0);
    classy.classLetter = 'B';
    Reading rb = ReadingFromSample(classy, 0, 0);
    classy.classLetter = 'C';
    Reading rc = ReadingFromSample(classy, 0, 0);
    classy.classLetter = 'Z';
    Reading rz = ReadingFromSample(classy, 0, 0);
    Check((ra.valid & kHasTopSpeed) && Near(ra.topSpeedKph, 360.0f, 0.1f) && (rb.valid & kHasTopSpeed) && Near(rb.topSpeedKph, 300.0f, 0.1f) &&
              (rc.valid & kHasTopSpeed) && Near(rc.topSpeedKph, 260.0f, 0.1f) && !(rz.valid & kHasTopSpeed),
          "reading: class A (Extreme) gives a speedometer of 360 km/h, B (Performance) 300, C (Sport) 260, and a class not matched yet gives none");
    // A variable gearbox (the flag in the car's state) shows V in the car's gears; a one-gear car shows D; others show their number.
    CarSample gears;
    gears.hasGear = true;
    gears.rawGear = 3;
    gears.topGear = 6;
    gears.gearboxFlag = 1;
    Reading rv = ReadingFromSample(gears, 0, 0);
    gears.gearboxFlag = 0;
    Reading rn = ReadingFromSample(gears, 0, 0);
    gears.topGear = 1;
    gears.gearboxFlag = 0;
    Reading rd = ReadingFromSample(gears, 0, 0);
    gears.topGear = 6;
    gears.gearboxFlag = 1;
    gears.rawGear = 0;
    Reading rneutral = ReadingFromSample(gears, 0, 0);
    Check(rv.gear == kGearVariable && rn.gear == 3 && rd.gear == kGearDrive && rneutral.gear == 0,
          "reading: a variable gearbox shows V, a one-gear car D, a normal car its gear, and neutral stays neutral",
          "v=%d n=%d d=%d neutral=%d", rv.gear, rn.gear, rd.gear, rneutral.gear);
    // Pause: a moving car whose speed and rpm stay bit for bit the same for 400 ms is paused; driving changes them, standing still is not told.
    PauseDetector pauseDetector;
    CarSample moving;
    moving.hasSpeed = moving.hasRpm = true;
    moving.speedKph = 120.0f;
    moving.rpm = 5000.0f;
    bool p0 = pauseDetector.Update(moving, 1000);
    moving.speedKph = 120.5f;
    bool p1 = pauseDetector.Update(moving, 1100);   // it changes: not paused
    bool p2 = pauseDetector.Update(moving, 1300);   // the same for 200 ms
    bool p3 = pauseDetector.Update(moving, 1550);   // the same for 450 ms: paused
    moving.speedKph = 121.0f;
    bool p4 = pauseDetector.Update(moving, 1600);   // moves again
    CarSample standing;
    standing.hasSpeed = standing.hasRpm = true;
    standing.speedKph = 0.0f;
    standing.rpm = 850.0f;
    pauseDetector.Update(standing, 2000);
    bool p5 = pauseDetector.Update(standing, 5000);  // standing still for 3 s: not paused by this rule
    Check(!p0 && !p1 && !p2 && p3 && !p4 && !p5, "pause: a moving car whose numbers stay identical for 400 ms is paused; changing numbers and a standing car are not",
          "%d %d %d %d %d %d", p0, p1, p2, p3, p4, p5);
    int32_t g = 99;
    Check(ToGear(0, &g) && g == 0 && ToGear(1, &g) && g == 1 && ToGear(9, &g) && g == 9 && ToGear(10, &g) && g == -1 && !ToGear(11, &g) &&
              !ToGear(-1, &g),
          "reading: gears 0 to 9 are themselves, 10 is reverse, anything else is no gear");
}

}  // namespace mtr
