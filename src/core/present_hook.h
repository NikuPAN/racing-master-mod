#pragma once

// Hooks IDXGISwapChain::Present / Present1 so the mod gets a callback once per frame.
//
// The hook replaces two entries in DXGI's swap chain function table (the same place overlays
// such as Steam, Discord and OBS attach to). No game code or game file is modified.
//
// That table is shared by every swap chain in the process, so the mod binds to one: the first
// that presents to a visible window of this process with a client area of at least 320x200.
// If that one stops presenting for two seconds (the game rebuilt its swap chain), the next
// qualifying one takes over.
//
// A fault inside the per-frame code releases everything held, writes one log line and switches
// the per-frame code off until the game restarts.

struct PresentHookOptions {
    // Test host only: its window is never shown, so a hidden window may qualify.
    bool acceptHiddenWindow = false;
    // Test host only: draw the detection marker the host tests read (never set in the game).
    bool testDrawMarker = false;
    // Test host only: fault deliberately at this frame (0 = never) to check the recovery path.
    unsigned testFaultAtFrame = 0;
};

// Returns false if the hook could not be installed; the reason is written to the log.
// Worker thread only. The options are read-only once the hook is in place.
bool InstallPresentHook(const PresentHookOptions& options);

struct PresentHookCounters {
    unsigned long long hookCalls;    // every Present/Present1 that reached the hook (any swap chain)
    unsigned long long gameFrames;   // frames of the swap chain the mod is bound to
    // Presents that arrived while another thread was inside the per-frame work and were passed
    // straight on without it (two threads presenting at once, e.g. NVIDIA Smooth Motion).
    unsigned long long concurrentSkips;
    // Presents of the game's swap chain from a thread other than the one the mod draws on, passed
    // straight on (a driver thread, e.g. NVIDIA Smooth Motion), and how often the frame work moved
    // to another thread after the one it was on showed no game frame for a second.
    unsigned long long otherThreadPresents;
    unsigned long long frameThreadMoves;
    // Presents that reached DXGI's table while the game's frames came through a layer (below):
    // the layer showing frames the panel is already in. Passed straight on.
    unsigned long long underLayerPresents;
};
PresentHookCounters PresentHookGetCounters();

// Another program's layer between the game and its frames (NVIDIA Smooth Motion's NvPresent64.dll
// hands the game an object of its own instead of a swap chain and presents the real one itself,
// with frames it made up in between, from its own thread). The game's presents then go through
// the layer's function table, on the game's render thread, before the layer has seen the frame.
// Attaching there puts the panel into the game's own frame, as the game's own interface is; while
// frames arrive that way, the layer's presents at DXGI's table are passed on untouched.
//
// Called by the creation watch (creation_watch.h) on the thread that made the swap chain, with the
// object the game is being handed, when its function table is not DXGI's own. Replaces Present
// (and Present1 when the object has it) in that table. True when the mod is attached to it.
struct IDXGISwapChain;
bool PresentHookAdoptLayer(IDXGISwapChain* layer, bool hasPresent1);

// Frame thread, inside the frame work: true when the frame at hand is the game's own (it came
// through a layer, on the game's render thread), false when it reached the mod at DXGI's table.
bool PresentHookFrameIsGames();

// NVIDIA Smooth Motion is on (smooth_motion.cpp): the frames follow a new presenting thread after 50 ms
// without frames from the old one instead of a second (present_hook.cpp, g_frameThread). Any thread.
void PresentHookQuickThreadMoves();

// [debug] draw_delay_us (settings.h): before the mod draws into a game frame, the frame thread waits this many microseconds (a busy
// wait on the performance counter: the frame thread must not sleep). 0 turns it off. Worker, before the hook is installed.
void PresentHookSetDrawDelay(unsigned microseconds);

struct PresentHookLayerState {
    bool attached;        // a layer's table carries the mod's hooks
    bool drawingThere;    // the game's frames come through it and the frame work runs there
    bool otherKindSeen;   // a second layer with a different table was made and left alone
    void* table;          // the layer's function table (for naming its module in the log)
};
PresentHookLayerState PresentHookGetLayerState();

// The swap chain the frame hook is bound to (no reference added; a number for the layer search, never called), or null before
// the first game frame.
IDXGISwapChain* PresentHookBoundSwapChain();

// Worker, only with the present probe on (present_probe.h): writes its block to mod.log.
void PresentHookProbeReport(unsigned seconds);

// True after a fault in the per-frame code; the mod then stays off for this session.
bool PresentHookSwitchedOff();

// The bound swap chain as the frame thread last saw it (sampled about once a second), for the
// worker's "game window" log line. known is false until the first game frame.
struct PresentHookWindowState {
    bool known;
    bool exclusiveFullscreen;
    void* window;      // the swap chain's output window (an HWND)
};
PresentHookWindowState PresentHookGetWindowState();
