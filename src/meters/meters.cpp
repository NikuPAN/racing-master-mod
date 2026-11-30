#include "meters.h"

#include "demo_source.h"
#include "gamemem/car_source.h"
#include "skin.h"
#include "skin_draw.h"
#include "telemetry.h"

#include "../core/log.h"
#include "../core/worker.h"
#if !defined(RMM_HUD_ONLY)
#include "../music/panel/overlay.h"
#endif
#include "window/meter_window.h"

#include <windows.h>

#include <cstdlib>

namespace {

// Constant-initialised: no start-up constructor (build gate 3).
volatile long g_running = 0;

// What the game's car says, written by the thread that reads the game's memory (gamemem/car_source.cpp). A
// function-local static, so nothing runs at load time.
meters::Channel& GameChannel() {
    static meters::Channel channel;
    return channel;
}

std::wstring Widen(const char* utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring wide(static_cast<size_t>(n > 0 ? n : 1), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, &wide[0], n);
    wide.resize(wcslen(wide.c_str()));
    return wide;
}

void LogMessages(const std::vector<meters::SkinMessage>& messages) {
    for (const meters::SkinMessage& m : messages) {
        Log("meters: %s%s", m.fatal ? "problem: " : "note: ", m.text.c_str());
    }
}

}  // namespace

void MetersStart(const MeterSettings& settings, bool panelOn) {
    if (!settings.enabled) {
        return;   // off by default: a feature the player did not ask for says nothing
    }
#if defined(RMM_HUD_ONLY)
    // The meters-only build has no panel and no hook on the game's frames: the window is the only way.
    const bool window = true;
    if (settings.display == 2) {
        Log("meters: display=frame is not available in this build (it has no hook on the game's frames); the skin is drawn in its own window");
    }
#else
    const bool window = settings.display == 1 || (settings.display == 0 && !ModIsTestHost());
#endif
    if (!panelOn && !window) {
        Log("meters: switched on in settings, but display=frame draws the meters through the panel and [panel] mode is off, so "
            "they stay off");
        return;
    }

    // Test host only: freeze the demo drive at one moment so a screenshot shows known numbers.
    double fixedDemo = -1.0;
    if (ModIsTestHost()) {
        wchar_t text[32] = L"";
        const DWORD n = GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_DEMO_TIME", text, 32);
        if (n > 0 && n < 32) fixedDemo = _wtof(text);
    }
    meters::DrawConfigure(settings, &GameChannel(), fixedDemo);

    // A window of its own is the default in the game (the skin flickered with NVIDIA Smooth Motion when drawn into the game's frames); the
    // test host's runs draw through the panel's frame unless a test asks for the window.
    if (window) {
        meters::DrawSetWindowMode(true);
    }
#if !defined(RMM_HUD_ONLY)
    else {
        OverlayClient client = {};
        client.deviceChanged = &meters::DrawDeviceChanged;
        client.wantsFrame = &meters::DrawWantsFrame;
        client.draw = &meters::DrawFrame;
        if (!OverlayAddClient(client)) {
            Log("meters: the panel's frame has no room for the meters; they stay off");
            return;
        }
    }
#endif
    g_running = 1;

    const std::wstring skins = std::wstring(LogDirectory()) + L"\\skins";
    if (settings.skin[0] == '\0') {
        Log("meters: switched on, but no skin is chosen. Under [meters] in settings.ini write skin=<folder name>; skins "
            "are folders inside the \"skins\" folder next to the log.");
    } else {
        meters::LoadedSkin skin;
        std::vector<meters::SkinMessage> messages;
        const bool ok = meters::LoadSkinFolder(skins + L"\\" + Widen(settings.skin), &skin, &messages);
        LogMessages(messages);
        if (!ok) {
            Log("meters: the skin \"%s\" did not load, so nothing is drawn", settings.skin);
            return;
        }
        Log("meters: the skin \"%s\" loaded (%zu elements, %zu pictures)", skin.def.name.c_str(),
            skin.def.elements.size(), skin.pictures.size());
        // A tachometer in rpm needs the car's rev limit: say which number it uses, or why it stays hidden.
        bool rpmNumbers = false;
        for (const meters::SkinElement& e : skin.def.elements) {
            rpmNumbers = rpmNumbers || (e.rpmUnits && e.type != meters::ElementType::Image);
        }
        if (rpmNumbers) {
            if (settings.demo) {
                if (settings.revLimit > 0) {
                    Log("meters: the demo drive's rpm numbers use the rev limit you gave, %u rpm", settings.revLimit);
                } else {
                    Log("meters: the tachometer shows rpm numbers, and no rev limit is given, so the demo drive pretends to be "
                        "a car with %u rpm. Under [meters] write rev_limit=<your car's limit> for the real numbers.",
                        meters::kDemoRevLimitRpm);
                }
            } else if (settings.revLimit > 0) {
                Log("meters: the tachometer shows rpm numbers from the car's own rev limit as the game has it; if that cannot be read "
                    "it uses the rev limit you gave, %u rpm", settings.revLimit);
            } else {
                Log("meters: the tachometer shows rpm numbers from the car's own rev limit as the game has it; if that cannot be read "
                    "it stays hidden. Under [meters] write rev_limit=<your car's limit in rpm> to have a fallback.");
            }
        }
        meters::DrawSetSkin(new meters::LoadedSkin(static_cast<meters::LoadedSkin&&>(skin)));
        if (!settings.demo) {
            if (meters::gamemem::CarSourceStart(&GameChannel(), settings.revLimit, settings.capture)) {
                Log("meters: the skin follows the player's car, read from the game's memory (read only; nothing is written to the game)");
            } else {
                Log("meters: the thread that reads the game's memory could not start, so the skin shows nothing. Under [meters] write "
                    "demo=1 to see the skin move with a made-up drive.");
            }
        } else {
            Log("meters: the demo drive is on: the skin shows a made-up drive, not the game's numbers");
        }
        if (window) {
            if (MeterWindowStart(settings, ModIsTestHost())) {
                Log("meters: the skin is drawn in a window of its own above the game (no part of it goes through the game's frames)");
            } else {
                Log("meters: the thread of the meter window could not start, so the skin is not shown. Under [meters] write display=frame to draw it "
                    "through the game's frames instead.");
            }
        } else {
            Log("meters: the skin is drawn through the game's frames (display=frame)");
        }
    }
}

bool MetersRunning() {
    return g_running != 0;
}
