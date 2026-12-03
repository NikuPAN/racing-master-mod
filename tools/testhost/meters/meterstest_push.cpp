// The power the car really gets (src\meters\gamemem\push_power.h): mass x the growth of speed squared over a quarter second.
#include "meterstest.h"

#include "meters/gamemem/push_power.h"

#include <cmath>

namespace mtr {

namespace {

using meters::gamemem::PushPower;

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// A drive at a constant acceleration, read every `stepMs` from `startKph`.
void Drive(PushPower* p, uint64_t fromMs, uint64_t toMs, uint64_t stepMs, float startKph, float accelMs2) {
    for (uint64_t t = fromMs; t <= toMs; t += stepMs) {
        const float seconds = static_cast<float>(t - fromMs) / 1000.0f;
        p->Add(t, startKph + accelMs2 * seconds * 3.6f);
    }
}

}  // namespace

void TestPush() {
    // 1000 kg gaining 5 m/s2 from 100 km/h, read 120 times a second: after one second, the window covers 1.0-0.25 s .. 1.0 s.
    {
        PushPower p;
        Drive(&p, 10000, 11000, 8, 100.0f, 5.0f);
        // The exact rate of kinetic energy between the window's two readings (8 ms steps: the newest reading at least 250 ms old is 256 ms back).
        const float vNow = (100.0f / 3.6f) + 5.0f * 1.0f, vThen = (100.0f / 3.6f) + 5.0f * (1.0f - 0.256f);
        const float expected = 1000.0f * (vNow * vNow - vThen * vThen) / (2.0f * 0.256f);
        const float w = p.Watts(1000.0f);
        Check(Near(w, expected, expected * 0.002f), "push: 1000 kg gaining 5 m/s2 at 100-118 km/h gets the rate its kinetic energy grows",
              "got %.0f W, expected %.0f W", static_cast<double>(w), static_cast<double>(expected));
        Check(w > 150000.0f && w < 170000.0f, "push: that is about 160 kW (mass x acceleration x speed)", "got %.0f W", static_cast<double>(w));
        Check(Near(p.Watts(892.0f), w * 0.892f, w * 0.001f), "push: the power scales with the car's own mass", "");
    }
    // Losing speed or keeping it: 0, never negative.
    {
        PushPower p;
        Drive(&p, 0, 1000, 8, 150.0f, -8.0f);
        Check(p.Watts(1200.0f) == 0.0f, "push: braking shows 0, not a negative power", "got %.1f", static_cast<double>(p.Watts(1200.0f)));
        PushPower q;
        Drive(&q, 0, 1000, 8, 150.0f, 0.0f);
        Check(q.Watts(1200.0f) == 0.0f, "push: a steady speed shows 0 (air drag is not counted)", "got %.1f", static_cast<double>(q.Watts(1200.0f)));
    }
    // Not enough history yet, and a reading too old to count.
    {
        PushPower p;
        Drive(&p, 0, 200, 8, 50.0f, 5.0f);
        Check(p.Watts(1000.0f) == 0.0f, "push: 0 until the readings cover a quarter second", "got %.1f", static_cast<double>(p.Watts(1000.0f)));
        p.Add(300, 52.0f);
        Check(p.Watts(1000.0f) > 0.0f, "push: a number once they do", "");
        PushPower gap;
        gap.Add(0, 50.0f);
        gap.Add(1500, 80.0f);
        Check(gap.Watts(1000.0f) == 0.0f, "push: a reading more than a second old (a pause) is not used", "got %.1f", static_cast<double>(gap.Watts(1000.0f)));
    }
    // A crash or a reset to the start: faster than any car can gain speed.
    {
        PushPower p;
        p.Add(0, 0.0f);
        p.Add(250, 40.0f);   // 0 to 40 km/h in a quarter second: 44 m/s2
        Check(p.Watts(1000.0f) == 0.0f, "push: a jump in speed beyond 25 m/s2 (a crash, a reset) shows 0", "got %.1f", static_cast<double>(p.Watts(1000.0f)));
        p.Add(500, 60.0f);   // then 22 m/s2 over the last quarter second: a hard but possible launch
        Check(p.Watts(1000.0f) > 0.0f, "push: the next plausible quarter second counts again", "");
    }
    // Time going backwards starts again; the same moment read twice keeps the newer number; Reset forgets.
    {
        PushPower p;
        Drive(&p, 5000, 6000, 8, 100.0f, 3.0f);
        p.Add(100, 100.0f);
        Check(p.Watts(1000.0f) == 0.0f, "push: a time that goes backwards starts the history again", "");
        PushPower same;
        same.Add(0, 100.0f);
        same.Add(300, 100.0f);
        same.Add(300, 110.0f);
        Check(same.Watts(1000.0f) > 0.0f, "push: the same moment read twice keeps the newer speed", "");
        same.Reset();
        same.Add(400, 120.0f);
        Check(same.Watts(1000.0f) == 0.0f, "push: Reset forgets the history (a new car)", "");
        Check(same.Watts(0.0f) == 0.0f && same.Watts(-5.0f) == 0.0f, "push: no mass, no power", "");
    }
    // More readings than the history holds (three seconds at 125 a second: 376 readings, 256 kept): still the last quarter second.
    {
        PushPower p;
        Drive(&p, 0, 3000, 8, 60.0f, 4.0f);
        const float v1 = 60.0f / 3.6f + 4.0f * 3.0f, v0 = 60.0f / 3.6f + 4.0f * (3.0f - 0.256f);
        const float expected = 1000.0f * (v1 * v1 - v0 * v0) / (2.0f * 0.256f);
        Check(Near(p.Watts(1000.0f), expected, expected * 0.002f), "push: a long drive keeps measuring over the last quarter second", "got %.0f, expected %.0f",
              static_cast<double>(p.Watts(1000.0f)), static_cast<double>(expected));
    }
}

}  // namespace mtr
