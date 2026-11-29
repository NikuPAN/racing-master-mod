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

// The game's own record of the local player's vehicle: a manager object whose pointer (at an offset of its own) holds a vehicle
// object, which reaches the player's car state through an actor-style pointer. The manager can be emptied (the next race has not
// started) and filled again.
void SetFakeManagerHoldsPlayer(bool holds);
// The standard Unreal way to the local car: a PlayerController object holds the pawn it drives, and the vehicle component's first
// bytes hold a pointer to that pawn. The controller can let go of the pawn (between races) and take it again.
void SetFakeControllerHoldsPlayer(bool holds);
// The game's "race finished" flag: a byte of the vehicle object, read through the exec thunk of GetIsFinished.
void SetFakeRaceFinished(bool finished);
// In a game with other players on the track the IsPlayer test names every car: make the AI car say it is the player's too.
void SetFakeAiLooksLikePlayer(bool looks);

// The player's test is the other way round: make the AI car look like the player (for the "cannot tell" case).
void SwapFakePlayerFlags();

}  // namespace mtr
