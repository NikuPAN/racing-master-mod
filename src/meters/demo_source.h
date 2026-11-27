#pragma once

// A made-up drive, a pure function of time: accelerate through six gears to a top speed, hold it,
// brake to a stop, wait, repeat. Lets a skin maker watch a skin move without racing (the settings
// row's preview, later), and gives the tests a meter with a known shape. It is never mistaken for
// the game's own numbers: the demo is switched on by the player and says so on screen.

#include "telemetry.h"

namespace meters {

// Seconds in one lap of the demo drive.
constexpr double kDemoLapSeconds = 40.0;
// The demo's top speed and the gear tops (the speed at which each gear reaches the end of its rpm).
constexpr float kDemoTopSpeedKph = 240.0f;
// The rev limit the demo drive pretends to have when the player gave none ([meters] rev_limit), so that a skin
// with a tachometer in rpm can be previewed. rpm = the drive's rpm fraction times this.
constexpr unsigned kDemoRevLimitRpm = 8500;

// The demo's reading `seconds` into the drive (any non-negative time; it repeats every
// kDemoLapSeconds). All three fields are valid; tickMs is left 0 for the caller to fill.
Reading DemoReading(double seconds);

}  // namespace meters
