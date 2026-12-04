// The reading type and the lock-free channel that carries it (src\meters\telemetry.h).
#include "meterstest.h"

#include "meters/telemetry.h"

#include <windows.h>

#include <atomic>

namespace mtr {

namespace {

struct StressJob {
    meters::Channel* channel;
    std::atomic<bool> stop{false};
    long published = 0;
};

// Publishes readings whose fields always agree: speed = n, rpm = n / 1000, gear = n % 7,
// tick = n * 3 + 2^40, with n counting up to 99999 and round again. A reader that ever sees fields
// from two different readings breaks the pattern (consecutive readings differ in every field).
DWORD WINAPI Writer(LPVOID param) {
    auto* job = static_cast<StressJob*>(param);
    for (uint32_t counter = 1; !job->stop.load(); ++counter) {
        const uint32_t n = counter % 100000;   // the reader sees only this, so everything derives from it
        meters::Reading r;
        r.speedKph = static_cast<float>(n);
        r.rpmFraction = static_cast<float>(n) / 1000.0f;
        r.gear = static_cast<int32_t>(n % 7);
        r.valid = meters::kHasSpeed | meters::kHasRpm | meters::kHasGear;
        r.tickMs = static_cast<uint64_t>(n) * 3 + (static_cast<uint64_t>(1) << 40);
        job->channel->Publish(r);
        ++job->published;
    }
    return 0;
}

}  // namespace

void TestTelemetry() {
    meters::Channel channel;
    meters::Reading seen;

    Check(!channel.Read(&seen), "telemetry: nothing published yet reads as nothing");

    meters::Reading r;
    r.speedKph = 123.5f;
    r.rpmFraction = 0.75f;
    r.gear = 4;
    r.valid = meters::kHasSpeed | meters::kHasRpm | meters::kHasGear;
    r.tickMs = (static_cast<uint64_t>(7) << 32) | 12345u;   // above 32 bits: both halves must survive
    r.topSpeedKph = 322.5f;
    r.valid |= meters::kHasTopSpeed;
    channel.Publish(r);
    const bool got = channel.Read(&seen);
    Check(got && seen.topSpeedKph == 322.5f && (seen.valid & meters::kHasTopSpeed), "telemetry: the car's top speed travels with the reading");
    Check(got && seen.speedKph == 123.5f && seen.rpmFraction == 0.75f && seen.gear == 4 && seen.valid == r.valid &&
              seen.tickMs == r.tickMs,
          "telemetry: a published reading comes back whole, a 64-bit tick included",
          "got=%d speed=%g rpm=%g gear=%d valid=%u tick=%llu", got, seen.speedKph, seen.rpmFraction, seen.gear,
          seen.valid, static_cast<unsigned long long>(seen.tickMs));

    r.gear = -1;   // reverse is a number below zero
    r.valid = meters::kHasSpeed | meters::kHasGear;
    channel.Publish(r);
    Check(channel.Read(&seen) && seen.gear == -1 && (seen.valid & meters::kHasRpm) == 0,
          "telemetry: reverse (-1) survives and a field that was not measured stays unmarked");

    channel.Clear();
    Check(!channel.Read(&seen), "telemetry: cleared (the game's meter is not on screen) reads as nothing");
    channel.Publish(r);
    Check(channel.Read(&seen) && seen.gear == -1, "telemetry: publishing after a clear works again");

    // A drawing thread that finds the writer mid-write shows the last reading instead of nothing (a frame without the skin is a blink when
    // it is drawn into the game's frames); an empty channel still hides it.
    {
        meters::LastReading last;
        meters::Reading fresh, shown;
        fresh.speedKph = 96.0f;
        fresh.valid = meters::kHasSpeed;
        const bool none = !meters::ResolveReading(meters::Channel::ReadResult::Busy, fresh, &last, &shown);
        const bool valid = meters::ResolveReading(meters::Channel::ReadResult::Valid, fresh, &last, &shown) && shown.speedKph == 96.0f;
        meters::Reading garbage;
        garbage.speedKph = -1.0f;
        shown = garbage;
        const bool busy = meters::ResolveReading(meters::Channel::ReadResult::Busy, garbage, &last, &shown) && shown.speedKph == 96.0f;
        const bool empty = !meters::ResolveReading(meters::Channel::ReadResult::Empty, garbage, &last, &shown);
        const bool after = !meters::ResolveReading(meters::Channel::ReadResult::Busy, garbage, &last, &shown);
        Check(none && valid && busy && empty && after,
              "telemetry: a read that finds the writer busy shows the last reading; with none kept, or after the channel was cleared, nothing",
              "%d %d %d %d %d", none, valid, busy, empty, after);
        meters::Channel fresh2;
        meters::Reading seen2;
        Check(fresh2.ReadState(&seen2) == meters::Channel::ReadResult::Empty, "telemetry: a channel with nothing published reads as empty, not busy");
    }

    // One writer thread against this reader for 300 ms: every reading seen must be one whole reading.
    meters::Channel shared;
    StressJob job;
    job.channel = &shared;
    const HANDLE thread = CreateThread(nullptr, 0, Writer, &job, 0, nullptr);
    long reads = 0, torn = 0;
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < 300) {
        meters::Reading x;
        if (!shared.Read(&x)) continue;
        ++reads;
        const uint32_t n = static_cast<uint32_t>(x.speedKph);
        const bool whole = x.rpmFraction == static_cast<float>(n) / 1000.0f && x.gear == static_cast<int32_t>(n % 7) &&
                           x.tickMs == static_cast<uint64_t>(n) * 3 + (static_cast<uint64_t>(1) << 40);
        if (!whole) ++torn;
    }
    job.stop = true;
    if (thread) {
        WaitForSingleObject(thread, 5000);
        CloseHandle(thread);
    }
    Check(torn == 0 && reads > 1000, "telemetry: with a writer thread running, no reader ever sees half of two readings",
          "%ld torn of %ld reads, %ld published", torn, reads, job.published);
}

}  // namespace mtr
