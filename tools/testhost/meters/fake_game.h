#pragma once

// A stand-in for the game's memory, for tests: the same shapes Unreal Engine 4.26 and the game's car code have
// (name pool, object array, a car class with native functions whose getters say where the numbers live), built
// in this program's own writable data so the mod's scanner finds it the way it finds the real one.
//
// The offsets inside it are deliberately NOT the game's (the engine speed is at 0x1618, not 0xF618, and so on):
// the decoder has to read them from the getter code, it cannot have them remembered.
//
// Nothing here is the game's: it is made up from the layouts documented in src/meters/gamemem.

#include <cstdint>

namespace mtr {

struct FakeCar {
    float speedKph = 0.0f;
    float rpm = 0.0f;
    float revLimitRpm = 0.0f;
    int32_t rawGear = 0;
};

// Builds the fake game once (idempotent). Contains: the class "FakeCar" with five native functions, a class
// derived from it (a "blueprint"), the class's default object (no car state), an AI car of the base class and
// the player's car of the derived class.
void BuildFakeGame();

// What the two cars hold. Safe to call while the mod reads (plain stores of whole words).
void SetFakePlayerCar(const FakeCar& car);
void SetFakeAiCar(const FakeCar& car);

// The player's car leaves the object array (a race that ended) and comes back (a new one) as a new object.
void RemoveFakePlayerCar();
void RestoreFakePlayerCar();

// The game's own record of the local player's vehicle (the race-progress object): a manager object whose pointer, at an offset of its own,
// holds 0 = nothing (between races), 1 = the player's vehicle component, 2 = the pawn that component belongs to, 3 = the rival's component.
// A vehicle component reaches its car's state through an actor-style pointer. Components are the cars on the track.
void SetFakeManagerHolds(int mode);
// All the vehicle components (the player's and the rival's), or only the rival's, are in or out of the object table.
void SetFakeVehicleComponentsListed(bool listed);
void SetFakeRivalListed(bool listed);
// The rally event: the game's rally assist object (class Rally_C) on the player's vehicle object is in the object table or not (default not).
void SetFakeRallyEvent(bool rally);
// The game's "race finished" flag: a byte of the vehicle object, read through the exec thunk of GetIsFinished.
void SetFakeRaceFinished(bool finished);
// The race clock in the player's car state (seconds; CarSample::raceClock).
void SetFakeRaceClock(float seconds);
// A race restarted from the pause menu (the owner's run of 2026-12-04): the player gets a new vehicle component with a car state of its own (on
// the grid: 0 km/h, 1000 rpm, gear 1) while the old one stays in the object table. 0 = no restart; 1 = the same pawn now holds only the new
// component (the old one still points at the pawn); 2 = a second race-progress object holds a new pawn with the new component, the first
// still holds the old pawn. The old component's race-finished flag is SetFakeRaceFinished's.
void SetFakeRestart(int mode);
// In a game with other players on the track the IsPlayer test names every car: make the AI car say it is the player's too.
void SetFakeAiLooksLikePlayer(bool looks);

// The player's test is the other way round: make the AI car look like the player (for the "cannot tell" case).
void SwapFakePlayerFlags();

}  // namespace mtr
