#include "meters.h"

#include "demo_source.h"
#include "gamemem/car_source.h"
#include "skin.h"
#include "skin_draw.h"
#include "skin_switch.h"
#include "telemetry.h"

#include "../core/log.h"
#include "../core/worker.h"
#include "../music/panel/overlay.h"   // in the hud build, implemented by the meters' own frame drawer (frame/meter_frame.cpp)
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

// The skin on screen, by folder name. A function-local static pointer: no start-up constructor (build gate 3).
std::wstring& CurrentSkin() {
    static std::wstring* name = new std::wstring();
    return *name;
}

std::wstring SkinsFolder() {
    return std::wstring(LogDirectory()) + L"\\skins";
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
    // The meters-only build draws in a window of its own unless display=frame asks for the game's frames; `panelOn` then says
    // whether the meters' frame drawer started (frame/meter_frame.cpp). If it did not, the window is used and the log said why.
    const bool window = settings.display != 2 || !panelOn;
    if (settings.display == 2 && !panelOn) {
        Log("meters: display=frame could not start (the line above says why), so the skin is drawn in its own window");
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
    if (ModIsTestHost()) {
        wchar_t text[32] = L"";
        const DWORD n = GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_DEMO_RPM", text, 32);
        if (n > 0 && n < 32) meters::DrawSetDemoRpm(static_cast<float>(_wtof(text)));
        const DWORD twin = GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_DEMO_BOOST2", text, 32);
        if (twin > 0 && twin < 32) meters::DrawSetDemoTwin(_wtoi(text));
    }

    // A window of its own is the default in the game (the skin flickered with NVIDIA Smooth Motion when drawn into the game's frames); the
    // test host's runs draw through the panel's frame unless a test asks for the window.
    if (window) {
        meters::DrawSetWindowMode(true);
    }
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
        CurrentSkin() = Widen(settings.skin);
        if (ModIsTestHost()) {
            // Test host only: start with some groups hidden, as the hotkeys would leave them (letters g, b, t, p).
            wchar_t hidden[16] = L"";
            const DWORD h = GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_METERS_HIDDEN", hidden, 16);
            if (h > 0 && h < 16) {
                for (const wchar_t* c = hidden; *c; ++c) MetersToggleGroup(static_cast<char>(*c));
            }
        }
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

void MetersSwitchSkin() {
    if (!g_running) return;
    const std::vector<std::wstring> names = meters::ListSkinFolders(SkinsFolder());
    if (names.size() < 2) {
        Log("meters: hotkey: there is only %u skin in the skins folder, so there is nothing to switch to. Put another skin's folder next to it.", static_cast<unsigned>(names.size()));
        return;
    }
    const std::wstring next = meters::NextSkinName(names, CurrentSkin());
    meters::LoadedSkin skin;
    std::vector<meters::SkinMessage> messages;
    const bool ok = meters::LoadSkinFolder(SkinsFolder() + L"\\" + next, &skin, &messages);
    LogMessages(messages);
    char shown[64] = "";
    WideCharToMultiByte(CP_UTF8, 0, next.c_str(), -1, shown, sizeof(shown), nullptr, nullptr);
    if (!ok) {
        Log("meters: hotkey: the skin \"%s\" did not load, so the one on screen stays", shown);
        return;
    }
    meters::DrawSetSkin(new meters::LoadedSkin(static_cast<meters::LoadedSkin&&>(skin)));
    CurrentSkin() = next;
    Log("meters: hotkey: switched to the skin \"%s\" (%u skins in the folder)", shown, static_cast<unsigned>(names.size()));
}

void MetersPollHotkeys(HWND game, bool keyWasDown[5]) {
    static const int letters[5] = {'S', 'G', 'B', 'T', 'P'};
    const bool front = game && GetForegroundWindow() == game;
    const bool modifiers = front && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000);
    for (int i = 0; i < 5; ++i) {
        const bool down = modifiers && (GetAsyncKeyState(letters[i]) & 0x8000);
        if (down && !keyWasDown[i]) {
            if (i == 0) MetersSwitchSkin();
            else MetersToggleGroup(static_cast<char>(letters[i]));
        }
        keyWasDown[i] = down;
    }
}

void MetersToggleGroup(char letter) {
    uint32_t bit = 0;
    const char* what = "";
    switch (letter) {
        case 'G': case 'g': bit = meters::kHasG; what = "the G meter"; break;
        case 'B': case 'b': bit = meters::kHasBoost; what = "the boost gauge"; break;
        case 'T': case 't': bit = meters::kHasTyres; what = "the tyres"; break;
        case 'P': case 'p': bit = meters::kHasPower; what = "the power and torque"; break;
        default: return;
    }
    const uint32_t hidden = meters::DrawHiddenGroups() ^ bit;
    meters::DrawSetHiddenGroups(hidden);
    Log("meters: hotkey: %s %s", what, (hidden & bit) ? "hidden" : "shown again");
}
