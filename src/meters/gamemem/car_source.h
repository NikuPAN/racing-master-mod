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
#include "memread.h"
#include "ue_reader.h"

#include "../telemetry.h"

#include <cstdint>
#include <unordered_map>

namespace meters {
namespace gamemem {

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
    float maxSpeed = -1.0f;
    float estTopSpeed = -1.0f;
    float elecRpm = -1.0f;   // the electric motor's speed and limit (rpm), -1 = not read
    float elecMax = -1.0f;
    bool hasFinished = false;   // the game's "race finished" flag could be read
    bool finished = false;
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
    uintptr_t thunks[13] = {};      // the exec thunk that decoded, by name (0 = none)
    int stringHits[13] = {};        // how many times the function's name is in the image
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
    bool UsedManager() const { return usedManager_; }   // the car is the one the game's GetPlayerVehicle holds
    bool UsedController() const { return usedController_; }   // the car is the one the local PlayerController's pawn owns
    uintptr_t Car() const { return car_; }
    // Every vehicle component with a car state and what it says, for working out which car is the player's (a few lines each time).
    void LogRacers();
    bool HasRevLimitGetter() const { return limit_.ok; }

private:
    bool IsCarClass(uintptr_t cls);
    bool CarState(uintptr_t car, uintptr_t* core) const;
    bool FindGetters(const ImageInfo& image);
    bool FindCarClass();
    bool FindManagerClass();
    void FindFinishObject(uintptr_t core);
    void FindFinishClass();
    int FindControllerVehicle();
    bool PlausibleState(uintptr_t core) const;
    bool RaceFinished(bool* finished) const;
    int FindPlayerVehicle();
    bool ResolveVehicle(uintptr_t vehicle, int* kind, uintptr_t* core) const;
    bool StateOf(uintptr_t vehicle, uintptr_t* core) const;
    void ReadClassText(uintptr_t core);
    void LogStateDump(uintptr_t core) const;

    UeReader ue_;
    FloatField rpm_, limit_, speed_;
    IntField gear_;
    PlayerChain player_;
    IntField topGear_, carClass_Field_;
    FloatField maxSpeed_, estTopSpeed_;
    FloatField elecRpm_, elecMax_;
    PointerField playerVehicle_;
    ByteField finished_;
    uintptr_t finishClass_ = 0;         // the class that owns GetIsFinished
    uintptr_t finishObject_ = 0;        // its object for the car now read (0 = none known)
    int32_t actorStateDisp_ = 0;        // where an actor keeps its pointer to the state (from an actor-style getter), 0 = not known
    uintptr_t managerClass_ = 0;        // the class that owns GetPlayerVehicle
    uintptr_t managerObject_ = 0;       // the manager object the vehicle came from
    int vehicleKind_ = 0;               // 0: the object reaches the state through the car object's pointer, 1: through the actor's
    bool usedManager_ = false;          // the car now read is the one the manager holds
    bool usedController_ = false;       // the car now read belongs to the pawn the local PlayerController holds
    uintptr_t controllerObject_ = 0;    // that controller, the offset in it where the pawn is held, and the pawn
    int32_t controllerPawnOffset_ = 0;
    uintptr_t pawn_ = 0;
    bool routeEverWorked_ = false;      // once true, an empty route never falls back to the IsPlayer test (it names every car)
    uintptr_t thunks_[13] = {};      // the exec thunks that decoded, by name (kNames order)
    uintptr_t carClass_ = 0;
    uintptr_t car_ = 0;
    uint64_t lastAliveCheckMs_ = 0;
    int candidates_ = 0;
    int badSamples_ = 0;
    bool identifiedPlayer_ = false;
    std::unordered_map<uintptr_t, char> classMemo_;   // class -> 1 car class / 0 not
};

// Worker thread, once: starts the thread that finds the car and publishes it to `channel` (about 120 times a
// second while a race is on). `typedRevLimit` (rpm, 0 = none) stands in for the car's limit only when the
// game's own cannot be read. Returns false if the thread could not start.
bool CarSourceStart(Channel* channel, unsigned typedRevLimit);

// Is this car being driven? The garage holds a car that idles at about 800 rpm in neutral (gear 0) at 0 km/h, and the
// screens after a race one at 0 rpm (owner's runs, 2026-11-29: the skin showed in the garage); on the starting grid
// the same kind of car is already in first gear. So a car in neutral that is not moving is not being driven, and
// neither is one with a dead engine and no speed.
inline bool CarLooksDriven(const CarSample& sample) {
    const bool moving = sample.hasSpeed && (sample.speedKph >= 1.0f || sample.speedKph <= -1.0f);
    if (moving) return true;
    if (sample.hasGear && sample.rawGear == 0) return false;   // neutral and standing still
    return sample.hasRpm && sample.rpm >= 100.0f;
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

// The reading a sample makes (shared with the tests).
Reading ReadingFromSample(const CarSample& sample, unsigned typedRevLimit, uint64_t nowMs);

}  // namespace gamemem
}  // namespace meters
