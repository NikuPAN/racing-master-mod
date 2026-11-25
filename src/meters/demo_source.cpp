#include "demo_source.h"

#include <cmath>

namespace meters {

namespace {

// The speed at which each forward gear has used up its rpm range, in km/h.
constexpr float kGearTop[6] = {50.0f, 90.0f, 130.0f, 170.0f, 210.0f, 250.0f};
constexpr float kIdle = 0.12f;      // rpm fraction at a standstill
constexpr float kSpan = 0.82f;      // what a gear adds from its start to its top

// Smooth 0..1 ramp (zero slope at both ends), so the demo's needles do not jump.
double Smooth(double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    return x * x * (3.0 - 2.0 * x);
}

// The drive's speed at `t` seconds into a lap: 2 s waiting, 24 s accelerating, 4 s at the top,
// 8 s braking, 2 s stopped.
double SpeedAt(double t) {
    if (t < 2.0) return 0.0;
    if (t < 26.0) return kDemoTopSpeedKph * Smooth((t - 2.0) / 24.0);
    if (t < 30.0) return kDemoTopSpeedKph;
    if (t < 38.0) return kDemoTopSpeedKph * (1.0 - Smooth((t - 30.0) / 8.0));
    return 0.0;
}

}  // namespace

Reading DemoReading(double seconds) {
    const double t = std::fmod(seconds < 0.0 ? 0.0 : seconds, kDemoLapSeconds);
    const float speed = static_cast<float>(SpeedAt(t));

    int gear = 1;
    while (gear < 6 && speed > kGearTop[gear - 1]) {
        ++gear;
    }
    // The rpm follows the speed within the gear, so it falls at every shift (the previous gear's top
    // speed lands lower in the next gear's range) and rises again.
    float share = speed / kGearTop[gear - 1];
    if (share > 1.0f) share = 1.0f;
    float rpm = kIdle + kSpan * share;
    if (rpm > 1.0f) rpm = 1.0f;

    Reading reading;
    reading.speedKph = speed;
    reading.rpmFraction = rpm;
    reading.gear = speed < 0.5f ? 0 : gear;
    reading.valid = kHasSpeed | kHasRpm | kHasGear;
    return reading;
}

}  // namespace meters
