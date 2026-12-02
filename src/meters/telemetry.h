#pragma once

// What a meter shows, and how it travels from whoever measured it to whoever draws it.
//
// The numbers are the player's car as read from the game's memory (src/meters/gamemem) or a made-up
// drive (demo_source.h). Nothing here knows which.
//
// Rules of this mod's frame code apply: no allocation, no lock, no log, no exception. Constant
// initialisation only (build gate 3: no start-up constructors).

#include <atomic>
#include <cstdint>
#include <cstring>

namespace meters {

// A field of Reading means something only when its bit is set in `valid`.
enum ReadingBits : uint32_t {
    kHasSpeed = 1,
    kHasRpm = 2,
    kHasGear = 4,
    kHasRevLimit = 8,   // the car's own rev limit, read from the game (revLimitRpm)
    kHasTopSpeed = 16,  // the car's own top speed, read from the game (topSpeedKph)
    kHasBoost = 32,     // the car has a turbo and its boost was read (boost)
    kHasTyres = 64,     // the four tyre temperatures were read (tyreC)
    kHasG = 128,        // G-force was read (gLateral, gForward)
    kHasPower = 256,    // the engine's live power and torque were read (powerKw, torqueNm)
};

// Gear values beyond reverse (-1), neutral (0) and the forward gears (1 and up). A car with a single forward gear
// (an electric car) is shown as D, a car with a continuously variable gearbox as V, as the game's own display does.
constexpr int32_t kGearDrive = 20;
constexpr int32_t kGearVariable = 21;

struct Reading {
    float speedKph = 0.0f;     // kHasSpeed
    // kHasRpm: 0 at the empty end of the game's tachometer, 1 at its full end. The game's own scale,
    // not a number of revolutions: a skin maps it to its own dial.
    float rpmFraction = 0.0f;
    int32_t gear = 0;          // kHasGear: 0 neutral, -1 reverse, 1 and up forward
    float revLimitRpm = 0.0f;  // kHasRevLimit: the car's rev limit in rpm, as the game has it
    float topSpeedKph = 0.0f;  // kHasTopSpeed: the car's top speed in km/h, as the game has it
    // The pro skin's numbers (src/meters/gamemem/pro_data.h):
    float boost = 0.0f;        // kHasBoost: the turbo's boost as a share of the car's maximum, 0 to about 1
    float maxBoost = 0.0f;     // kHasBoost: the car's own maximum boost in bar (a gauge with real numbers is made from it)
    float tyreC[4] = {};       // kHasTyres: degrees Celsius: rear left, rear right, front left, front right
    float gLateral = 0.0f;     // kHasG: g, positive toward the car's right
    float gForward = 0.0f;     // kHasG: g, positive forward
    float powerKw = 0.0f;      // kHasPower: the engine's live power in kilowatts
    float torqueNm = 0.0f;     // kHasPower: the engine's live torque in newton metres
    float maxPowerKw = 0.0f;   // kHasPower: the car's own maximum power in kilowatts (engine plus electric motors), 0 when not read
    uint32_t valid = 0;
    uint64_t tickMs = 0;       // GetTickCount64 when it was measured
};

// One writer thread, any number of readers, no lock: a sequence counter around plain words (the
// writer makes it odd while it writes; a reader that saw an odd counter, or a different one before
// and after, tries again). A reader never sees half of one reading and half of another.
class Channel {
public:
    // Writer thread only.
    void Publish(const Reading& reading) {
        uint32_t words[kWords];
        Pack(reading, words);
        const uint32_t start = seq_.load(std::memory_order_relaxed);
        seq_.store(start + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        for (int i = 0; i < kWords; ++i) {
            words_[i].store(words[i], std::memory_order_relaxed);
        }
        seq_.store(start + 2, std::memory_order_release);
        published_.store(1, std::memory_order_relaxed);
    }

    // Writer thread only: nothing valid right now (the game's own meter is not on screen). Readers
    // then get false until the next Publish.
    void Clear() {
        Reading empty;
        Publish(empty);
    }

    // Any thread. False when nothing valid has been published (never, or cleared since).
    bool Read(Reading* out) const {
        for (int attempt = 0; attempt < 8; ++attempt) {
            const uint32_t before = seq_.load(std::memory_order_acquire);
            if (before & 1u) {
                continue;
            }
            uint32_t words[kWords];
            for (int i = 0; i < kWords; ++i) {
                words[i] = words_[i].load(std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq_.load(std::memory_order_relaxed) != before) {
                continue;
            }
            Reading reading;
            Unpack(words, &reading);
            *out = reading;
            return published_.load(std::memory_order_relaxed) != 0 && reading.valid != 0;
        }
        return false;   // the writer was busy every time: the caller draws the next frame
    }

private:
    static constexpr int kWords = 19;

    static void Pack(const Reading& r, uint32_t* w) {
        std::memcpy(&w[0], &r.speedKph, 4);
        std::memcpy(&w[1], &r.rpmFraction, 4);
        w[2] = static_cast<uint32_t>(r.gear);
        w[3] = r.valid;
        w[4] = static_cast<uint32_t>(r.tickMs & 0xFFFFFFFFu);
        w[5] = static_cast<uint32_t>(r.tickMs >> 32);
        std::memcpy(&w[6], &r.revLimitRpm, 4);
        std::memcpy(&w[7], &r.topSpeedKph, 4);
        std::memcpy(&w[8], &r.boost, 4);
        for (int i = 0; i < 4; ++i) std::memcpy(&w[9 + i], &r.tyreC[i], 4);
        std::memcpy(&w[13], &r.gLateral, 4);
        std::memcpy(&w[14], &r.gForward, 4);
        std::memcpy(&w[15], &r.powerKw, 4);
        std::memcpy(&w[16], &r.torqueNm, 4);
        std::memcpy(&w[17], &r.maxBoost, 4);
        std::memcpy(&w[18], &r.maxPowerKw, 4);
    }
    static void Unpack(const uint32_t* w, Reading* r) {
        std::memcpy(&r->speedKph, &w[0], 4);
        std::memcpy(&r->rpmFraction, &w[1], 4);
        r->gear = static_cast<int32_t>(w[2]);
        r->valid = w[3];
        r->tickMs = (static_cast<uint64_t>(w[5]) << 32) | w[4];
        std::memcpy(&r->revLimitRpm, &w[6], 4);
        std::memcpy(&r->topSpeedKph, &w[7], 4);
        std::memcpy(&r->boost, &w[8], 4);
        for (int i = 0; i < 4; ++i) std::memcpy(&r->tyreC[i], &w[9 + i], 4);
        std::memcpy(&r->gLateral, &w[13], 4);
        std::memcpy(&r->gForward, &w[14], 4);
        std::memcpy(&r->powerKw, &w[15], 4);
        std::memcpy(&r->torqueNm, &w[16], 4);
        std::memcpy(&r->maxBoost, &w[17], 4);
        std::memcpy(&r->maxPowerKw, &w[18], 4);
    }

    std::atomic<uint32_t> seq_{0};
    std::atomic<uint32_t> published_{0};
    std::atomic<uint32_t> words_[kWords] = {};
};

}  // namespace meters
