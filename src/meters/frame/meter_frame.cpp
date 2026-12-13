#include "meter_frame.h"

#include "../skin_draw.h"

#include "imgui_errors.h"
#include "overlay.h"   // src/music/panel/overlay.h: the frame seam the core calls; this file is its meters-only implementation

#include "../../core/frame.h"
#include "../../core/frame_draw.h"
#include "../../core/log.h"
#include "../../core/present_hook.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"

#include <windows.h>

#include <d3d11_4.h>
#include <delayimp.h>
#include <dxgi.h>

#include <atomic>

namespace {

// Set by the worker before the hook exists; read-only afterwards.
bool g_started = false;
bool g_testHost = false;

// Frame thread only.
enum class InitState { NotYet, Ready, Unavailable };
InitState g_init = InitState::NotYet;
ImGuiContext* g_imguiContext = nullptr;   // set as the thread's current one at every frame (it is per thread, imconfig_mod.h)
LARGE_INTEGER g_frequency = {};
LARGE_INTEGER g_lastFrameTime = {};
unsigned g_consecutiveFailures = 0;
UINT g_failedWidth = 0, g_failedHeight = 0;
bool g_failureLogged = false;
bool g_formatLogged = false;
bool g_turnsLogged = false;
bool g_noLockLogged = false;

std::atomic<bool> g_dead{false};           // a fault or an ImGui assertion: never call ImGui again
std::atomic<bool> g_smoothMotion{false};   // NVIDIA Smooth Motion seen by the worker
std::atomic<HWND> g_window{nullptr};       // the swap chain's output window
std::atomic<unsigned long long> g_drawn{0}, g_nothingToShow{0}, g_notDrawn{0};   // MeterFrameGetCounts

// The meters (OverlayClient). Added by the worker before the frame hook exists, read by the frame thread after it: no lock.
constexpr int kMaxClients = 4;
OverlayClient g_clients[kMaxClients] = {};
int g_clientCount = 0;

void ClientsDeviceChanged(ID3D11Device* device) {
    for (int i = 0; i < g_clientCount; ++i) {
        if (g_clients[i].deviceChanged) g_clients[i].deviceChanged(device);
    }
}

bool ClientsWantFrame(ULONGLONG now) {
    for (int i = 0; i < g_clientCount; ++i) {
        if (g_clients[i].wantsFrame && g_clients[i].wantsFrame(now)) return true;
    }
    return false;
}

void ClientsDraw(float width, float height) {
    for (int i = 0; i < g_clientCount; ++i) {
        if (g_clients[i].draw) g_clients[i].draw(width, height);
    }
}

bool CreateDeviceObjects(ID3D11Device* device) {
    HRESULT hr = S_OK;
    switch (frame_draw::CreateDeviceObjects(device, &hr)) {
        case frame_draw::DeviceResult::Ok:
            return true;
        case frame_draw::DeviceResult::BackendFailed:
        case frame_draw::DeviceResult::ShadersFailed:
            Log("meters: the drawing in the game's frames did not start (the drawing backend or its shaders), so the meters are not shown");
            return false;
        case frame_draw::DeviceResult::NoStateSwitching:
            Log("meters: Direct3D 11.1 state switching is not available (error 0x%08lx), so the meters are not drawn in the game's frames",
                static_cast<unsigned long>(hr));
            return false;
    }
    return false;
}

// Test host only: the host's panel-mode scripts wait for test-layout.txt with an "open" line before they start (the panel writes
// it in the full build). There is no panel here, so the file says only that drawing is ready. Never in the game.
void WriteTestReady() {
    wchar_t path[MAX_PATH];
    if (lstrlenW(LogDirectory()) > MAX_PATH - 24) return;
    lstrcpyW(path, LogDirectory());
    lstrcatW(path, L"\\test-layout.txt");
    const HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    static const char kText[] = "open 0\ndrawn 0\nenabled 0\n";
    DWORD written = 0;
    WriteFile(file, kText, sizeof(kText) - 1, &written, nullptr);
    CloseHandle(file);
}

bool InitOnFrameThread(IDXGISwapChain* swapChain, FrameRefs& refs) {
    DXGI_SWAP_CHAIN_DESC desc = {};
    if (FAILED(swapChain->GetDesc(&desc))) {
        return false;
    }
    if (FAILED(swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&refs.device)))) {
        Log("meters: the game does not draw with Direct3D 11, so the meters are not drawn in its frames");
        return false;
    }
    g_window.store(desc.OutputWindow, std::memory_order_release);

    IMGUI_CHECKVERSION();
    g_imguiContext = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;   // nothing is written into the game folder
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.BackendPlatformName = "racing-master-mod-meters-frame";
    InstallImGuiErrorPolicy(g_testHost);
    io.Fonts->AddFontDefaultVector();   // the skins draw pictures only, but ImGui wants a font
    if (!CreateDeviceObjects(refs.device)) {
        ImGui::DestroyContext();
        g_imguiContext = nullptr;
        return false;
    }
    ClientsDeviceChanged(refs.device);
    QueryPerformanceFrequency(&g_frequency);
    QueryPerformanceCounter(&g_lastFrameTime);
    Log("meters: ready to draw in the game's frames on thread %lu; back buffer %ux%u", GetCurrentThreadId(), desc.BufferDesc.Width,
        desc.BufferDesc.Height);
    if (g_testHost) {
        WriteTestReady();
    }
    return true;
}

void LogFrameFailure(const char* step, HRESULT hr, UINT width, UINT height) {
    ++g_consecutiveFailures;
    g_failedWidth = width;
    g_failedHeight = height;
    if (!g_failureLogged) {
        g_failureLogged = true;
        Log("meters: could not draw in the game's frame (%s, error 0x%08lx); the game is unaffected and the meters try again", step,
            static_cast<unsigned long>(hr));
    }
}

bool TakeTurnsWithGame(FrameRefs& refs) {
    bool wasOn = false;
    if (frame_draw::TakeTurnsWithGame(refs, &wasOn) == frame_draw::TurnStep::NoLock) {
        if (!g_noLockLogged) {
            g_noLockLogged = true;
            Log("meters: NVIDIA Smooth Motion is on, but Direct3D offers no lock to share the game's drawing, so the meters are not drawn; "
                "turn Smooth Motion off for this game, or use [meters] display=window");
        }
        return false;
    }
    if (!g_turnsLogged) {
        g_turnsLogged = true;
        Log("meters: NVIDIA Smooth Motion is on, so the meters take turns with the game while they draw (Direct3D's own lock %s)%s",
            wasOn ? "was already on" : "was off and is now on",
            frame_draw::SignalsAfterDraw() ? "; a fence of the mod's own is signalled after each drawing" : "");
    }
    return true;
}

// The same steps as the panel's frame (overlay.cpp), without the panel: the device, the back buffer and its target, an ImGui
// frame holding only the meters, then the swapped-state render. Returns true when something was drawn.
bool DrawFrame(IDXGISwapChain* swapChain, FrameRefs& refs) {
    HRESULT hr = S_OK;
    switch (frame_draw::AcquireDevice(swapChain, refs, &hr)) {
        case frame_draw::DeviceStep::NoDevice:
            LogFrameFailure("device", hr, 0, 0);
            return false;
        case frame_draw::DeviceStep::Removed:
            return false;   // the game is recreating its device; do not touch the context
        case frame_draw::DeviceStep::Changed:
            Log("meters: the game changed its Direct3D device; the meters follow it");
            ClientsDeviceChanged(nullptr);   // what was made on the old device goes first
            frame_draw::ReleaseDeviceObjects();
            if (!CreateDeviceObjects(refs.device)) {
                g_init = InitState::Unavailable;
                return false;
            }
            ClientsDeviceChanged(refs.device);
            break;
        case frame_draw::DeviceStep::Ok:
            break;
    }
    D3D11_TEXTURE2D_DESC desc = {};
    if (!frame_draw::AcquireBackBuffer(swapChain, refs, &desc, &hr)) {
        LogFrameFailure("back buffer", hr, 0, 0);
        return false;
    }
    // After many failures in a row, wait for something to change (size or device) before trying again.
    if (g_consecutiveFailures >= 120 && desc.Width == g_failedWidth && desc.Height == g_failedHeight) {
        return false;
    }
    switch (frame_draw::AcquireTarget(refs, desc, &hr)) {
        case frame_draw::TargetStep::Hdr:
            if (!g_formatLogged) {
                g_formatLogged = true;
                Log("meters: the game outputs HDR colour (format %u); the meters are not drawn in its frames in this mode",
                    static_cast<unsigned>(desc.Format));
            }
            return false;
        case frame_draw::TargetStep::NoTarget:
            LogFrameFailure("render target", hr, desc.Width, desc.Height);
            return false;
        case frame_draw::TargetStep::NoContext:
            LogFrameFailure("context", hr, desc.Width, desc.Height);
            return false;
        case frame_draw::TargetStep::Ok:
            break;
    }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(desc.Width), static_cast<float>(desc.Height));
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const float delta = static_cast<float>(static_cast<double>(now.QuadPart - g_lastFrameTime.QuadPart) / static_cast<double>(g_frequency.QuadPart));
    g_lastFrameTime = now;
    io.DeltaTime = delta < 0.001f ? 0.001f : (delta > 0.1f ? 0.1f : delta);
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    ClientsDraw(io.DisplaySize.x, io.DisplaySize.y);
    ImGui::Render();

    // Taking turns is for drawing on the driver's thread. A frame that came through the driver's layer is the game's own, on the
    // game's render thread: nothing else draws with this context now.
    if (g_smoothMotion.load(std::memory_order_relaxed) && !PresentHookFrameIsGames() && !TakeTurnsWithGame(refs)) {
        return false;
    }
    frame_draw::RenderSwapped(refs, false);
    g_consecutiveFailures = 0;
    g_failureLogged = false;
    return true;
}

void ResolveDelayLoaded(const char* const* names, int count, const char* what) {
    for (int i = 0; i < count; ++i) {
        if (SUCCEEDED(__HrLoadAllImportsForDll(names[i]))) {
            return;
        }
    }
    Log("meters: could not prepare %s in advance; it is prepared on first use instead", what);
}

}  // namespace

bool MeterFrameStart(bool testHost) {
    g_testHost = testHost;
    // Loaded by full path so the System32 copy is the one used and a missing file becomes a log line, not a delay-load fault on
    // the frame thread.
    wchar_t compiler[MAX_PATH];
    const UINT length = GetSystemDirectoryW(compiler, MAX_PATH);
    bool loaded = false;
    if (length > 0 && length < MAX_PATH - 24) {
        lstrcatW(compiler, L"\\d3dcompiler_47.dll");
        loaded = LoadLibraryExW(compiler, nullptr, 0) != nullptr;
    }
    if (!loaded) {
        Log("meters: d3dcompiler_47.dll could not be loaded from the Windows folder (error %lu), so the meters cannot be drawn in the "
            "game's frames; [meters] display=window draws them in a window of their own", GetLastError());
        return false;
    }
    static const char* const kCompilerNames[] = {"d3dcompiler_47.dll", "D3DCOMPILER_47.dll"};
    ResolveDelayLoaded(kCompilerNames, 2, "the shader compiler");
    static const char* const kUser32Names[] = {"USER32.dll", "user32.dll"};
    ResolveDelayLoaded(kUser32Names, 2, "the window functions");
    g_started = true;
    return true;
}

bool PanelOnFrame(IDXGISwapChain* swapChain, UINT presentFlags, FrameRefs& refs) {
    if (!g_started || g_dead.load(std::memory_order_relaxed)) {
        return false;
    }
    if (g_imguiContext) ImGui::SetCurrentContext(g_imguiContext);
    if (g_init == InitState::NotYet) {
        // Start-up waits for an ordinary frame (not a re-shown one), so its few milliseconds never land in a race.
        if (presentFlags & DXGI_PRESENT_DO_NOT_SEQUENCE) {
            return false;
        }
        const bool ok = InitOnFrameThread(swapChain, refs);
        ReleaseFrameRefs(refs);
        g_init = ok ? InitState::Ready : InitState::Unavailable;
        if (!ok) {
            return false;
        }
    }
    if (g_init != InitState::Ready) {
        return false;
    }
    if (!ClientsWantFrame(GetTickCount64())) {
        g_nothingToShow.fetch_add(1, std::memory_order_relaxed);
        return false;   // no reading (menus, loading screens): no ImGui frame, no cost
    }
    const bool drawn = DrawFrame(swapChain, refs);
    (drawn ? g_drawn : g_notDrawn).fetch_add(1, std::memory_order_relaxed);
    ReleaseFrameRefs(refs);
    if (ImGuiAssertTripped()) {
        PanelOnFault();   // after the frame completed, so the state swap above finished normally
    }
    return drawn;
}

void PanelOnFault() {
    g_dead.store(true, std::memory_order_relaxed);
}

void PanelSmoothMotionSeen() {
    g_smoothMotion.store(true, std::memory_order_relaxed);
}

HWND PanelGameWindow() {
    return g_window.load(std::memory_order_acquire);
}

bool PanelSwitchedOff() {
    return g_dead.load(std::memory_order_relaxed);
}

MeterFrameCounts MeterFrameGetCounts() {
    MeterFrameCounts c;
    c.drawn = g_drawn.load(std::memory_order_relaxed);
    c.nothingToShow = g_nothingToShow.load(std::memory_order_relaxed);
    c.notDrawn = g_notDrawn.load(std::memory_order_relaxed);
    c.busyReads = meters::DrawBusyReads();
    return c;
}

bool OverlayAddClient(const OverlayClient& client) {
    if (g_clientCount >= kMaxClients) {
        return false;
    }
    g_clients[g_clientCount] = client;
    ++g_clientCount;   // after the entry is in: a reader that sees the new count sees the entry
    return true;
}
