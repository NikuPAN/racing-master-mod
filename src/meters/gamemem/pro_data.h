#pragma once

// The extra numbers the pro skin shows besides speed, revs and gear: the turbo's boost, the four tyres' temperatures, G-force and the engine's live
// power and torque. All of them live in the car's state block (the same block the engine speed and rev limit are read from); where, and what each
// means, was found in the owner's capture runs of 2026-11-30 and is written down in docs/agent-notes/meters-capture.md.
//
// Four of the places are the offsets the game's own getters read (GetEngineChargeType, GetEngineChargeMaxBoost, GetEnginePower, GetEngineTorque,
// decoded from the game's code like the engine speed, so a game update that moves them is noticed). The rest have no getter (the live boost, the tyre
// temperatures, the G-force vectors): they are found relative to the same block with fixed distances, and are used only when the four getters sit
// where they should relative to the engine speed (one uniform shift of the block is followed; anything else switches the extras off and the log says so).
//
// Pure logic: the state is read through a function, so tests feed it a made-up block with the game's own offsets.

#include "car_decode.h"

#include <cstddef>
#include <cstdint>

namespace meters {
namespace gamemem {

// Offsets inside the car's state block, for the game build they were found in (43bf8d49b58). `ProLayoutFor(shift)` moves them all.
struct ProLayout {
    int32_t chargeType = 0xF2E0;    // GetEngineChargeType: int, 0 = no forced induction, 1 = turbo (every car with working boost)
    int32_t maxBoost = 0xF2F8;      // GetEngineChargeMaxBoost: float, the boost the car can reach (bar)
    int32_t boostLive = 0xF5AC;     // the slowest stage of the boost chain: float from 0 to maxBoost
    int32_t secondTurbo = 0xF55C;   // one of the engine output's multipliers (0xF540 to 0xF568, multiplied together by the game's torque code): 1.4 while the
                                    // Supra A80's second turbo is in, 1.0 otherwise, and 1.0 always on every other car captured (meters-capture.md, 2026-12-05)
    int32_t power = 0xF5D4;         // GetEnginePower: float, watts
    int32_t torque = 0xF5D8;        // GetEngineTorque: float, newton metres
    int32_t maxTorque = 0xF608;     // GetEngineMaxmumTorque: float, the listed maximum
    int32_t maxPower = 0xF60C;      // GetEngineMaxmumPower: float, watts (read from the getter 2026-12-02; next to the maximum torque)
    int32_t maxMotorPower = 0xF6A8; // GetElectricalEngineMaxmumPower: float, watts (0 on a car with no motor; equals the peak of the motor power on the electric cars captured)
    int32_t maxMotor2Power = 0xF6F0;// GetSecondElectricalEngineMaxmumPower: float, watts (0 on all but a few cars)
    int32_t motorPower = 0xF670;    // the electric motor's live power, watts (0 on every combustion car; found in the captures 2026-12-02: the engine's power reads 0 on an electric car)
    int32_t motorTorque = 0xF674;   // the electric motor's live torque, newton metres (falls as speed rises, as an electric car's does)
    int32_t wheelBase = 0xF9B8;     // the first wheel's three tyre temperatures (float, kelvin); the next wheel is wheelStride further on
    int32_t wheelStride = 0x3C0;
    int32_t accel = 0x4B0;          // the car's acceleration vector, metres per second squared
    int32_t axisRight = 0xD9A0;     // unit vectors that turn with the car: right, up, forward (16 bytes apart)
    int32_t axisUp = 0xD9B0;
    int32_t axisForward = 0xD9C0;
    int32_t gDivisor = 0x453D4;     // 9.81: what GetLateralG divides by
    int32_t gFlag = 0x453D0;        // GetLateralG gives 0 when this byte is set
};

// The layout of the game build the numbers above were found in, moved by `shift` bytes.
ProLayout ProLayoutFor(int32_t shift);

// Puts the G-force's inputs where the game's own GetLateralG reads them, when the decoder recognised it (`lateral.ok`) and it reaches the same state
// block as the engine speed (`stateDisp`: the car object's pointer to that block). Returns whether it did; otherwise `layout` keeps ProLayoutFor's
// places. Takes the decode as an argument on purpose: until 2026-12-03 the finder tested a member that was only filled in after this choice, so the
// game's own places were never used (the fallback happened to read the same bytes on the builds seen so far).
bool ApplyLateralG(ProLayout* layout, const LateralGField& lateral, int32_t stateDisp);

// The four fields the game's own getters read, as the decoder found them in the running game, against where `layout` says they are: true when all four
// match, so the rest of the layout can be trusted for this build.
bool ProAnchorsMatch(const ProLayout& layout, int32_t chargeTypeDisp, int32_t maxBoostDisp, int32_t powerDisp, int32_t torqueDisp);

struct ProData {
    bool hasCharge = false;      // chargeType, maxBoost and boostLive were read
    int32_t chargeType = 0;
    float maxBoost = 0.0f;       // bar
    float boostLive = 0.0f;      // bar, 0 to maxBoost
    bool hasSecondTurbo = false; // secondTurboFactor was read and is a plausible multiplier
    float secondTurboFactor = 1.0f;   // above 1 while a second turbo is in (1.4 on the A80)
    bool hasPower = false;       // powerW, torqueNm and maxTorqueNm were read
    float powerW = 0.0f;         // the engine's plus the electric motor's (one of them is 0 on all cars seen so far)
    float maxPowerW = 0.0f;      // the car's claimed maximum power: the three above added, as the game's GetEngineHorsepower does; 0 when none was readable
    float torqueNm = 0.0f;       // the engine's, or the motor's when the car has one running
    float maxTorqueNm = 0.0f;
    bool hasTyres = false;       // all four tyres have a plausible temperature
    float tyreC[4] = {};         // degrees Celsius, the mean of each tyre's three readings: rear left, rear right, front left, front right
    bool hasG = false;           // the game's own G formula's inputs were readable and sensible
    float gLateral = 0.0f;       // g, positive toward the car's right
    float gForward = 0.0f;       // g, positive forward
    float gVertical = 0.0f;      // g, positive up
};

// Reads `size` bytes at `offset` from the start of the car's state block into `out`. False on any fault.
using StateReadFn = bool (*)(void* context, int32_t offset, void* out, size_t size);

// Fills `out` with whatever can be read and makes sense; each group is set only when all of it did. Returns whether any group was.
bool ReadProData(StateReadFn read, void* context, const ProLayout& layout, ProData* out);

}  // namespace gamemem
}  // namespace meters
