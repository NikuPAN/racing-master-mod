#pragma once

// The player's car, read from the game's memory (owner's decision, 2026-11-27: the "no game memory" promise is
// the music player's, not the meters'; docs/agent-notes/meters-research.md).
//
// Finding it, step by step, all read only and all logged in plain words:
//   1. the game's name table and object table (ue_reader.h);
//   2. the five native getters the game's own code uses for the car (GetEngineRPM, GetEngineRevLimitRate,
//      GetSpeedKPH, GetCurrentGear, IsPlayer), found through the executable's table of native functions, and
//      where each number lives, read from the getter's own instructions (car_decode.h);
//   3. the class that owns those functions, found through its function objects in the object table;
//   4. the car objects of that class, and among them the player's (IsPlayer, decoded the same way).
// Then a sample is a handful of guarded reads of floats: no game code runs, nothing is written.
//
// Threads: Discover/FindCar sweep the object table and run on the meters' own worker thread, never on the
// game's frame thread. Sample is cheap and runs on the same thread.

#include "car_decode.h"
#include "pro_data.h"
#include "memread.h"
#include "ue_reader.h"

#include "../telemetry.h"

#include <cstdint>
#include <unordered_map>

namespace meters {
namespace gamemem {

// Where GetEngineRPM read the engine speed in the build the state's layout was studied in (43bf8d49b58). The pro layout and the flight recorder place
// the engine region, and everything after it, relative to this.
constexpr int32_t kStudiedRpmField = 0xF618;

// The race clock in the car's state (a float in seconds, in the engine region, so it moves with the layout shift). Found in the whole-state captures
// (meters-capture.md), not read by any getter: it starts again at about 0.5 s on the grid of every drive (all captures of 2026-12-03 and 2026-12-05).
constexpr int32_t kStudiedRaceClockField = 0xF430;

// How many of the game's native functions the getter search looks for (kNames in car_source.cpp; the last is GetCarMass, index 19).
constexpr int kGetterNames = 20;

struct CarSample {
    bool hasSpeed = false;
    bool hasRpm = false;
    bool hasRevLimit = false;
    bool hasGear = false;
    float speedKph = 0.0f;
    float rpm = 0.0f;
    float revLimitRpm = 0.0f;
    int32_t rawGear = 0;   // the game's own gear number for the car's state; see ToGear
    // What kind of car it is, from the optional getters (-1 = not read). topGear is the number of forward gears.
    int32_t topGear = -1;
    int32_t carClassValue = -1;
    int32_t gearboxFlag = -1;   // the variable-gearbox flag of the car's state (1 = variable, 0 = not, -1 = not read); see Sample
    char classLetter = 0;    // the car's class as the game writes it (GetCarClass): A is Extreme, B Performance, C Sport (owner, 2026-11-29); 0 = not read
    float maxSpeed = -1.0f;
    float estTopSpeed = -1.0f;
    float elecRpm = -1.0f;   // the electric motor's speed and limit (rpm), -1 = not read
    float elecMax = -1.0f;
    float massKg = -1.0f;    // GetCarMass, -1 = not read
    // The rally event (CarFinder::RallyEvent) with the car's mass read: the power figure shows the push the car really gets (push_power.h), in watts,
    // instead of the engine's number, and the torque that push over the engine's angular speed. Set by the reading thread, not by Sample.
    bool hasPush = false;
    float pushW = 0.0f;
    bool hasFinished = false;   // the game's "race finished" flag could be read
    bool finished = false;
    bool hasRaceClock = false;  // the race clock (kStudiedRaceClockField) could be read and is a plausible time
    float raceClock = 0.0f;     // seconds
    bool twinKnown = false;     // this car model's second turbo has been seen coming in (TwinTurboMemory); set by the reading thread, not by Sample
    ProData pro;                // the pro skin's numbers (boost, tyres, G-force, power), when the extras are on for this build
};

// A new attempt with the same car. The owner's run of 2026-12-05: after waiting on the window at the end of a race, "retry" put the same car back
// on the grid with its race-finished flag still on, so the skin stayed hidden for the whole new race. While that flag hides the skin (`raceOver`),
// a race clock that went back by more than a second from `lastClock` (-1 = none yet) with the car standing (under 5 km/h) is a new attempt.
// The car must stand because a clock that went back while the car still rolls after the finish is not a retry (no such case seen; a guard).
bool SameCarRestarted(bool raceOver, float lastClock, const CarSample& sample);

// The second turbo (the owner, 2026-12-05): a car model is shown with its second turbo from the first time that turbo comes in, and from then on
// for as long as the game runs, so a car that has one does not show it only after the driver reaches it again in every race. The multiplier
// (ProData::secondTurboFactor) is above 1 only while the second turbo is in; a car that never has one reads 1 for good.
class TwinTurboMemory {
public:
    static constexpr int kModels = 16;
    static constexpr float kInAbove = 1.01f;   // the factor above which the second turbo is in (the A80: 1.4 in, 1.0 out)
    // A new drive. `model`: the car model's class name ("BP_13212_C"); empty when the car was not told by the race-progress object, and then a
    // second turbo is remembered for this drive only.
    void NewDrive(const char* model);
    // One sample. True only the first time the model is seen with its second turbo in (for one log line).
    bool See(bool hasFactor, float factor);
    bool Known() const { return knownThisDrive_; }

private:
    char models_[kModels][64] = {};
    int count_ = 0;
    char current_[64] = {};
    bool knownThisDrive_ = false;
};

// The game's gear number to the skin's: 0 neutral, -1 reverse, 1 and up forward. The car's state numbers
// reverse as 10 (its own GetIsUsingReverseGear compares with 10); neutral is taken as 0 and the forward gears
// as 1 to 9. Not yet confirmed against the game's own display: the log prints the raw number.
inline bool ToGear(int32_t raw, int32_t* gear) {
    if (raw == 10) {
        *gear = -1;
        return true;
    }
    if (raw < 0 || raw > 9) return false;
    *gear = raw;
    return true;
}

// What the search for the five native getters in an executable's image found.
struct Getters {
    FloatField rpm, limit, speed;   // GetEngineRPM, GetEngineRevLimitRate, GetSpeedKPH
    IntField gear;                  // GetCurrentGear
    PlayerChain player;             // IsPlayer
    IntField topGear, carClass;     // GetTopGear, GetCarClass (what kind of car; optional)
    FloatField maxSpeed, estTopSpeed;   // GetMaxSpeed, GetEstimatedTopSpeed (optional)
    FloatField elecRpm, elecMax;        // GetElectricalEngineRotationRate, GetElectricalEngineMaxRotationRate (optional)
    PointerField playerVehicle;         // GetPlayerVehicle: where the manager object keeps the local player's vehicle
    ByteField finished;                 // GetIsFinished: the race-finished flag's offset in its object
    IntField chargeType;                // GetEngineChargeType (the pro skin's extras; optional)
    FloatField maxBoost, power, torque, maxTorque;   // GetEngineChargeMaxBoost, GetEnginePower, GetEngineTorque, GetEngineMaxmumTorque (optional)
    LateralGField lateralG;             // GetLateralG: where the G-force's inputs live (optional)
    FloatField mass;                    // GetCarMass: the car's mass in kg (optional; the push in the rally event needs it)
    uintptr_t thunks[kGetterNames] = {};    // the exec thunk that decoded, by name (0 = none)
    int stringHits[kGetterNames] = {};      // how many times the function's name is in the image
};

// Searches the loaded image for the game's table of native functions, finds the five getters and decodes where
// each number lives. `image` need not be the running program: gamecheck.exe maps the game's file and calls this
// on it, so the search can be checked against the installed game without starting it.
void ScanGetters(const ImageInfo& image, Getters* out);

class CarFinder {
public:
    // Heavy (seconds at most): finds the tables, the getters and the car class. True when FindCar can run.
    bool Discover();
    bool Discovered() const { return carClass_ != 0; }

    // A sweep of the object table for the player's car. True when one was chosen.
    bool FindCar();
    bool HasCar() const { return car_ != 0; }
    void Lose() { car_ = 0; }

    // The chosen car's numbers now. False when the car is gone or its state unreadable (then Lose() was
    // called and FindCar should run again later).
    bool Sample(CarSample* out);

    // What the log line about the first sample prints.
    int Candidates() const { return candidates_; }
    bool IdentifiedPlayer() const { return identifiedPlayer_; }
    // 0 = not chosen among the vehicle components, 1 = the only car on the track, 2 = told by the game's race-progress object.
    int RacerRoute() const { return racerRoute_; }   // the car is the one the local PlayerController's pawn owns
    uintptr_t Car() const { return car_; }
    // The car's state block (the place its getters read), for the flight recorder. False when it cannot be found.
    bool StateAddress(uintptr_t* core) const { return car_ != 0 && StateOf(car_, core); }
    // How far the state's engine region, and everything after it, sits from where the build it was studied in had it: the engine speed's place minus
    // kStudiedRpmField (the game update of 2026-12-02 moved it by 0x4050). 0 while the engine speed's getter is not decoded.
    int32_t LayoutShift() const { return rpm_.ok ? rpm_.fieldDisp - kStudiedRpmField : 0; }
    // Every vehicle component with a car state and what it says, for working out which car is the player's (a few lines each time).
    // `ambiguous`: called while cars exist but none can be told as the player's: a few lines every 6 seconds (up to 12 in all) say what the record holds, so a
    // retried race that stays hidden can be understood from the log.
    void LogRacers(bool ambiguous = false);
    bool HasRevLimitGetter() const { return limit_.ok; }

    // Is this drive the rally event? The game gives every car of a rally stage its rally assist configuration, an object of the class
    // "Rally_C" (/Game/EGO/AssistConfig/Rally) whose outer is the car's vehicle object; no car of an ordinary race has one (the owner's
    // run of 2026-12-03: 6 of 6 cars in a rally stage, 0 of 8 in a race; docs/agent-notes/meters-rally.md). A sweep of the object table:
    // call it at the start of a drive and again later (the answer stays until the car is gone). Logs what it found, once per answer.
    bool CheckRallyEvent();
    bool RallyEvent() const { return car_ != 0 && rallyEvent_; }

    // While the skin is hidden (the race over, the game paused, the car not driven): has the game moved the player to another car? A race
    // restarted from the pause menu (the owner's run of 2026-12-04) marks the old attempt finished and gives the player a new car, while the
    // old car's component stays in memory, frozen, for over a minute; the race-progress object then leads to the new one. True when it
    // does: the new car is then the one read, as if FindCar had chosen it. A sweep of the object table; call it about once a second.
    bool PlayerCarChanged();
    // The car model's class name of the vehicle the race-progress object holds ("BP_13212_C"), "" when the car was chosen another way.
    const char* CarModel() const { return carModel_; }

private:
    bool FindGetters(const ImageInfo& image);
    bool FindCarClass();
    bool FindManagerClass();
    void FindFinishObject(uintptr_t core);
    void FindFinishClass();
    int FindByRacers();
    int ChooseByManagers(const uintptr_t* racers, int n, uintptr_t* manager, uintptr_t* vehicle, int* how) const;
    bool TakeRacer(uintptr_t component, uintptr_t manager, uintptr_t vehicle, int how, int n);
    int CollectRacers(uintptr_t* out, int max) const;
    int RelateToRacers(uintptr_t pointer, const uintptr_t* racers, int n, int* how, int* offset) const;
    bool PlausibleState(uintptr_t core) const;
    bool RaceFinished(bool* finished) const;
    bool StateOf(uintptr_t vehicle, uintptr_t* core) const;
    void ReadClassText(uintptr_t core, uintptr_t actor = 0);
    void LogStateDump(uintptr_t core) const;

    UeReader ue_;
    FloatField rpm_, limit_, speed_;
    IntField gear_;
    PlayerChain player_;
    IntField topGear_, carClass_Field_;
    FloatField maxSpeed_, estTopSpeed_;
    FloatField elecRpm_, elecMax_;
    IntField chargeType_;
    FloatField maxBoost_, power_, torque_, maxTorque_;
    FloatField mass_;
    bool proOn_ = false;                // the extras' places were checked against the game's own getters and may be read
    ProLayout proLayout_;
    PointerField playerVehicle_;
    ByteField finished_;
    uintptr_t finishClass_ = 0;         // the class that owns GetIsFinished
    uintptr_t finishObject_ = 0;        // its object for the car now read (0 = none known)
    int32_t actorStateDisp_ = 0;        // where an actor keeps its pointer to the state (from an actor-style getter), 0 = not known
    uintptr_t managerClass_ = 0;        // the class that owns GetPlayerVehicle
    int vehicleKind_ = 0;               // 0: the object reaches the state through the car object's pointer, 1: through the actor's
    char classLetter_ = 0;              // the class letter of the car now read
    int racerRoute_ = 0;                // how the car was chosen among the vehicle components (RacerRoute)
    uintptr_t racerManager_ = 0;        // the race-progress object whose vehicle was chosen, and the vehicle it held
    uintptr_t racerPointer_ = 0;
    char carModel_[64] = {};            // CarModel()
    uint64_t lastRacerCheckMs_ = 0;
    bool loggedAmbiguous_ = false;
    uintptr_t thunks_[kGetterNames] = {};      // the exec thunks that decoded, by name (kNames order)
    uintptr_t carClass_ = 0;
    uintptr_t car_ = 0;
    bool rallyEvent_ = false;           // CheckRallyEvent found the rally assist on a car of this drive
    int rallyLogged_ = -1;              // the last answer logged (-1 none yet)
    uint64_t lastAliveCheckMs_ = 0;
    int candidates_ = 0;
    int badSamples_ = 0;
    bool identifiedPlayer_ = false;
};

// Worker thread, once: starts the thread that finds the car and publishes it to `channel` (about 120 times a
// second while a race is on). `typedRevLimit` (rpm, 0 = none) stands in for the car's limit only when the
// game's own cannot be read. Returns false if the thread could not start.
// `capture` starts the flight recorder (flight_recorder.h): raw windows of the car's memory into a file while it is driven.
bool CarSourceStart(Channel* channel, unsigned typedRevLimit, bool capture = false);

// Is this car being driven? The garage holds a car that idles at about 800 rpm in neutral (gear 0) at 0 km/h, and the
// screens after a race one at 0 rpm (owner's runs, 2026-11-29: the skin showed in the garage); on the starting grid
// the same kind of car is already in first gear. So a car in neutral that is not moving is not being driven, and
// neither is one with a dead engine and no speed.
inline bool CarLooksDriven(const CarSample& sample) {
    const bool moving = sample.hasSpeed && (sample.speedKph >= 1.0f || sample.speedKph <= -1.0f);
    if (moving) return true;
    if (sample.hasGear && sample.rawGear == 0) return false;   // neutral and standing still
    if (sample.hasRpm && sample.rpm >= 100.0f) return true;
    // An electric car's engine reads 0 rpm even on the starting grid, so the rpm cannot say it is being driven (the owner, 2026-12-02: its gauge appeared only
    // once the race had started). Its motor has a limit (the optional electric-motor getter), no combustion car has one; with a gear engaged it counts.
    return sample.hasGear && sample.rawGear != 0 && sample.elecMax >= 500.0f && sample.elecMax <= 40000.0f;
}

// Smooths CarLooksDriven in time: the garage car blinks into second gear for a fraction of a second, and a car
// stopped in a race must not make the skin flash. Shown after 400 ms of looking driven, hidden after 300 ms of not.
class DrivenFilter {
public:
    bool Update(bool looksDriven, uint64_t nowMs) {
        if (looksDriven != candidate_) {
            candidate_ = looksDriven;
            since_ = nowMs;
        }
        const uint64_t held = nowMs - since_;
        if (candidate_ && !shown_ && held >= 400) shown_ = true;
        if (!candidate_ && shown_ && held >= 300) shown_ = false;
        return shown_;
    }
    void Reset() { candidate_ = false; shown_ = false; since_ = 0; }

private:
    bool candidate_ = false;
    bool shown_ = false;
    uint64_t since_ = 0;
};

// Is the game paused? Pausing stops the world, so a moving car's speed and rpm stay bit for bit the same, where driving always changes them a
// little at every step (owner's request, 2026-11-29: the gauge stayed in the pause menu). There is no game flag read for it (the game has many
// unrelated IsPaused functions); a car that is standing still cannot be told from one that is paused, and it is left showing.
class PauseDetector {
public:
    // Call with each sample; true while the numbers of a car moving at 3 km/h or more have not changed for 400 ms.
    bool Update(const CarSample& sample, uint64_t nowMs) {
        uint32_t speedBits = 0, rpmBits = 0;
        std::memcpy(&speedBits, &sample.speedKph, 4);
        std::memcpy(&rpmBits, &sample.rpm, 4);
        if (!started_ || speedBits != speedBits_ || rpmBits != rpmBits_) {
            started_ = true;
            speedBits_ = speedBits;
            rpmBits_ = rpmBits;
            changedAt_ = nowMs;
        }
        const bool moving = sample.hasSpeed && (sample.speedKph >= 3.0f || sample.speedKph <= -3.0f);
        return moving && nowMs - changedAt_ >= 400;
    }
    void Reset() { started_ = false; }

private:
    bool started_ = false;
    uint32_t speedBits_ = 0, rpmBits_ = 0;
    uint64_t changedAt_ = 0;
};

// The reading a sample makes (shared with the tests).
Reading ReadingFromSample(const CarSample& sample, unsigned typedRevLimit, uint64_t nowMs);

}  // namespace gamemem
}  // namespace meters
