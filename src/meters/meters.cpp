#include "meters.h"

#include "skin.h"
#include "skin_draw.h"
#include "telemetry.h"

#include "../core/log.h"
#include "../core/worker.h"
#include "../music/panel/overlay.h"

#include <windows.h>

#include <cstdlib>

namespace {

// Constant-initialised: no start-up constructor (build gate 3).
volatile long g_running = 0;

// What the game's own meter says, written by the screen reader (not built yet). A function-local
// static, so nothing runs at load time.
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
    if (!panelOn) {
        Log("meters: switched on in settings, but the meters are drawn through the panel and [panel] mode is off, so "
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

    OverlayClient client = {};
    client.deviceChanged = &meters::DrawDeviceChanged;
    client.wantsFrame = &meters::DrawWantsFrame;
    client.draw = &meters::DrawFrame;
    if (!OverlayAddClient(client)) {
        Log("meters: the panel's frame has no room for the meters; they stay off");
        return;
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
        meters::DrawSetSkin(new meters::LoadedSkin(static_cast<meters::LoadedSkin&&>(skin)));
        if (!settings.demo) {
            Log("meters: the skin will follow the game's own meter on screen, which this build cannot read yet. Under "
                "[meters] write demo=1 to see the skin move with a made-up drive.");
        } else {
            Log("meters: the demo drive is on: the skin shows a made-up drive, not the game's numbers");
        }
    }
}

bool MetersRunning() {
    return g_running != 0;
}
