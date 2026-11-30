// The made-up drive (src\meters\demo_source.h).
#include "meterstest.h"

#include "meters/demo_source.h"

#include <cmath>

namespace mtr {

void TestDemo() {
    using meters::DemoReading;

    const meters::Reading start = DemoReading(0.0);
    Check(start.valid == (meters::kHasSpeed | meters::kHasRpm | meters::kHasGear | meters::kHasBoost | meters::kHasTyres | meters::kHasG | meters::kHasPower) && start.speedKph == 0.0f &&
              start.gear == 0 && std::fabs(start.rpmFraction - 0.12f) < 0.001f,
          "demo: the drive starts at a standstill in neutral with the engine idling",
          "speed=%g rpm=%g gear=%d", start.speedKph, start.rpmFraction, start.gear);

    // Walk one lap in 16 ms steps (60 frames a second) and look at what a needle would do.
    float maxSpeed = 0.0f, maxStep = 0.0f, previousSpeed = 0.0f, previousRpm = 0.0f;
    int previousGear = 0;
    int upshifts = 0, downshifts = 0, rpmDropsAtUpshift = 0, outOfRange = 0, gearJumps = 0;
    double firstTop = -1.0;
    for (double t = 0.0; t < meters::kDemoLapSeconds; t += 0.016) {
        const meters::Reading r = DemoReading(t);
        if (r.rpmFraction < 0.0f || r.rpmFraction > 1.0f || r.speedKph < 0.0f || r.speedKph > meters::kDemoTopSpeedKph + 0.01f ||
            r.gear < 0 || r.gear > 6) {
            ++outOfRange;
        }
        if (r.speedKph > maxSpeed) maxSpeed = r.speedKph;
        if (firstTop < 0.0 && r.speedKph >= meters::kDemoTopSpeedKph - 0.01f) firstTop = t;
        if (t > 0.0) {
            const float step = std::fabs(r.speedKph - previousSpeed);
            if (step > maxStep) maxStep = step;
            if (r.gear > previousGear && previousGear >= 1) {
                ++upshifts;
                if (r.rpmFraction < previousRpm - 0.1f) ++rpmDropsAtUpshift;
            }
            if (r.gear < previousGear && r.gear >= 1) ++downshifts;
            if (std::abs(r.gear - previousGear) > 1 && !(r.gear == 0 || previousGear == 0)) ++gearJumps;
        }
        previousSpeed = r.speedKph;
        previousRpm = r.rpmFraction;
        previousGear = r.gear;
    }
    Check(outOfRange == 0, "demo: speed, rpm and gear stay inside their ranges for a whole lap", "%d readings out of range",
          outOfRange);
    Check(maxSpeed >= meters::kDemoTopSpeedKph - 0.01f, "demo: the drive reaches its top speed", "max %g km/h", maxSpeed);
    Check(maxStep < 2.0f, "demo: speed never jumps (no more than 2 km/h between two frames at 60 a second)",
          "largest step %g km/h", maxStep);
    Check(upshifts == 5, "demo: it shifts up through all six gears on the way", "%d upshifts", upshifts);
    Check(rpmDropsAtUpshift == 5, "demo: the rpm falls by more than a tenth at every upshift", "%d of 5", rpmDropsAtUpshift);
    Check(downshifts >= 5, "demo: braking shifts down again", "%d downshifts", downshifts);
    Check(gearJumps == 0, "demo: the gear never skips one", "%d skips", gearJumps);

    const meters::Reading a = DemoReading(12.34);
    const meters::Reading b = DemoReading(12.34 + meters::kDemoLapSeconds);
    Check(a.speedKph == b.speedKph && a.rpmFraction == b.rpmFraction && a.gear == b.gear,
          "demo: the same moment of the next lap gives the same reading (a pure function of time)");
    const meters::Reading negative = DemoReading(-5.0);
    Check(negative.speedKph == 0.0f && negative.gear == 0, "demo: a negative time is read as the start, not as garbage");
}

}  // namespace mtr
