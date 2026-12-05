// The worker of the meters-only build (out\hud\version.dll; docs/agent-notes/builds.md). It replaces worker.cpp, so this build holds no
// music player, no music panel and no window procedure: the game's window is found among the process's own windows and by default
// the meters draw in a window of their own (src/meters/window), with no hook on the game's present call and no creation watch.
// Only with [meters] display=frame (the owner, 2026-12-04, docs/agent-notes/meters-in-frame-option.md) does it install the creation
// watch and the frame hook of src/core, and the meters draw into the game's frames through src/meters/frame.
//
// It keeps what the full worker does around the same steps, in the same words: the first log line names the program that loaded the DLL,
// the settings follow, stage 0 switches everything off, then it waits for the game window.

#include "worker.h"

#include "creation_watch.h"
#include "layer_search.h"
#include "log.h"
#include "present_hook.h"
#include "settings.h"
#include "smooth_motion.h"

#include "../meters/frame/meter_frame.h"
#include "../meters/meters.h"
#include "../music/panel/overlay.h"   // the frame seam; in this build implemented by src/meters/frame/meter_frame.cpp

#include <dxgi1_2.h>

namespace {

volatile HWND g_gameWindow = nullptr;

constexpr char kVersion[] = "0.4.0 (speedometer and tachometer skins only: no music player, no hook on the game's frames)";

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

// The candidate LayerSearchPick chose, checked through its own interface before its function table is changed: it must answer
// as a swap chain with the same table, and describe the same window as the real swap chain NVIDIA presents. The calls are the
// layer's own QueryInterface, GetDesc and Release, which the game calls too; a fault in them means "not confirmed". No C++
// objects with destructors here (__try). Writes the reason when it is not confirmed.
bool ConfirmLayer(IDXGISwapChain* layer, IDXGISwapChain* real, bool* hasPresent1, const char** reason) {
    *hasPresent1 = false;
    __try {
        void** const table = *reinterpret_cast<void***>(layer);
        IDXGISwapChain* chain = nullptr;
        if (FAILED(layer->QueryInterface(__uuidof(IDXGISwapChain), reinterpret_cast<void**>(&chain))) || !chain) {
            *reason = "it does not answer as a swap chain";
            return false;
        }
        const bool sameTable = *reinterpret_cast<void***>(chain) == table;
        DXGI_SWAP_CHAIN_DESC mine = {}, theirs = {};
        const bool described = SUCCEEDED(chain->GetDesc(&mine)) && SUCCEEDED(real->GetDesc(&theirs));
        chain->Release();
        if (!sameTable) {
            *reason = "it answers as a swap chain through another function table";
            return false;
        }
        if (!described || mine.OutputWindow != theirs.OutputWindow) {
            *reason = "it does not describe the same window as the swap chain NVIDIA presents";
            return false;
        }
        IDXGISwapChain1* chain1 = nullptr;
        if (SUCCEEDED(layer->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&chain1))) && chain1) {
            *hasPresent1 = *reinterpret_cast<void***>(chain1) == table;
            chain1->Release();
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *reason = "a call into it failed";
        return false;
    }
}

// Step 2 of the layer search (the owner's agreement of 2026-12-05): attach the frame hook to the stand-in found in memory, so the
// meters are drawn into the game's own frame on the game's thread, before NVIDIA shows it or makes frames from it. When nothing
// qualifies the meters stay where they are (on the frames NVIDIA shows). True when attached.
bool AttachToFoundLayer(const LayerSearchResult& result, IDXGISwapChain* real) {
    const char* reason = "";
    const int pick = LayerSearchPick(result, &reason);
    if (pick < 0) {
        Log("layer search: not attached: %s; the meters stay on the frames NVIDIA shows", reason);
        return false;
    }
    auto* const layer = reinterpret_cast<IDXGISwapChain*>(result.found[pick].object);
    bool hasPresent1 = false;
    if (!ConfirmLayer(layer, real, &hasPresent1, &reason)) {
        Log("layer search: candidate %d not attached: %s; the meters stay on the frames NVIDIA shows", pick + 1, reason);
        return false;
    }
    if (!PresentHookAdoptLayer(layer, hasPresent1)) {
        Log("layer search: candidate %d not attached: its function table could not be changed (error %lu); the meters stay on the "
            "frames NVIDIA shows", pick + 1, GetLastError());
        return false;
    }
    Log("layer search: attached to candidate %d (%s): the meters move into the game's own frame as soon as the game presents through it",
        pick + 1, hasPresent1 ? "Present and Present1" : "Present");
    return true;
}

// display=frame only: the worker stays for the session. About every 30 ms it looks at the hotkeys (switching a skin reads
// files, which the frame thread must not do); once a second it checks for NVIDIA Smooth Motion and logs new swap chains; 10 s
// after attaching it says whether the game's frames arrive. It ends when the drawing in the frames has switched itself off.
void WatchFrames(const MeterSettings& meters) {
    SmoothMotionCheck smoothMotion;
    bool keyWasDown[5] = {};
    const ULONGLONG start = GetTickCount64();
    ULONGLONG nextSecond = 0;
    bool tenSecondsLogged = false;
    ULONGLONG nextReport = start + 30000;
    PresentHookCounters lastHook = PresentHookGetCounters();
    MeterFrameCounts lastDraw = MeterFrameGetCounts();
    ULONGLONG searchAt = 0;   // Smooth Motion seen and its layer not: when to look for the layer in memory (once)
    ULONGLONG attachedAt = 0;   // attached to the layer found in memory, and its first game frame not seen yet
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        if (meters.hotkeys && !g_testHost) {
            MetersPollHotkeys(g_gameWindow, keyWasDown);
        }
        if (now >= nextSecond) {
            nextSecond = now + 1000;
            CreationWatchLogNew();
            if (smoothMotion.Tick(g_testHost)) {
                if (PresentHookGetLayerState().attached) {
                    Log("NVIDIA Smooth Motion is on for this game (NvPresent64.dll is loaded). The game hands its frames to NVIDIA's layer and the mod "
                        "draws the meters into the game's own frame before that, so they are part of every frame NVIDIA shows.");
                } else {
                    searchAt = now + 3000;
                    Log("NVIDIA Smooth Motion is on for this game (NvPresent64.dll is loaded), and the mod did not see NVIDIA's layer being made, so "
                        "the meters are drawn on the frames NVIDIA shows and take turns with the game's drawing. They may flicker; turn Smooth Motion "
                        "off for Racing Master in the NVIDIA app, or write display=window under [meters].");
                }
            }
            // The owner's choices of 2026-12-05 (layer_search.h): find NVIDIA's stand-in in memory and attach to it. Once the frame
            // hook is bound to the swap chain NVIDIA presents and frames arrive; the module that asked for that swap chain is the layer's.
            if (searchAt != 0 && now >= searchAt && PresentHookGetCounters().gameFrames > 60) {
                IDXGISwapChain* const real = PresentHookBoundSwapChain();
                const HMODULE maker = real ? CreationWatchMakerOf(real) : nullptr;
                searchAt = 0;
                if (!real || !maker) {
                    Log("layer search: not run: %s", real ? "the creation watch did not see the swap chain the game's frames reach the mod on being made"
                                                          : "no swap chain is bound yet");
                } else if (const LayerSearchResult* result = LayerSearchLog(real, maker)) {
                    if (AttachToFoundLayer(*result, real)) attachedAt = now;
                }
            }
            if (attachedAt != 0) {
                if (PresentHookGetLayerState().drawingThere) {
                    attachedAt = 0;
                    Log("meters: the game's frames now come through NVIDIA's layer, and the meters are drawn into each of them before NVIDIA "
                        "shows it or makes frames from it");
                } else if (now - attachedAt > 10000) {
                    attachedAt = 0;
                    Log("meters: no game frame came through the layer found in memory in 10 s; the meters stay on the frames NVIDIA shows");
                }
            }
            if (PresentHookSwitchedOff() || PanelSwitchedOff()) {
                Log("meters: the drawing in the game's frames is off for this session (the line above says why); the game is unaffected");
                return;
            }
        }
        // Every 30 s: what happened to the game's frames, so a blink can be traced (the owner's run of 2026-12-04: the whole gauge
        // blinked while the car stood still). Frames passed on untouched by the hook and frames the drawer could not draw both lack the meters.
        if (now >= nextReport) {
            nextReport = now + 30000;
            const PresentHookCounters hook = PresentHookGetCounters();
            const MeterFrameCounts draw = MeterFrameGetCounts();
            Log("meters: in the last 30 s, %llu of the game's frames: the meters drawn into %llu, nothing to show in %llu, not drawn (a drawing step failed) "
                "in %llu; passed on by the hook without the meters: %llu from a second thread, %llu while another was drawing, %llu shown by the layer below; "
                "%llu reads found the reading mid-write and showed the last one",
                hook.gameFrames - lastHook.gameFrames, draw.drawn - lastDraw.drawn, draw.nothingToShow - lastDraw.nothingToShow,
                draw.notDrawn - lastDraw.notDrawn, hook.otherThreadPresents - lastHook.otherThreadPresents,
                hook.concurrentSkips - lastHook.concurrentSkips, hook.underLayerPresents - lastHook.underLayerPresents,
                draw.busyReads - lastDraw.busyReads);
            lastHook = hook;
            lastDraw = draw;
        }
        if (!tenSecondsLogged && now - start >= 10000) {
            tenSecondsLogged = true;
            const unsigned long long frames = PresentHookGetCounters().gameFrames;
            if (frames > 0) {
                Log("meters: 10 s in, %llu of the game's frames reached the meters' drawing", frames);
            } else {
                Log("meters: 10 s in, none of the game's frames reached the meters' drawing, so they cannot appear there. Another overlay or "
                    "mod may be in the way (for example MSI Afterburner, ReShade or a recording tool's overlay); display=window under "
                    "[meters] always works.");
            }
        }
        Sleep(30);
    }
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

    // display=frame (off by default): the meters are drawn into the game's frames. Only then is anything of the frame hook
    // installed, starting with the creation watch, which must be there before the game makes its swap chain (so that a driver's
    // layer such as NVIDIA Smooth Motion's is seen as it is made).
    const bool inFrame = settings.meters.enabled && settings.meters.display == 2;
    if (inFrame) {
        if (g_testHost) {
            // Test host only: its stand-in for a driver's layer must be in DXGI's factory table before the watch, as a layer inside
            // DXGI's own code would be. The host says when (as in worker.cpp).
            wchar_t gate[128] = L"";
            const DWORD n = GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_CREATION_GATE", gate, 128);
            const HANDLE ready = n > 0 && n < 128 ? CreateEventW(nullptr, TRUE, FALSE, gate) : nullptr;
            if (ready) {
                WaitForSingleObject(ready, 10000);
                CloseHandle(ready);
            }
        }
        InstallCreationWatch();
    }

    // Poll four times a second, once a second after two minutes.
    WindowSearch search = {GetCurrentProcessId(), !g_testHost, nullptr};
    for (ULONGLONG waited = 0; !search.found;) {
        EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
        if (inFrame) {
            CreationWatchLogNew();
        }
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
    if (!inFrame) {
        Log("no music, no panel and no hook on the game's present call in this build; the meters have a window of their own");
        MetersStart(settings.meters, false);
        return 0;
    }

    // display=frame: the meters are drawn into the game's own frames (so screen sharing and recordings of the game see them),
    // through the frame hook of src/core and the meters' frame drawer (src/meters/frame).
    const bool drawerReady = MeterFrameStart(g_testHost);
    MetersStart(settings.meters, drawerReady);
    if (!drawerReady || !MetersRunning()) {
        Log("no hook on the game's present call is installed: the meters are not drawn in the game's frames this session");
        return 0;
    }
    Log("no music and no panel in this build; [meters] display=frame: the meters are drawn into the game's own frames, so a hook on the "
        "game's present call is installed (with the default display=window there is none)");
    PresentHookOptions options;
    options.acceptHiddenWindow = g_testHost;
    if (!InstallPresentHook(options)) {
        Log("the frame hook was not installed; the game runs unmodified and the meters are not shown");
        return 0;
    }
    CreationWatchLogNew();   // the frame hook's own helper swap chain, and any made meanwhile
    WatchFrames(settings.meters);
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
