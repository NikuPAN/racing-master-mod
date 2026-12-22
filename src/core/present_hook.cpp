#include "present_hook.h"

#include "dxgi_probe.h"
#include "frame.h"
#include "frame_list.h"
#include "log.h"
#include "d3d11_probe.h"
#include "present_probe.h"
#include "vtable_patch.h"

#include "../music/panel/overlay.h"

#include <windows.h>

#include <intrin.h>

#include <d3d11_1.h>
#include <dxgi1_2.h>

namespace {

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);

// Positions of Present and Present1 in the IDXGISwapChain1 function table.
constexpr int kSlotPresent = 8;
constexpr int kSlotPresent1 = 22;

// Written by the worker thread before the table entry is switched, read by the present thread.
void* volatile g_originalPresent = nullptr;
void* volatile g_originalPresent1 = nullptr;

// Set before the hook is installed, read-only afterwards.
void** g_patchedTable = nullptr;   // DXGI's swap chain function table (for the present probe's report)
bool g_acceptHiddenWindow = false;
bool g_testDrawMarker = false;   // test host only: draw the detection marker (never set in the game)
unsigned g_testFaultAtFrame = 0;

// Written by whichever thread presents, read by the worker thread.
volatile LONG64 g_hookCalls = 0;
volatile LONG64 g_frames = 0;
volatile LONG g_frameWorkOff = 0;   // 1 after a fault: the mod no longer touches frames

// The thread that does the per-frame work: the one that presents the game's swap chain. The mod
// draws on the game's immediate context, which is not thread-safe, so it may only draw on the
// thread that also renders with it. A driver feature such as NVIDIA Smooth Motion may present the
// same swap chain from its own thread while the game's render thread is busy recording the next
// frame; drawing there would change the game's pipeline state under it (run 45 showed exactly that
// before this rule). So the first thread that presents the bound swap chain owns the frame work;
// presents of that chain from any other thread go straight to the original Present, untouched,
// and are counted. The frames move to another thread only once the owner has shown none for
// kFrameThreadQuietMs (a game that moves its rendering to a new thread). Set with the binding.
//
// With NVIDIA Smooth Motion on (PresentHookQuickThreadMoves, from the Smooth Motion check) the
// presenting threads are NVIDIA's, and the drawing there already takes turns with the game under
// Direct3D's own lock, so following a new one quickly is as safe as drawing there at all. The
// owner's game run of 2026-12-05 showed NVIDIA moving its presents to another thread once: the
// whole gauge was gone for the second the hook waited. Then the wait is kFrameThreadQuickMs.
volatile LONG g_frameThread = 0;
constexpr ULONGLONG kFrameThreadQuietMs = 1000;
constexpr ULONGLONG kFrameThreadQuickMs = 50;
volatile LONG g_quickThreadMoves = 0;
volatile LONG64 g_otherThreadPresents = 0;
volatile LONG g_frameThreadMoves = 0;

// 1 while a thread is inside the per-frame work: the second line of defence behind g_frameThread
// (two threads could still meet there around a move). Everything below this hook (ImGui, the
// panel's globals, the context state swap) assumes one thread at a time. A present that finds the
// work taken passes straight on to the original Present and is counted; nothing ever waits here.
volatile LONG g_frameBusy = 0;
volatile LONG64 g_concurrentSkips = 0;

// The game's swap chain. Compared against the caller's pointer, never dereferenced, no reference
// held. Two swap chains can present from two threads, so both are volatile and written atomically.
IDXGISwapChain* volatile g_boundSwapChain = nullptr;
volatile ULONGLONG g_lastBoundFrameTick = 0;

// Another program's layer between the game and its frames (NVIDIA Smooth Motion: creation_watch.h).
// The game was handed the layer's object instead of a swap chain of DXGI's, so its own presents go
// through the layer's function table, on the game's render thread, before the layer has seen the
// frame; what reaches DXGI's table afterwards are the layer's presents of the real swap chain (the
// same frame again, and frames the layer made up), possibly from a thread of its own. The mod
// attaches to the layer's table too and does its frame work there: the panel is then part of the
// game's own frame, exactly like the game's own interface, and nothing is drawn on the layer's
// thread. While frames arrive that way, presents that reach DXGI's table are passed straight on.
// The table and the originals are written once, by the thread that made the swap chain, before
// the layer's entries are switched.
void** volatile g_layerTable = nullptr;
void* volatile g_originalLayerPresent = nullptr;
void* volatile g_originalLayerPresent1 = nullptr;
volatile LONG g_layerOtherKind = 0;        // a second layer with another table was seen and left alone
volatile LONG g_hookReady = 0;             // 1 once InstallPresentHook has finished: the layer's hook may work
volatile LONG g_boundViaLayer = 0;         // 1 while the bound swap chain is a layer's object
volatile ULONGLONG g_lastLayerFrameTick = 0;   // the last game frame that came through the layer
volatile LONG64 g_underLayerPresents = 0;  // presents at DXGI's table passed on because of the above
constexpr ULONGLONG kLayerQuietMs = 2000;

// True while the game's frames come through a layer. Before the first one, the time the hook
// became ready counts, so the layer's own presents do not get bound in the moment before it.
bool LayerAlive(ULONGLONG now) {
    return g_layerTable != nullptr && now - g_lastLayerFrameTick < kLayerQuietMs;
}

// Present thread of the bound swap chain only.
ULONGLONG g_firstFrameTick = 0;
ULONGLONG g_lastStateSample = 0;

// The bound swap chain's full-screen state and window, sampled about once a second on the frame
// thread and read by the worker: bit 0 = sampled, bit 1 = exclusive full screen.
volatile LONG g_chainState = 0;
HWND volatile g_chainWindow = nullptr;

DWORD g_faultCode = 0;
void* g_faultAddress = nullptr;
// Test host only: writing through this null pointer is the deliberate fault.
volatile int* volatile g_faultTarget = nullptr;

void LogFirstFrame(IDXGISwapChain* swapChain, FrameRefs& refs) {
    DXGI_SWAP_CHAIN_DESC desc = {};
    if (SUCCEEDED(swapChain->GetDesc(&desc))) {
        Log("first frame: %ux%u, format %u, buffers %u, swap effect %u, windowed %d, samples %u",
            desc.BufferDesc.Width, desc.BufferDesc.Height, static_cast<unsigned>(desc.BufferDesc.Format),
            desc.BufferCount, static_cast<unsigned>(desc.SwapEffect), desc.Windowed, desc.SampleDesc.Count);
    }
    if (SUCCEEDED(swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&refs.device)))) {
        Log("renderer: Direct3D 11, feature level 0x%x", static_cast<unsigned>(refs.device->GetFeatureLevel()));
    } else {
        Log("renderer: the swap chain is not Direct3D 11 (the panel cannot be drawn)");
    }
    ReleaseFrameRefs(refs);
}

// TEST HOST ONLY: a small white square with a dark centre in the top-left corner, drawn only when
// the test host asks for it (g_testDrawMarker, set from RACING_MASTER_MOD_TEST_MARKER). The real
// game never draws it: the loader has proven itself, so the product has no marker. The host tests
// read this square from the back buffer to confirm the hook attached and drew into the right chain,
// and the deliberate fault (g_testFaultAtFrame) is injected here, while a back-buffer reference is
// held, so the frame guard's cleanup is exercised. Uses ClearView, which touches no pipeline state.
void DrawTestMarker(IDXGISwapChain* swapChain, FrameRefs& refs, LONG64 frame) {
    HRESULT hr = swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&refs.device));
    if (SUCCEEDED(hr)) {
        refs.device->GetImmediateContext(&refs.context);
        hr = refs.context->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(&refs.context1));
    }
    if (SUCCEEDED(hr)) {
        hr = swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&refs.backBuffer));
    }
    if (SUCCEEDED(hr)) {
        hr = refs.device->CreateRenderTargetView(refs.backBuffer, nullptr, &refs.target);
    }
    if (g_testFaultAtFrame != 0 && frame == static_cast<LONG64>(g_testFaultAtFrame)) {
        *g_faultTarget = 1;   // fault while references are held
    }
    if (SUCCEEDED(hr)) {
        const FLOAT white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        const FLOAT dark[4] = {0.05f, 0.05f, 0.05f, 1.0f};
        const D3D11_RECT outer = {24, 24, 72, 72};
        const D3D11_RECT inner = {36, 36, 60, 60};
        refs.context1->ClearView(refs.target, white, &outer, 1);
        refs.context1->ClearView(refs.target, dark, &inner, 1);
    }
    ReleaseFrameRefs(refs);
}

// Nothing is logged here (the frame thread never writes to the log); the worker turns changes
// into one line.
void SampleChainState(IDXGISwapChain* swapChain) {
    DXGI_SWAP_CHAIN_DESC desc = {};
    if (FAILED(swapChain->GetDesc(&desc))) {
        return;
    }
    BOOL fullscreen = FALSE;
    if (FAILED(swapChain->GetFullscreenState(&fullscreen, nullptr))) {
        fullscreen = desc.Windowed ? FALSE : TRUE;
    }
    g_chainWindow = desc.OutputWindow;
    InterlockedExchange(&g_chainState, fullscreen ? 3 : 1);
}

// The three user32 functions below are delay-loaded. The worker thread calls each of them once
// before the hook is installed, so their first call never happens on the game's frame thread.
bool WindowQualifies(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId()) {
        return false;
    }
    RECT rect = {};
    if (!GetClientRect(window, &rect) || rect.right < 320 || rect.bottom < 200) {
        return false;
    }
    return g_acceptHiddenWindow || IsWindowVisible(window);
}

// True while another thread owns the frame work and has shown a game frame within the last
// kFrameThreadQuietMs. Read without the frame-work flag (a stale answer only delays a move by a
// present); IsGameSwapChain decides again under it.
bool AnotherThreadDraws(LONG me, ULONGLONG now) {
    const LONG owner = g_frameThread;
    const ULONGLONG quiet = g_quickThreadMoves ? kFrameThreadQuickMs : kFrameThreadQuietMs;
    return owner != 0 && owner != me && now - g_lastBoundFrameTick < quiet;
}

enum class ChainKind { Game, Other, OtherThread };

ChainKind IsGameSwapChain(IDXGISwapChain* swapChain, ULONGLONG now, bool viaLayer) {
    const LONG me = static_cast<LONG>(GetCurrentThreadId());
    IDXGISwapChain* bound = g_boundSwapChain;
    if (swapChain == bound) {
        if (g_frameThread != me) {
            if (AnotherThreadDraws(me, now)) {
                return ChainKind::OtherThread;
            }
            // The owner has been quiet for a second: the game's frames come from this thread now.
            InterlockedExchange(&g_frameThread, me);
            InterlockedIncrement(&g_frameThreadMoves);
        }
        g_lastBoundFrameTick = now;
        if (viaLayer) {
            g_lastLayerFrameTick = now;
        }
        return ChainKind::Game;
    }
    // A frame that comes through a layer is the game's own, so it takes over at once from a swap
    // chain bound at DXGI's table (the layer's presents of the same picture). Anything else waits
    // until the bound one has been quiet for two seconds.
    const bool layerTakesOver = viaLayer && bound && !g_boundViaLayer;
    if (bound && !layerTakesOver && now - g_lastBoundFrameTick < 2000) {
        return ChainKind::Other;
    }
    DXGI_SWAP_CHAIN_DESC desc = {};
    if (FAILED(swapChain->GetDesc(&desc)) || !WindowQualifies(desc.OutputWindow)) {
        return ChainKind::Other;
    }
    // First one, or the game rebuilt its swap chain; only one of two racing threads wins. The
    // thread that presents it owns the frame work from now on.
    if (InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(&g_boundSwapChain), swapChain, bound) !=
        bound) {
        return ChainKind::Other;
    }
    InterlockedExchange(&g_boundViaLayer, viaLayer ? 1 : 0);
    InterlockedExchange(&g_frameThread, me);
    g_lastBoundFrameTick = now;
    if (viaLayer) {
        g_lastLayerFrameTick = now;
    }
    if (bound && !layerTakesOver) {
        Log("the game presents through a new swap chain; following it");
    }
    return ChainKind::Game;
}

// [debug] draw_delay_us: the wait before drawing, in performance-counter ticks (0: none). Set by the worker before the hook exists.
LONGLONG g_drawDelayTicks = 0;

void DrawDelay() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    const LONGLONG until = t.QuadPart + g_drawDelayTicks;
    do {
        YieldProcessor();
        QueryPerformanceCounter(&t);
    } while (t.QuadPart < until);
}

// What the frame work did with the present it is handling (for the present probe). Written and
// read only by the thread that holds g_frameBusy.
ProbeOutcome g_frameOutcome = ProbeOutcome::OtherChain;

void OnFrame(IDXGISwapChain* swapChain, UINT flags, bool viaLayer, FrameRefs& refs) {
    const ULONGLONG now = GetTickCount64();
    g_frameOutcome = ProbeOutcome::OtherChain;
    const ChainKind kind = IsGameSwapChain(swapChain, now, viaLayer);
    if (kind != ChainKind::Game) {
        if (kind == ChainKind::OtherThread) {
            InterlockedIncrement64(&g_otherThreadPresents);
            g_frameOutcome = ProbeOutcome::OtherThread;
        }
        return;
    }
    g_frameOutcome = ProbeOutcome::GameFrame;
    if (g_probeOn) {
        UINT count = 0;
        if (SUCCEEDED(swapChain->GetLastPresentCount(&count))) {
            ProbeRecordPresentCount(count);
        }
    }
    const LONG64 frame = InterlockedIncrement64(&g_frames);
    if (frame == 1) {
        g_firstFrameTick = now;
        LogFirstFrame(swapChain, refs);
    }
    if (frame == 1 || now - g_lastStateSample >= 1000) {
        g_lastStateSample = now;
        SampleChainState(swapChain);
    }
    if (g_testDrawMarker) {
        DrawTestMarker(swapChain, refs, frame);   // test host only; never in the game
    }
    if (g_drawDelayTicks > 0) {
        DrawDelay();   // [debug] draw_delay_us (a test of the owner's; off by default)
    }
    // The music panel (does nothing when [panel] mode=off).
    if (PanelOnFrame(swapChain, flags, refs)) {
        g_frameOutcome = ProbeOutcome::Drawn;
    }
}

LONG FrameFaultFilter(EXCEPTION_POINTERS* info) {
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    // Not ours to swallow: the stack guard page would stay consumed, and debuggers need theirs.
    if (code == EXCEPTION_STACK_OVERFLOW || code == EXCEPTION_BREAKPOINT || code == EXCEPTION_SINGLE_STEP) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    g_faultCode = code;
    g_faultAddress = info->ExceptionRecord->ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}

// One log line: exception code, the module the faulting address belongs to, and the offset
// inside it (out\version.map or the PDB turns that into a source line).
void ReportFault() {
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH] = L"";
    char path8[MAX_PATH * 3] = "unknown module";
    unsigned long long offset = 0;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(g_faultAddress), &module) &&
        module) {
        offset = static_cast<unsigned long long>(static_cast<char*>(g_faultAddress) - reinterpret_cast<char*>(module));
        if (GetModuleFileNameW(module, path, MAX_PATH)) {
            LogUtf8(path, path8, sizeof(path8));
        }
    }
    Log("the mod's frame code failed (exception 0x%08lx at %s+0x%llx) and has switched itself off; the game "
        "continues without it until it is restarted",
        static_cast<unsigned long>(g_faultCode), path8, offset);
}

void GuardedOnFrame(IDXGISwapChain* swapChain, UINT flags, bool viaLayer) {
    if (g_frameWorkOff) {
        return;
    }
    FrameRefs refs = {};
    // Never let a fault in the mod take the game down - but say so, stop for good, and give back
    // every reference, or the game's next ResizeBuffers fails. Keep C++ objects with
    // destructors out of this function (the compiler refuses them next to __try).
    __try {
        OnFrame(swapChain, flags, viaLayer, refs);
    } __except (FrameFaultFilter(GetExceptionInformation())) {
        InterlockedExchange(&g_frameWorkOff, 1);
        // Order matters: the game's pipeline state goes back on the context first (if the fault
        // came while the panel's own state was swapped in), then every reference is released,
        // then the panel hands the mouse and keys back to the game.
        RestoreGameStateAfterFault(refs);
        __try {
            ReleaseFrameRefs(refs);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        PanelOnFault();
        ReportFault();
    }
}

// Counts the present and runs the per-frame work, unless the game's swap chain is presented from a
// thread that does not own the frame work (see g_frameThread), or another thread is inside it right
// now (see g_frameBusy): then this present is only counted and passed on. The first check comes
// before the flag, so a driver thread presenting at the same time never takes the flag away from
// the game's thread. The same goes for a present that reaches DXGI's table while the game's frames
// come through a layer (viaLayer false, LayerAlive): it is the layer showing a frame the panel is
// already in, often from the layer's own thread, and must neither be drawn on nor hold the flag
// when the game's next frame arrives. Returns what happened, for the present probe.
ProbeOutcome FrameWork(IDXGISwapChain* swapChain, UINT flags, bool viaLayer) {
    if (g_frameWorkOff || (flags & DXGI_PRESENT_TEST)) {
        return ProbeOutcome::Off;
    }
    InterlockedIncrement64(&g_hookCalls);
    const ULONGLONG now = GetTickCount64();
    if (!viaLayer && LayerAlive(now)) {
        InterlockedIncrement64(&g_underLayerPresents);
        return ProbeOutcome::UnderLayer;
    }
    if (swapChain == g_boundSwapChain && AnotherThreadDraws(static_cast<LONG>(GetCurrentThreadId()), now)) {
        InterlockedIncrement64(&g_otherThreadPresents);
        return ProbeOutcome::OtherThread;
    }
    if (InterlockedCompareExchange(&g_frameBusy, 1, 0) != 0) {
        InterlockedIncrement64(&g_concurrentSkips);
        return ProbeOutcome::Skipped;
    }
    GuardedOnFrame(swapChain, flags, viaLayer);   // returns normally after a fault too, so the flag is always given back
    const ProbeOutcome outcome = g_frameWorkOff ? ProbeOutcome::Off : g_frameOutcome;
    InterlockedExchange(&g_frameBusy, 0);
    return outcome;
}

// One of the two functions may call the other internally, and a layer's Present may call the real
// swap chain's on the same thread; the depth counter makes sure such a frame is handled once, by
// the outermost call. With the present probe on (and only then) the outermost call of each thread
// is recorded; off, the probe costs the one load of g_probeOn.
thread_local int t_presentDepth = 0;

// Calls on with the frame list on (frame_list.h): the time just before and just after the real Present, then the record.
template <typename Original>
HRESULT CallListed(FrameListEntry& listed, ProbeOutcome outcome, int entry, bool viaLayer, IDXGISwapChain* swapChain, UINT syncInterval,
                   UINT flags, Original& original) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    listed.call = t.QuadPart;
    const HRESULT result = original();
    QueryPerformanceCounter(&t);
    listed.back = t.QuadPart;
    listed.swapChain = swapChain;
    listed.thread = GetCurrentThreadId();
    listed.syncInterval = syncInterval;
    listed.flags = flags;
    listed.result = result;
    listed.entry = entry;
    listed.viaLayer = viaLayer ? 1 : 0;
    listed.outcome = static_cast<int>(outcome);
    FrameListRecord(listed);
    return result;
}

// What the four hooks below share. `entry` is 0 for Present and 1 for Present1 (the probe's
// count); `caller` is the hook's own return address.
template <typename Original>
HRESULT Presented(int entry, void* caller, bool viaLayer, IDXGISwapChain* swapChain, UINT syncInterval, UINT flags,
                  Original original) {
    if (t_presentDepth++ == 0) {
        // [debug] frame_list=1 (frame_list.h): every outermost present, with its times; off, one load.
        FrameListEntry listed;
        const bool list = g_frameListOn != 0;
        if (list) {
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            listed.enter = t.QuadPart;
        }
        if (g_probeOn) {
            const ProbeSlots slots = ProbeEnter(entry, caller, swapChain, syncInterval, flags);
            if (g_d3dProbeOn) D3dProbeNotePresent(0);
            const ProbeOutcome outcome = FrameWork(swapChain, flags, viaLayer);
            ProbeRecordOutcome(slots, outcome);
            if (g_d3dProbeOn) D3dProbeNotePresent(1);
            const HRESULT result = list ? CallListed(listed, outcome, entry, viaLayer, swapChain, syncInterval, flags, original) : original();
            ProbeLeave();
            --t_presentDepth;
            return result;
        }
        if (g_d3dProbeOn) D3dProbeNotePresent(0);   // the d3d11 probe (d3d11_probe.h); off, one load each
        const ProbeOutcome outcome = FrameWork(swapChain, flags, viaLayer);
        if (g_d3dProbeOn) D3dProbeNotePresent(1);
        if (list) {
            const HRESULT result = CallListed(listed, outcome, entry, viaLayer, swapChain, syncInterval, flags, original);
            if (g_d3dProbeOn) D3dProbeNotePresent(2);
            --t_presentDepth;
            return result;
        }
    }
    const HRESULT result = original();
    if (g_d3dProbeOn && t_presentDepth == 1) D3dProbeNotePresent(2);
    --t_presentDepth;
    return result;
}

HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
    // Read once: the worker published this before the table entry pointed here.
    const auto original = reinterpret_cast<PresentFn>(g_originalPresent);
    return Presented(0, _ReturnAddress(), false, swapChain, syncInterval, flags,
                     [=] { return original(swapChain, syncInterval, flags); });
}

HRESULT STDMETHODCALLTYPE HookedPresent1(IDXGISwapChain1* swapChain, UINT syncInterval, UINT flags,
                                         const DXGI_PRESENT_PARAMETERS* parameters) {
    const auto original = reinterpret_cast<Present1Fn>(g_originalPresent1);
    return Presented(1, _ReturnAddress(), false, swapChain, syncInterval, flags,
                     [=] { return original(swapChain, syncInterval, flags, parameters); });
}

// The same for a layer's own function table (g_layerTable): the game's presents, on the game's
// thread. Until the frame hook is ready (the panel's start-up work is done) they only pass on.
HRESULT STDMETHODCALLTYPE HookedLayerPresent(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
    const auto original = reinterpret_cast<PresentFn>(g_originalLayerPresent);
    if (!g_hookReady) {
        return original(swapChain, syncInterval, flags);
    }
    return Presented(0, _ReturnAddress(), true, swapChain, syncInterval, flags,
                     [=] { return original(swapChain, syncInterval, flags); });
}

HRESULT STDMETHODCALLTYPE HookedLayerPresent1(IDXGISwapChain1* swapChain, UINT syncInterval, UINT flags,
                                              const DXGI_PRESENT_PARAMETERS* parameters) {
    const auto original = reinterpret_cast<Present1Fn>(g_originalLayerPresent1);
    if (!g_hookReady) {
        return original(swapChain, syncInterval, flags, parameters);
    }
    return Presented(1, _ReturnAddress(), true, swapChain, syncInterval, flags,
                     [=] { return original(swapChain, syncInterval, flags, parameters); });
}

}  // namespace

void ReleaseFrameRefs(FrameRefs& refs) {
    // First, so nothing below can keep the game waiting on it. Only held here after a fault
    // between the panel's two swaps; the game's state is back on the context by now.
    if (refs.lock) {
        refs.lock->Leave();
        refs.lock->Release();
    }
    if (refs.gameState) refs.gameState->Release();
    if (refs.target) refs.target->Release();
    if (refs.backBuffer) refs.backBuffer->Release();
    if (refs.context1) refs.context1->Release();
    if (refs.context) refs.context->Release();
    if (refs.device) refs.device->Release();
    refs = FrameRefs{};
}

void RestoreGameStateAfterFault(FrameRefs& refs) {
    if (!refs.gameState || !refs.context || !refs.context1) {
        return;
    }
    __try {
        refs.context->ClearState();   // the panel's state lets go of the back buffer
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __try {
        refs.context1->SwapDeviceContextState(refs.gameState, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool InstallPresentHook(const PresentHookOptions& options) {
    g_acceptHiddenWindow = options.acceptHiddenWindow;
    g_testDrawMarker = options.testDrawMarker;
    g_testFaultAtFrame = options.testFaultAtFrame;

    bool hasPresent1 = false;
    void** table = FindSwapChainTable(&hasPresent1);
    if (!table) {
        return false;
    }
    if (table == g_layerTable) {
        // The helper swap chain was answered with a layer's object too, whose table already carries
        // the mod's hooks: DXGI's own table stays unknown, and the layer's hooks do all the work.
        Log("hook: the helper swap chain came back as another program's layer; the mod stays attached to the layer "
            "alone");
    } else {
        g_patchedTable = table;
        if (!PatchSlot(table, kSlotPresent, reinterpret_cast<void*>(&HookedPresent), &g_originalPresent)) {
            Log("hook: could not attach to Present (error %lu)", GetLastError());
            return false;
        }
        if (hasPresent1) {
            if (!PatchSlot(table, kSlotPresent1, reinterpret_cast<void*>(&HookedPresent1), &g_originalPresent1)) {
                Log("hook: attached to Present but not Present1 (error %lu)", GetLastError());
            }
        }
        Log("hook: attached to the frame presentation function%s", hasPresent1 ? "s (Present and Present1)" : "");
    }
    // From here on the layer's hooks do the frame work (the panel's start-up work is done). The
    // layer counts as alive from this moment, so its own presents are not bound before the game's
    // first frame comes through it.
    g_lastLayerFrameTick = GetTickCount64();
    InterlockedExchange(&g_hookReady, 1);
    return true;
}

bool PresentHookAdoptLayer(IDXGISwapChain* layer, bool hasPresent1) {
    void** const table = *reinterpret_cast<void***>(layer);
    void** const known = g_layerTable;
    if (known) {
        if (known != table) {
            InterlockedExchange(&g_layerOtherKind, 1);   // one kind of layer at a time
            return false;
        }
        return true;   // another object of the layer already attached to
    }
    if (table == g_patchedTable) {
        return false;   // DXGI's own table: nothing to adopt
    }
    if (!PatchSlot(table, kSlotPresent, reinterpret_cast<void*>(&HookedLayerPresent), &g_originalLayerPresent)) {
        return false;
    }
    if (hasPresent1) {
        PatchSlot(table, kSlotPresent1, reinterpret_cast<void*>(&HookedLayerPresent1), &g_originalLayerPresent1);
    }
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(&g_layerTable), table);
    return true;
}

void PresentHookSetDrawDelay(unsigned microseconds) {
    LARGE_INTEGER frequency = {};
    QueryPerformanceFrequency(&frequency);
    g_drawDelayTicks = static_cast<LONGLONG>(microseconds) * frequency.QuadPart / 1000000;
}

void PresentHookQuickThreadMoves() {
    InterlockedExchange(&g_quickThreadMoves, 1);
}

bool PresentHookFrameIsGames() {
    return g_boundViaLayer != 0;
}

IDXGISwapChain* PresentHookBoundSwapChain() {
    return g_boundSwapChain;
}

PresentHookLayerState PresentHookGetLayerState() {
    PresentHookLayerState state = {};
    state.table = g_layerTable;
    state.attached = state.table != nullptr;
    state.drawingThere = state.attached && g_boundViaLayer != 0;
    state.otherKindSeen = g_layerOtherKind != 0;
    return state;
}

PresentHookCounters PresentHookGetCounters() {
    PresentHookCounters counters;
    counters.hookCalls = static_cast<unsigned long long>(g_hookCalls);
    counters.gameFrames = static_cast<unsigned long long>(g_frames);
    counters.concurrentSkips = static_cast<unsigned long long>(g_concurrentSkips);
    counters.otherThreadPresents = static_cast<unsigned long long>(g_otherThreadPresents);
    counters.frameThreadMoves = static_cast<unsigned long long>(g_frameThreadMoves);
    counters.underLayerPresents = static_cast<unsigned long long>(g_underLayerPresents);
    return counters;
}

void PresentHookProbeReport(unsigned seconds) {
    ProbeReport(g_originalPresent, g_originalPresent1, g_patchedTable, g_layerTable,
                static_cast<unsigned long long>(g_frames), seconds);
}

bool PresentHookSwitchedOff() {
    return g_frameWorkOff != 0;
}

PresentHookWindowState PresentHookGetWindowState() {
    const LONG packed = InterlockedCompareExchange(&g_chainState, 0, 0);
    PresentHookWindowState state = {};
    state.known = (packed & 1) != 0;
    state.exclusiveFullscreen = (packed & 2) != 0;
    state.window = g_chainWindow;
    return state;
}
