// The worker of the meters-only build (out\hud\version.dll; docs/agent-notes/builds.md). It replaces worker.cpp, so this build holds no
// music player, no music panel, no hook on the game's present call, no creation watch and no window procedure: the game's window is
// found among the process's own windows and the meters draw in a window of their own (src/meters/window).
//
// It keeps what the full worker does around the same steps, in the same words: the first log line names the program that loaded the DLL,
// the settings follow, stage 0 switches everything off, then it waits for the game window.

#include "worker.h"

#include "log.h"
#include "settings.h"

#include "../meters/meters.h"

namespace {

volatile HWND g_gameWindow = nullptr;

constexpr char kVersion[] = "0.3.0 (speedometer and tachometer skins only: no music player, no hook on the game's frames)";

HMODULE g_self = nullptr;
bool g_testHost = false;

struct WindowSearch {
    DWORD pid;
    bool requireVisible;
    HWND found;
};

BOOL CALLBACK FindGameWindow(HWND window, LPARAM param) {
    auto* search = reinterpret_cast<WindowSearch*>(param);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != search->pid) {
        return TRUE;
    }
    RECT rect = {};
    if (!GetClientRect(window, &rect) || rect.right < 320 || rect.bottom < 200) {
        return TRUE;
    }
    if (search->requireVisible && !IsWindowVisible(window)) {
        return TRUE;
    }
    search->found = window;
    return FALSE;
}

DWORD WINAPI ModThread(LPVOID) {
    LogOpen();

    wchar_t exe[MAX_PATH] = L"";
    char exe8[MAX_PATH * 3];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    Log("Racing Master Mod %s loaded into %s (process %lu)", kVersion, LogUtf8(exe, exe8, sizeof(exe8)),
        GetCurrentProcessId());

    // The meters-only build exists for the meters: they are on, with the sample skin "normal", until the player's settings say otherwise.
    Settings defaults;
    defaults.meters.enabled = true;
    lstrcpyA(defaults.meters.skin, "normal");
    const Settings settings = ReadSettings(g_self, &defaults);
    Log("settings: stage %u%s", settings.stage, g_testHost ? " (developer test host)" : "");
    if (settings.stage == 0) {
        Log("stage 0: the mod is switched off; nothing else will happen");
        return 0;
    }

    // Poll four times a second, once a second after two minutes.
    WindowSearch search = {GetCurrentProcessId(), !g_testHost, nullptr};
    for (ULONGLONG waited = 0; !search.found;) {
        EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
        if (!search.found) {
            if (waited == 120000) {
                Log("still waiting for the game window after 2 min");
            }
            const DWORD interval = waited < 120000 ? 250 : 1000;
            Sleep(interval);
            waited += interval;
        }
    }
    Log("game window found");
    g_gameWindow = search.found;
    {
        // user32 is delay-loaded: the functions the window thread polls with are resolved here once.
        DWORD pid = 0;
        RECT rect = {};
        GetWindowThreadProcessId(search.found, &pid);
        GetClientRect(search.found, &rect);
        IsWindowVisible(search.found);
    }
    if (!g_testHost) {
        Sleep(3000);   // let the game finish creating its window before anything of ours reads it
    }
    Log("no music, no panel and no hook on the game's present call in this build; the meters have a window of their own");
    MetersStart(settings.meters, false);
    return 0;
}

}  // namespace

bool ModIsTestHost() {
    return g_testHost;
}

HWND ModGameWindow() {
    return g_gameWindow;
}

void StartModThread(HMODULE self, bool testHost) {
    g_self = self;
    g_testHost = testHost;
    const HANDLE thread = CreateThread(nullptr, 0, ModThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    }
}
