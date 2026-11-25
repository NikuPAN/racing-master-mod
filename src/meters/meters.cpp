#include "meters.h"

#include "../core/log.h"

namespace {

// Constant-initialised: no start-up constructor (build gate 3).
volatile long g_running = 0;

}  // namespace

void MetersStart(const MeterSettings& settings, bool panelOn) {
    if (!settings.enabled) {
        return;   // off by default: a feature the player did not ask for says nothing
    }
    if (!panelOn) {
        Log("meters: switched on in settings, but the meters are drawn through the panel and [panel] mode is off, so "
            "they stay off");
        return;
    }
    g_running = 1;
    Log("meters: switched on (nothing is read or drawn yet in this build)");
}

bool MetersRunning() {
    return g_running != 0;
}
