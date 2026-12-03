#pragma once

// The power the car really gets: how fast its kinetic energy grows, from its own mass and the speed it reports, over the last quarter second.
//
// Why not the engine's number: the game moves the car with more than its engine model's power on straights, in every race and most of all with the
// rally event's boost. The capture of 2026-12-03 showed GetEnginePower reading 11-38 kW while the rally car gained 4-5 m/s2 (100-160 kW of push), and
// running slightly against the push over whole races (docs/agent-notes/meters-capture.md). The owner chose this number for the pro skin's power, its
// bar and its torque (2026-12-03), knowing that it reads 0 while the car coasts or brakes and low at a steady top speed (air drag is not counted).
//
// Pure logic, no Windows and no game memory: the reading thread feeds it the speed with its time, many times a second.

#include <cstdint>

namespace meters {
namespace gamemem {

class PushPower {
public:
    static constexpr uint32_t kWindowMs = 250;      // the quarter second the speed change is measured over (it also smooths the number)
    static constexpr uint32_t kMaxGapMs = 1000;     // an older reading than this is not "a quarter second ago" (a pause, a scene change)
    static constexpr float kMaxAccel = 25.0f;       // m/s2: faster than any car's tyres can push (about 2.5 g); a crash or a reset to the start

    void Reset() { count_ = 0; }

    // One reading: the time in milliseconds (rising) and the speed in km/h. A time that does not rise starts the history again.
    void Add(uint64_t ms, float speedKph) {
        if (count_ > 0 && ms < times_[Index(count_ - 1)]) count_ = 0;
        if (count_ > 0 && ms == times_[Index(count_ - 1)]) {
            speeds_[Index(count_ - 1)] = speedKph;   // the same moment read twice: keep the newer number
            return;
        }
        if (count_ == kSize) {
            start_ = (start_ + 1) % kSize;
            --count_;
        }
        times_[Index(count_)] = ms;
        speeds_[Index(count_)] = speedKph;
        ++count_;
    }

    // The power in watts for a car of `massKg`: mass x (v_now^2 - v_then^2) / 2 / time, where "then" is the newest reading at least a quarter second old.
    // 0 while the car keeps or loses speed, when the history does not cover a quarter second yet, when that reading is too old, or when the speed changed
    // faster than a car can (kMaxAccel). The answer is never negative.
    float Watts(float massKg) const {
        if (count_ < 2 || !(massKg > 0.0f)) return 0.0f;
        const uint64_t now = times_[Index(count_ - 1)];
        int then = -1;
        for (int i = count_ - 2; i >= 0; --i) {
            if (now - times_[Index(i)] >= kWindowMs) {
                then = i;
                break;
            }
        }
        if (then < 0) return 0.0f;
        const uint64_t gap = now - times_[Index(then)];
        if (gap > kMaxGapMs) return 0.0f;
        const float seconds = static_cast<float>(gap) / 1000.0f;
        const float vNow = speeds_[Index(count_ - 1)] / 3.6f, vThen = speeds_[Index(then)] / 3.6f;
        if (!(vNow == vNow) || !(vThen == vThen)) return 0.0f;   // NaN
        const float accel = (vNow - vThen) / seconds;
        if (accel <= 0.0f || accel > kMaxAccel) return 0.0f;
        return massKg * (vNow * vNow - vThen * vThen) / (2.0f * seconds);
    }

private:
    static constexpr int kSize = 256;   // more than a second of readings at the reading thread's rate (about 120 a second)
    int Index(int i) const { return (start_ + i) % kSize; }

    uint64_t times_[kSize] = {};
    float speeds_[kSize] = {};
    int start_ = 0;
    int count_ = 0;
};

}  // namespace gamemem
}  // namespace meters
