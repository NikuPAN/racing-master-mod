// Developer test host. Stands in for the game so the loader can be checked without it.
//
// It imports version.dll (so the stand-in next to this exe is loaded the way the game loads it),
// renders with Direct3D 11 to a window that is never shown, and reports what it found. The mod
// only wakes up when RACING_MASTER_MOD_TEST_HOST=1 is set and this file is named testhost.exe.
//
// Usage: testhost.exe <mode> <output folder> [seconds]
//   game    The game's swap chain layout (2558x1360, R10G10B10A2_UNORM, 2 buffers, FLIP_DISCARD),
//           presented from a worker thread like the engine does. Runs checks T1-T7 and exits 0 if
//           every one passed. T7 (fault recovery) runs only when RACING_MASTER_MOD_TEST_FAULT=<frame>
//           is set; [seconds] is how long to wait for the hook to attach.
//   legacy  The old layout (640x360, B8G8R8A8_UNORM, 1 buffer, SEQUENTIAL): marker check only (T8).
//   quick   Game layout; presents for [seconds] and prints whether the marker appeared. Exits 0 if
//           forwarding works and the stand-in is in use; the caller decides what the marker means.
//   panel   Game layout; the music panel. testhost.exe panel <output folder> <seconds> <script> [name]
//           (scripts and checks: see "music panel runs" below). Screenshots go to <output folder>\screens.
//   media   testhost.exe media <output folder> <seconds> <scenario>. No rendering. Publishes the
//           silent fake player (fake_player.h) and waits up to [seconds] for the mod's media test
//           script (RACING_MASTER_MOD_TEST_MEDIA_SCRIPT) to log "music apps test: finished", then
//           prints what the fake player received. Scenarios: basic, ignore-pause, no-repeat,
//           vanish, late (the player appears 2 s after start), guard, lifecycle. The mod's test
//           script decides what is sent; the scenario decides how the fake player behaves.
//           Exits 0 if the script finished. The fake player's app id comes from
//           RACING_MASTER_MOD_TEST_FAKE_PLAYER_ID (new for every run; see fake_player.h).
//
// Reading a flip-model frame back: the hook draws into buffer 0 before the real Present runs.
// A normal Present then rotates the buffers, so the host clears buffer 0 and presents it with
// DXGI_PRESENT_DO_NOT_SEQUENCE: the hook still draws, DXGI does not rotate, and buffer 0 can be
// copied to a staging texture. At least one ordinary Present must come first on a flip-model chain.

#include <windows.h>

#include <d3d11.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wincodec.h>

#include "fake_layer.h"
#include "meters/test_skin.h"
#include "meters/fake_game.h"
#include "meters/demo_source.h"
#include "music/fake_player.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <functional>
#include <map>
#include <string>
#include <vector>

#pragma comment(lib, "version.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace {

struct Layout {
    UINT width;
    UINT height;
    DXGI_FORMAT format;
    UINT buffers;
    DXGI_SWAP_EFFECT effect;
};

const Layout kGameLayout = {2558, 1360, DXGI_FORMAT_R10G10B10A2_UNORM, 2, DXGI_SWAP_EFFECT_FLIP_DISCARD};
const Layout kLegacyLayout = {640, 360, DXGI_FORMAT_B8G8R8A8_UNORM, 1, DXGI_SWAP_EFFECT_SEQUENTIAL};

const FLOAT kClearColour[4] = {0.10f, 0.20f, 0.45f, 1.0f};
const FLOAT kPanelClearColour[4] = {0.45f, 0.45f, 0.45f, 1.0f};   // mid-grey behind the panel screenshots
const FLOAT* g_clearColour = kClearColour;

bool g_allPassed = true;

void Check(const char* name, bool ok) {
    printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok) g_allPassed = false;
}

// Paths may contain Chinese characters, which printf's %ls cannot write; print them as UTF-8.
const char* Utf8(const wchar_t* text, char* buffer, int size) {
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, buffer, size, nullptr, nullptr) <= 0) buffer[0] = '\0';
    return buffer;
}

// ---- version.dll checks -------------------------------------------------------------------------

bool CheckForwarding() {
    wchar_t kernel[MAX_PATH];
    GetSystemDirectoryW(kernel, MAX_PATH);
    lstrcatW(kernel, L"\\kernel32.dll");

    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(kernel, &handle);
    if (size == 0) {
        printf("forwarding: FAIL (GetFileVersionInfoSizeW returned 0, error %lu)\n", GetLastError());
        return false;
    }
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT infoLen = 0;
    if (!GetFileVersionInfoW(kernel, 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &infoLen) || !info) {
        printf("forwarding: FAIL (could not read kernel32 version)\n");
        return false;
    }
    printf("forwarding: OK (kernel32.dll is %u.%u.%u.%u)\n", HIWORD(info->dwFileVersionMS),
           LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    return true;
}

// The version.dll in use must be the one next to this exe, not the Windows one.
bool CheckStandInInUse() {
    wchar_t loaded[MAX_PATH] = L"";
    GetModuleFileNameW(GetModuleHandleW(L"version.dll"), loaded, MAX_PATH);
    wchar_t expected[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, expected, MAX_PATH);
    wchar_t* slash = wcsrchr(expected, L'\\');
    if (slash) lstrcpyW(slash + 1, L"version.dll");
    const bool ok = lstrcmpiW(loaded, expected) == 0;
    char loaded8[MAX_PATH * 3];
    printf("stand-in in use: %s (%s)\n", ok ? "yes" : "no", Utf8(loaded, loaded8, sizeof(loaded8)));
    return ok;
}

// ---- Direct3D helpers -----------------------------------------------------------------------------

struct Host {
    HWND window = nullptr;
    HWND secondWindow = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGIFactory* factory = nullptr;
    IDXGISwapChain* chain = nullptr;
    ID3D11Texture2D* backBuffer = nullptr;
    ID3D11RenderTargetView* view = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    unsigned presented = 0;   // presents on the main chain that the mod also counts (TEST excluded)
};

bool CreateDeviceAndFactory(Host& host) {
    const D3D_FEATURE_LEVEL wanted = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &wanted, 1, D3D11_SDK_VERSION,
                                   &host.device, nullptr, &host.context);
    if (FAILED(hr)) {
        printf("could not create the Direct3D 11 device (0x%08lx)\n", static_cast<unsigned long>(hr));
        return false;
    }
    IDXGIDevice* dxgiDevice = nullptr;
    IDXGIAdapter* adapter = nullptr;
    hr = host.device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice));
    if (SUCCEEDED(hr)) hr = dxgiDevice->GetAdapter(&adapter);
    if (SUCCEEDED(hr)) hr = adapter->GetParent(__uuidof(IDXGIFactory), reinterpret_cast<void**>(&host.factory));
    if (adapter) adapter->Release();
    if (dxgiDevice) dxgiDevice->Release();
    if (FAILED(hr)) {
        printf("could not reach the DXGI factory (0x%08lx)\n", static_cast<unsigned long>(hr));
        return false;
    }
    return true;
}

IDXGISwapChain* CreateChain(Host& host, HWND window, const Layout& layout) {
    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferCount = layout.buffers;
    desc.BufferDesc.Width = layout.width;
    desc.BufferDesc.Height = layout.height;
    desc.BufferDesc.Format = layout.format;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = window;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = layout.effect;
    IDXGISwapChain* chain = nullptr;
    const HRESULT hr = host.factory->CreateSwapChain(host.device, &desc, &chain);
    if (FAILED(hr)) {
        printf("could not create the swap chain (0x%08lx)\n", static_cast<unsigned long>(hr));
        return nullptr;
    }
    return chain;
}

bool AcquireBackBuffer(Host& host) {
    HRESULT hr = host.chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&host.backBuffer));
    if (SUCCEEDED(hr)) hr = host.device->CreateRenderTargetView(host.backBuffer, nullptr, &host.view);
    return SUCCEEDED(hr);
}

void ReleaseBackBuffer(Host& host) {
    if (host.view) host.view->Release();
    if (host.backBuffer) host.backBuffer->Release();
    host.view = nullptr;
    host.backBuffer = nullptr;
}

void Clear(Host& host) {
    host.context->ClearRenderTargetView(host.view, g_clearColour);
}

HRESULT Present(Host& host, UINT flags) {
    if (!(flags & DXGI_PRESENT_TEST)) ++host.presented;
    return host.chain->Present(0, flags);
}

struct Rgb {
    float r, g, b;
};

// Reads one pixel of a texture through a staging copy, as a 0..1 colour whatever the format.
bool ReadPixel(Host& host, ID3D11Texture2D* texture, UINT x, UINT y, Rgb* out) {
    D3D11_TEXTURE2D_DESC desc = {};
    texture->GetDesc(&desc);
    const DXGI_FORMAT format = desc.Format;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    if (FAILED(host.device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    host.context->CopyResource(staging, texture);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    bool ok = false;
    if (SUCCEEDED(host.context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        const BYTE* p = static_cast<const BYTE*>(mapped.pData) + y * mapped.RowPitch + x * 4;
        UINT32 v = 0;
        memcpy(&v, p, 4);
        if (format == DXGI_FORMAT_R10G10B10A2_UNORM) {
            *out = {(v & 1023) / 1023.0f, ((v >> 10) & 1023) / 1023.0f, ((v >> 20) & 1023) / 1023.0f};
        } else if (format == DXGI_FORMAT_B8G8R8A8_UNORM) {
            *out = {p[2] / 255.0f, p[1] / 255.0f, p[0] / 255.0f};
        } else {
            *out = {p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f};
        }
        host.context->Unmap(staging, 0);
        ok = true;
    }
    staging->Release();
    return ok;
}

// 1 = the marker is in buffer 0 of the chain, 0 = it is not, -1 = could not read.
// Marker = white edge at (28,28), dark centre at (48,48), untouched clear colour at (200,200).
int MarkerState(Host& host, IDXGISwapChain* chain, bool print) {
    ID3D11Texture2D* buffer = nullptr;
    if (FAILED(chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer)))) return -1;
    Rgb edge = {}, centre = {}, outside = {};
    const bool ok = ReadPixel(host, buffer, 28, 28, &edge) && ReadPixel(host, buffer, 48, 48, &centre) &&
                    ReadPixel(host, buffer, 200, 200, &outside);
    buffer->Release();
    if (!ok) return -1;
    if (print) {
        printf("  pixel on marker edge (28,28): %.2f %.2f %.2f; centre (48,48): %.2f %.2f %.2f; outside (200,200): "
               "%.2f %.2f %.2f\n",
               edge.r, edge.g, edge.b, centre.r, centre.g, centre.b, outside.r, outside.g, outside.b);
    }
    const bool marker = edge.r > 0.94f && edge.g > 0.94f && edge.b > 0.94f && centre.r < 0.15f && centre.g < 0.15f &&
                        centre.b < 0.15f && outside.b > 0.35f && outside.r < 0.25f;
    return marker ? 1 : 0;
}

// The read-back recipe for the main chain: one ordinary present, then a cleared buffer 0
// presented without sequencing, then the pixel read.
int MarkerAfterPresent(Host& host, bool print) {
    Clear(host);
    Present(host, 0);
    Clear(host);
    Present(host, DXGI_PRESENT_DO_NOT_SEQUENCE);
    return MarkerState(host, host.chain, print);
}

// Writes buffer 0 of the main chain as an 8-bit BMP so a failing run can be looked at.
void SaveFrame(Host& host, const char* path) {
    D3D11_TEXTURE2D_DESC desc = {};
    host.backBuffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    if (FAILED(host.device->CreateTexture2D(&desc, nullptr, &staging))) return;
    host.context->CopyResource(staging, host.backBuffer);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (SUCCEEDED(host.context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        FILE* out = nullptr;
        if (fopen_s(&out, path, "wb") == 0 && out) {
            BITMAPFILEHEADER file = {};
            BITMAPINFOHEADER info = {};
            info.biSize = sizeof(info);
            info.biWidth = static_cast<LONG>(desc.Width);
            info.biHeight = -static_cast<LONG>(desc.Height);
            info.biPlanes = 1;
            info.biBitCount = 32;
            file.bfType = 0x4D42;
            file.bfOffBits = sizeof(file) + sizeof(info);
            file.bfSize = file.bfOffBits + desc.Width * desc.Height * 4;
            fwrite(&file, sizeof(file), 1, out);
            fwrite(&info, sizeof(info), 1, out);
            std::vector<BYTE> row(desc.Width * 4);
            for (UINT y = 0; y < desc.Height; ++y) {
                const BYTE* src = static_cast<const BYTE*>(mapped.pData) + y * mapped.RowPitch;
                for (UINT x = 0; x < desc.Width; ++x) {
                    UINT32 v = 0;
                    memcpy(&v, src + x * 4, 4);
                    BYTE* dst = row.data() + x * 4;
                    if (desc.Format == DXGI_FORMAT_R10G10B10A2_UNORM) {
                        dst[0] = static_cast<BYTE>(((v >> 20) & 1023) >> 2);
                        dst[1] = static_cast<BYTE>(((v >> 10) & 1023) >> 2);
                        dst[2] = static_cast<BYTE>((v & 1023) >> 2);
                        dst[3] = 255;
                    } else {
                        memcpy(dst, src + x * 4, 4);
                    }
                }
                fwrite(row.data(), 4, desc.Width, out);
            }
            fclose(out);
        }
        host.context->Unmap(staging, 0);
    }
    staging->Release();
}

bool WaitForMarker(Host& host, int seconds) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000;
    while (GetTickCount64() < end) {
        if (MarkerAfterPresent(host, false) == 1) return true;
        Sleep(4);
    }
    return false;
}

// ---- the runs -------------------------------------------------------------------------------------

struct RenderJob {
    Host* host;
    const char* mode;
    const char* outputFolder;
    int seconds;
    const char* script;   // panel mode
    const char* name;     // panel mode
    volatile LONG done;
};

void RunGameChecks(Host& host, const char* outputFolder, int seconds) {
    host.chain = CreateChain(host, host.window, kGameLayout);
    if (!host.chain || !AcquireBackBuffer(host)) {
        g_allPassed = false;
        return;
    }
    host.format = kGameLayout.format;

    // T1: the hook attaches while this thread presents, and the marker lands in the frame.
    const bool hooked = WaitForMarker(host, seconds);
    MarkerState(host, host.chain, true);
    Check("T1 marker on the game layout (2558x1360 R10G10B10A2 x2 FLIP_DISCARD, worker thread)", hooked);
    if (outputFolder) {
        char bmp[MAX_PATH];
        snprintf(bmp, sizeof(bmp), "%s\\game-frame.bmp", outputFolder);
        SaveFrame(host, bmp);
    }
    if (!hooked) {
        ReleaseBackBuffer(host);
        return;   // nothing below can pass without the hook
    }

    // T2: Present1 is hooked as well.
    IDXGISwapChain1* chain1 = nullptr;
    if (SUCCEEDED(host.chain->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&chain1)))) {
        DXGI_PRESENT_PARAMETERS parameters = {};
        Clear(host);
        chain1->Present1(0, 0, &parameters);
        ++host.presented;
        Clear(host);
        chain1->Present1(0, DXGI_PRESENT_DO_NOT_SEQUENCE, &parameters);
        ++host.presented;
        Check("T2 marker drawn through Present1", MarkerState(host, host.chain, false) == 1);
        chain1->Release();
    } else {
        Check("T2 marker drawn through Present1 (IDXGISwapChain1 not available)", false);
    }

    // T3: a Present with DXGI_PRESENT_TEST is not a frame; nothing is drawn.
    Clear(host);
    Present(host, DXGI_PRESENT_TEST);
    Check("T3 nothing drawn on Present(DXGI_PRESENT_TEST)", MarkerState(host, host.chain, false) == 0);

    // T4: the game can resize while the mod is active, without any Flush; the marker comes back.
    const UINT sizes[3][2] = {{1920, 1080}, {1280, 720}, {2558, 1360}};
    for (int round = 0; round < 3; ++round) {
        Clear(host);
        Present(host, 0);
        ReleaseBackBuffer(host);
        const HRESULT hr = host.chain->ResizeBuffers(kGameLayout.buffers, sizes[round][0], sizes[round][1],
                                                     DXGI_FORMAT_UNKNOWN, 0);
        char name[96];
        snprintf(name, sizeof(name), "T4 ResizeBuffers to %ux%u with the mod active (0x%08lx)", sizes[round][0],
                 sizes[round][1], static_cast<unsigned long>(hr));
        const bool resized = SUCCEEDED(hr) && AcquireBackBuffer(host);
        Check(name, resized && MarkerAfterPresent(host, false) == 1);
        if (!resized) {
            return;
        }
    }

    // T5: a second swap chain in the same process (its window would qualify) is left alone.
    IDXGISwapChain* second = CreateChain(host, host.secondWindow, kGameLayout);
    if (second) {
        ID3D11Texture2D* secondBuffer = nullptr;
        ID3D11RenderTargetView* secondView = nullptr;
        second->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&secondBuffer));
        host.device->CreateRenderTargetView(secondBuffer, nullptr, &secondView);
        for (int i = 0; i < 5; ++i) {
            Clear(host);
            Present(host, 0);
            host.context->ClearRenderTargetView(secondView, kClearColour);
            second->Present(0, 0);
        }
        host.context->ClearRenderTargetView(secondView, kClearColour);
        second->Present(0, DXGI_PRESENT_DO_NOT_SEQUENCE);
        Check("T5 second swap chain in the process is not drawn on", MarkerState(host, second, false) == 0);
        Check("T5 main swap chain keeps the marker", MarkerAfterPresent(host, false) == 1);
        secondView->Release();
        secondBuffer->Release();
        second->Release();
    } else {
        Check("T5 second swap chain could be created", false);
    }

    // T6: the function table is read-only again after the hook.
    MEMORY_BASIC_INFORMATION memory = {};
    VirtualQuery(*reinterpret_cast<void**>(host.chain), &memory, sizeof(memory));
    printf("  swap chain table page protection: 0x%lx\n", memory.Protect);
    Check("T6 swap chain table is PAGE_READONLY after hooking", memory.Protect == PAGE_READONLY);

    // T7: the mod was told to fault at a frame while it holds references. It must log, release,
    // switch itself off and leave this process alive and able to resize.
    char faultText[16] = "";
    if (GetEnvironmentVariableA("RACING_MASTER_MOD_TEST_FAULT", faultText, sizeof(faultText)) > 0) {
        const unsigned faultFrame = static_cast<unsigned>(atoi(faultText));
        const ULONGLONG end = GetTickCount64() + 15000;
        bool markerGone = false;
        while (GetTickCount64() < end) {
            for (int i = 0; i < 20; ++i) {
                Clear(host);
                Present(host, 0);
            }
            if (host.presented > faultFrame && MarkerAfterPresent(host, false) == 0) {
                markerGone = true;
                break;
            }
        }
        printf("  presented %u frames; fault was scheduled for frame %u\n", host.presented, faultFrame);
        Check("T7 after the injected fault the process is alive and the marker is gone", markerGone);
        ReleaseBackBuffer(host);
        const HRESULT hr = host.chain->ResizeBuffers(kGameLayout.buffers, 1920, 1080, DXGI_FORMAT_UNKNOWN, 0);
        printf("  ResizeBuffers after the fault: 0x%08lx\n", static_cast<unsigned long>(hr));
        Check("T7 ResizeBuffers succeeds after the fault (no reference leaked)", SUCCEEDED(hr));
        if (SUCCEEDED(hr)) AcquireBackBuffer(host);
    }

    ReleaseBackBuffer(host);
}

void RunLegacyCheck(Host& host, int seconds) {
    host.chain = CreateChain(host, host.window, kLegacyLayout);
    if (!host.chain || !AcquireBackBuffer(host)) {
        g_allPassed = false;
        return;
    }
    host.format = kLegacyLayout.format;
    // SEQUENTIAL with one buffer keeps the contents after Present, so buffer 0 can be read directly.
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000;
    bool found = false;
    while (GetTickCount64() < end && !found) {
        Clear(host);
        Present(host, 0);
        found = MarkerState(host, host.chain, false) == 1;
        Sleep(4);
    }
    MarkerState(host, host.chain, true);
    Check("T8 marker on the old layout (640x360 B8G8R8A8 x1 SEQUENTIAL)", found);
    ReleaseBackBuffer(host);
}

void RunQuick(Host& host, int seconds) {
    host.chain = CreateChain(host, host.window, kGameLayout);
    if (!host.chain || !AcquireBackBuffer(host)) {
        g_allPassed = false;
        return;
    }
    host.format = kGameLayout.format;
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000;
    bool found = false;
    while (GetTickCount64() < end) {
        if (MarkerAfterPresent(host, false) == 1) found = true;
        Sleep(8);
    }
    printf("presented %u frames\n", host.presented);
    printf("marker: %s\n", found ? "found" : "not found");
    ReleaseBackBuffer(host);
}

// ---- music panel runs -------------------------------------------------------------------------------
//
// testhost.exe panel <output folder> <seconds> <script> [name]
//   shots   <prefix>  bar, list, settings row and "Other app" screenshots (PNG) with pixel checks
//   shot1   <name>    one screenshot of the state the environment sets up
//   resize            ResizeBuffers to four sizes with the panel and list open
//   fault             a fault inside the panel code (RACING_MASTER_MOD_TEST_PANEL_FAULT)
//   input             clicks, pass-through, hotkeys, Insert, ClearInputMouse after a gap, text field
//
// Every message is posted to this program's own hidden window with PostMessageW: it goes through
// the mod's window procedure exactly as the game's messages would. Nothing leaves the process and
// nothing is shown. The mod reports its state and widget centres in test-layout.txt.
//
// Before every Present the host binds a set of "game" pipeline state and checks afterwards that
// all of it is still bound (the panel draws inside its own swapped state).

std::atomic<int> g_gotKeyDown[256];
std::atomic<int> g_gotKeyUp[256];
std::atomic<int> g_gotLDown{0}, g_gotLUp{0}, g_gotMove{0}, g_gotWheel{0}, g_gotChar{0}, g_gotActivateApp{0};
std::atomic<unsigned> g_gotSync{0};
std::atomic<int> g_gotCloseRequest{0};
// While set, "the game" refuses to close: it swallows WM_CLOSE and SC_CLOSE, as a game that asks
// "are you sure?" first does (and as Unreal does with SC_CLOSE, which it turns into its own close).
std::atomic<bool> g_refuseClose{false};
constexpr UINT kSyncMessage = WM_APP + 7;

// The host window's own procedure: what "the game" receives after the mod's window procedure.
LRESULT CALLBACK HostWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_CLOSE || (message == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_CLOSE)) {
        ++g_gotCloseRequest;
        if (g_refuseClose.load()) return 0;
    }
    switch (message) {
        case WM_KEYDOWN: case WM_SYSKEYDOWN: if (wParam < 256) ++g_gotKeyDown[wParam]; break;
        case WM_KEYUP: case WM_SYSKEYUP: if (wParam < 256) ++g_gotKeyUp[wParam]; break;
        case WM_CHAR: ++g_gotChar; break;
        case WM_LBUTTONDOWN: ++g_gotLDown; break;
        case WM_LBUTTONUP: ++g_gotLUp; break;
        case WM_MOUSEMOVE: ++g_gotMove; break;
        case WM_MOUSEWHEEL: ++g_gotWheel; break;
        case WM_ACTIVATEAPP: ++g_gotActivateApp; break;
        case kSyncMessage: g_gotSync.store(static_cast<unsigned>(wParam)); return 0;
        default: break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

struct GameState {
    ID3D11RasterizerState* rasterizer = nullptr;
    ID3D11BlendState* blend = nullptr;
    ID3D11DepthStencilState* depthStencil = nullptr;
    ID3D11ComputeShader* compute = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11Buffer* constants = nullptr;
    ID3D11Texture2D* sceneTexture = nullptr;
    ID3D11RenderTargetView* sceneTarget = nullptr;
};

GameState g_game;
int g_stateChecks = 0;
int g_stateFailures = 0;
unsigned g_syncSequence = 0;
const FLOAT kBlendFactor[4] = {0.1f, 0.2f, 0.3f, 0.4f};
const D3D11_VIEWPORT kViewport = {3.0f, 5.0f, 17.0f, 19.0f, 0.25f, 0.75f};
const D3D11_RECT kScissor = {1, 2, 33, 44};

bool CreateGameState(Host& host) {
    D3D11_RASTERIZER_DESC rasterizer = {};
    rasterizer.FillMode = D3D11_FILL_WIREFRAME;
    rasterizer.CullMode = D3D11_CULL_FRONT;
    D3D11_BLEND_DESC blend = {};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_MAX;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_MAX;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
    D3D11_DEPTH_STENCIL_DESC depth = {};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_GREATER;
    depth.StencilEnable = TRUE;
    depth.StencilReadMask = 0x0f;
    depth.StencilWriteMask = 0xff;
    depth.FrontFace.StencilFunc = D3D11_COMPARISON_EQUAL;
    depth.FrontFace.StencilPassOp = depth.FrontFace.StencilFailOp = depth.FrontFace.StencilDepthFailOp =
        D3D11_STENCIL_OP_KEEP;
    depth.BackFace = depth.FrontFace;
    D3D11_SAMPLER_DESC sampler = {};
    sampler.Filter = D3D11_FILTER_ANISOTROPIC;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
    sampler.MaxAnisotropy = 8;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_BUFFER_DESC buffer = {};
    buffer.ByteWidth = 64;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_TEXTURE2D_DESC texture = {};
    texture.Width = texture.Height = 64;
    texture.MipLevels = texture.ArraySize = 1;
    texture.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    texture.SampleDesc.Count = 1;
    texture.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    static const char kCompute[] = "[numthreads(1,1,1)] void main() {}";
    ID3DBlob* blob = nullptr;
    HRESULT hr = D3DCompile(kCompute, sizeof(kCompute) - 1, nullptr, nullptr, nullptr, "main", "cs_5_0", 0, 0, &blob,
                            nullptr);
    if (SUCCEEDED(hr)) {
        hr = host.device->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &g_game.compute);
    }
    if (blob) blob->Release();
    if (SUCCEEDED(hr)) hr = host.device->CreateRasterizerState(&rasterizer, &g_game.rasterizer);
    if (SUCCEEDED(hr)) hr = host.device->CreateBlendState(&blend, &g_game.blend);
    if (SUCCEEDED(hr)) hr = host.device->CreateDepthStencilState(&depth, &g_game.depthStencil);
    if (SUCCEEDED(hr)) hr = host.device->CreateSamplerState(&sampler, &g_game.sampler);
    if (SUCCEEDED(hr)) hr = host.device->CreateBuffer(&buffer, nullptr, &g_game.constants);
    if (SUCCEEDED(hr)) hr = host.device->CreateTexture2D(&texture, nullptr, &g_game.sceneTexture);
    if (SUCCEEDED(hr)) hr = host.device->CreateRenderTargetView(g_game.sceneTexture, nullptr, &g_game.sceneTarget);
    return SUCCEEDED(hr);
}

void SetGameState(ID3D11DeviceContext* context) {
    context->OMSetRenderTargets(1, &g_game.sceneTarget, nullptr);
    context->RSSetState(g_game.rasterizer);
    context->RSSetViewports(1, &kViewport);
    context->RSSetScissorRects(1, &kScissor);
    context->OMSetBlendState(g_game.blend, kBlendFactor, 0x0000ffff);
    context->OMSetDepthStencilState(g_game.depthStencil, 7);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST_ADJ);
    context->CSSetShader(g_game.compute, nullptr, 0);
    context->PSSetSamplers(0, 1, &g_game.sampler);
    context->PSSetSamplers(2, 1, &g_game.sampler);
    context->VSSetConstantBuffers(0, 1, &g_game.constants);
    context->VSSetConstantBuffers(1, 1, &g_game.constants);
}

// The 14 pieces of state SetGameState bound, read back after Present.
bool GameStateIntact(ID3D11DeviceContext* context) {
    bool ok = true;
    ID3D11RenderTargetView* target = nullptr;
    ID3D11DepthStencilView* depthView = nullptr;
    context->OMGetRenderTargets(1, &target, &depthView);
    ok = ok && target == g_game.sceneTarget && depthView == nullptr;
    if (target) target->Release();
    if (depthView) depthView->Release();
    ID3D11RasterizerState* rasterizer = nullptr;
    context->RSGetState(&rasterizer);
    ok = ok && rasterizer == g_game.rasterizer;
    if (rasterizer) rasterizer->Release();
    UINT count = 1;
    D3D11_VIEWPORT viewport = {};
    context->RSGetViewports(&count, &viewport);
    ok = ok && count == 1 && memcmp(&viewport, &kViewport, sizeof(viewport)) == 0;
    count = 1;
    D3D11_RECT scissor = {};
    context->RSGetScissorRects(&count, &scissor);
    ok = ok && count == 1 && memcmp(&scissor, &kScissor, sizeof(scissor)) == 0;
    ID3D11BlendState* blend = nullptr;
    FLOAT factor[4] = {};
    UINT mask = 0;
    context->OMGetBlendState(&blend, factor, &mask);
    ok = ok && blend == g_game.blend && memcmp(factor, kBlendFactor, sizeof(factor)) == 0 && mask == 0x0000ffff;
    if (blend) blend->Release();
    ID3D11DepthStencilState* depth = nullptr;
    UINT stencilRef = 0;
    context->OMGetDepthStencilState(&depth, &stencilRef);
    ok = ok && depth == g_game.depthStencil && stencilRef == 7;
    if (depth) depth->Release();
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    context->IAGetPrimitiveTopology(&topology);
    ok = ok && topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
    ID3D11ComputeShader* compute = nullptr;
    context->CSGetShader(&compute, nullptr, nullptr);
    ok = ok && compute == g_game.compute;
    if (compute) compute->Release();
    ID3D11SamplerState* samplers[3] = {};
    context->PSGetSamplers(0, 3, samplers);
    ok = ok && samplers[0] == g_game.sampler && samplers[1] == nullptr && samplers[2] == g_game.sampler;
    for (ID3D11SamplerState* s : samplers) if (s) s->Release();
    ID3D11Buffer* buffers[2] = {};
    context->VSGetConstantBuffers(0, 2, buffers);
    ok = ok && buffers[0] == g_game.constants && buffers[1] == g_game.constants;
    for (ID3D11Buffer* b : buffers) if (b) b->Release();
    ID3D11VertexShader* vertex = nullptr;
    context->VSGetShader(&vertex, nullptr, nullptr);
    ok = ok && vertex == nullptr;
    if (vertex) vertex->Release();
    ID3D11PixelShader* pixel = nullptr;
    context->PSGetShader(&pixel, nullptr, nullptr);
    ok = ok && pixel == nullptr;
    if (pixel) pixel->Release();
    ID3D11InputLayout* layout = nullptr;
    context->IAGetInputLayout(&layout);
    ok = ok && layout == nullptr;
    if (layout) layout->Release();
    ID3D11ShaderResourceView* views[4] = {};
    context->PSGetShaderResources(0, 4, views);
    ok = ok && !views[0] && !views[1] && !views[2] && !views[3];
    for (ID3D11ShaderResourceView* v : views) if (v) v->Release();
    return ok;
}

// One "game frame" on the main chain: clear, bind the game's state, present, check the state.
HRESULT PanelFrame(Host& host, UINT flags) {
    Clear(host);
    SetGameState(host.context);
    const HRESULT hr = Present(host, flags);
    ++g_stateChecks;
    if (!GameStateIntact(host.context)) {
        ++g_stateFailures;
    }
    return hr;
}

void Pump(Host& host, int frames) {
    for (int i = 0; i < frames; ++i) {
        PanelFrame(host, 0);
        Sleep(2);
    }
}

// Waits until the window thread has handled every message posted before this call, presenting
// frames meanwhile (or not, to let the panel's heartbeat lapse), then lets the panel run a few
// frames so it has taken the queued input in.
bool Sync(Host& host, bool present = true) {
    const unsigned sequence = ++g_syncSequence;
    PostMessageW(host.window, kSyncMessage, sequence, 0);
    const ULONGLONG end = GetTickCount64() + 3000;
    while (g_gotSync.load() != sequence && GetTickCount64() < end) {
        if (present) PanelFrame(host, 0);
        Sleep(2);
    }
    if (present) Pump(host, 6);
    return g_gotSync.load() == sequence;
}

struct LayoutFile {
    std::map<std::string, std::string> values;
    std::map<std::string, POINT> items;
    std::vector<RECT> windows;   // back-buffer pixels
    std::vector<RECT> hits;      // client coordinates
    // "fit <name> <text> <box>": texts in fixed-width boxes (the times), back-buffer pixels.
    std::map<std::string, std::pair<double, double>> fits;
    // "at <name> <x> <y>": widget centres in back-buffer pixels, a tenth of a pixel.
    std::map<std::string, std::pair<double, double>> at;
    RECT bar = {};               // the panel's own window (back-buffer pixels), when drawn
    bool hasBar = false;
    int displayWidth = 0, displayHeight = 0;   // the back buffer, when drawn
    bool ok = false;
    int Int(const char* key, int fallback = -999) const {
        auto it = values.find(key);
        return it == values.end() ? fallback : atoi(it->second.c_str());
    }
    std::string Text(const char* key) const {
        auto it = values.find(key);
        return it == values.end() ? std::string() : it->second;
    }
    bool Has(const char* item) const { return items.count(item) != 0; }
};

std::wstring ModFolder() {
    wchar_t base[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    return std::wstring(base) + L"\\RacingMasterMod";
}

std::string ReadWholeFile(const std::wstring& path) {
    std::string text;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return text;
    char buffer[16384];
    DWORD read = 0;
    while (ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read > 0) text.append(buffer, read);
    CloseHandle(file);
    return text;
}

LayoutFile ReadLayout() {
    LayoutFile layout;
    const std::string text = ReadWholeFile(ModFolder() + L"\\test-layout.txt");
    if (text.empty()) return layout;
    layout.ok = true;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string key = line.substr(0, space);
        const std::string rest = line.substr(space + 1);
        if (key == "item") {
            char name[64] = "";
            int x = 0, y = 0;
            if (sscanf_s(rest.c_str(), "%63s %d %d", name, static_cast<unsigned>(sizeof(name)), &x, &y) == 3) {
                layout.items[name] = POINT{x, y};
            }
        } else if (key == "window" || key == "bar" || key == "hit") {
            int x = 0, y = 0, w = 0, h = 0;
            if (sscanf_s(rest.c_str(), "%d %d %d %d", &x, &y, &w, &h) == 4) {
                (key == "hit" ? layout.hits : layout.windows).push_back(RECT{x, y, x + w, y + h});
                if (key == "bar") {
                    layout.bar = RECT{x, y, x + w, y + h};
                    layout.hasBar = true;
                }
            }
        } else if (key == "fit" || key == "at") {
            char name[64] = "";
            double a = 0.0, b = 0.0;
            if (sscanf_s(rest.c_str(), "%63s %lf %lf", name, static_cast<unsigned>(sizeof(name)), &a, &b) == 3) {
                (key == "fit" ? layout.fits : layout.at)[name] = std::make_pair(a, b);
            }
        } else if (key == "display") {
            sscanf_s(rest.c_str(), "%d %d", &layout.displayWidth, &layout.displayHeight);
        } else {
            layout.values[key] = rest;
        }
    }
    return layout;
}

// Presents frames until the layout file satisfies `condition` or the time runs out.
template <typename Condition>
bool WaitLayout(Host& host, Condition condition, int milliseconds = 4000) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(milliseconds);
    for (;;) {
        const LayoutFile layout = ReadLayout();
        if (layout.ok && condition(layout)) return true;
        if (GetTickCount64() >= end) return false;
        PanelFrame(host, 0);
        Sleep(3);
    }
}

Host* g_panelHost = nullptr;   // panel mode: the host Item() presents frames on

// A widget's centre (client coordinates) once it holds still. At the bottom of the screen the
// panel grows upward, and ImGui sizes an auto-sized window one frame late, so for one frame after
// the list or the settings row changes size every widget sits lower than where it will be drawn
// from then on; a click aimed from that frame misses (it once missed "Settings" right after Add
// files made the list one row longer). So the position must be the same on two frames in a row.
POINT Item(const char* name) {
    POINT last = {-1, -1};
    bool have = false;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const LayoutFile layout = ReadLayout();
        auto it = layout.items.find(name);
        if (it != layout.items.end()) {
            if (have && it->second.x == last.x && it->second.y == last.y) return last;
            last = it->second;
            have = true;
        }
        if (!g_panelHost) break;
        PanelFrame(*g_panelHost, 0);
        Sleep(3);
    }
    if (!have) {
        printf("  (no widget named %s in the layout file)\n", name);
    }
    return last;
}

void PostKey(Host& host, UINT vk, bool down, bool repeat = false) {
    LPARAM l = 1 | (static_cast<LPARAM>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) << 16);
    if (repeat) l |= 1LL << 30;
    if (!down) l |= (1LL << 30) | (1LL << 31);
    // F10 is the menu key: Windows sends it as a system key, so the test does too.
    const bool system = vk == VK_F10;
    PostMessageW(host.window, down ? (system ? WM_SYSKEYDOWN : WM_KEYDOWN) : (system ? WM_SYSKEYUP : WM_KEYUP), vk, l);
}

void Key(Host& host, UINT vk) {
    PostKey(host, vk, true);
    PostKey(host, vk, false);
    Sync(host);
}

void Move(Host& host, POINT p) {
    PostMessageW(host.window, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
}

// While the panel is open, waits until it has published its clickable rectangles: on its first
// drawn frame ImGui keeps auto-sized windows hidden, so nothing is clickable yet (correctly: nothing
// is on screen either), and a click posted then goes to the game.
void Click(Host& host, POINT p) {
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") != 1 || !l.hits.empty(); }, 1000);
    Move(host, p);
    PostMessageW(host.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
    PostMessageW(host.window, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
    Sync(host);
}

void Wheel(Host& host, POINT client, int steps) {
    POINT screen = client;
    ClientToScreen(host.window, &screen);
    PostMessageW(host.window, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA * steps), MAKELPARAM(screen.x, screen.y));
    Sync(host);
}

// A point in the client area that no panel window covers.
POINT OutsidePanel() {
    return POINT{120, 700};
}

// ---- screenshots ----

std::wstring g_screensFolder;

bool SavePng(const std::vector<uint32_t>& bgra, UINT width, UINT height, const std::wstring& path) {
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory),
                                  reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(hr)) hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = frame->SetSize(width, height);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr)) {
        hr = frame->WritePixels(height, width * 4, static_cast<UINT>(bgra.size() * 4),
                                reinterpret_cast<BYTE*>(const_cast<uint32_t*>(bgra.data())));
    }
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return SUCCEEDED(hr);
}

struct ShotResult {
    bool saved = false;
    long long stray = 0;          // pixels outside every panel window that are not the clear colour
    double changedInside = 0.0;   // share of pixels inside the panel windows that differ from it
    long long bright = 0;         // near-white pixels inside (text)
    size_t windows = 0;
    UINT width = 0, height = 0;
    bool markerOk = false;        // only with a marker rectangle: white frame and dark centre found
};

// Where the loader draws its "mod is alive" square (present_hook.cpp): white 24..72, dark 36..60.
const RECT kMarkerArea = {22, 22, 74, 74};

// The host's read-back rule for a flip-model chain: one ordinary Present, then a cleared buffer 0
// presented without sequencing (the mod draws into it, DXGI does not rotate), then a copy of
// buffer 0. The layout file written by that last frame says where the panel's windows are.
// `marker`: the loader's square is expected there too; its pixels are not counted as stray, and
// markerOk says whether it was found.
ShotResult Shoot(Host& host, const char* name, const RECT* marker = nullptr) {
    ShotResult result;
    PanelFrame(host, 0);
    PanelFrame(host, DXGI_PRESENT_DO_NOT_SEQUENCE);
    const LayoutFile layout = ReadLayout();
    result.windows = layout.windows.size();
    ID3D11Texture2D* buffer = nullptr;
    if (FAILED(host.chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer)))) return result;
    D3D11_TEXTURE2D_DESC desc = {};
    buffer->GetDesc(&desc);
    const DXGI_FORMAT format = desc.Format;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    std::vector<uint32_t> raw;
    if (SUCCEEDED(host.device->CreateTexture2D(&desc, nullptr, &staging))) {
        host.context->CopyResource(staging, buffer);
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(host.context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
            raw.resize(static_cast<size_t>(desc.Width) * desc.Height);
            for (UINT y = 0; y < desc.Height; ++y) {
                memcpy(raw.data() + static_cast<size_t>(y) * desc.Width,
                       static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, desc.Width * 4);
            }
            host.context->Unmap(staging, 0);
        }
        staging->Release();
    }
    buffer->Release();
    if (raw.empty()) return result;
    result.width = desc.Width;
    result.height = desc.Height;
    const bool r10 = format == DXGI_FORMAT_R10G10B10A2_UNORM;
    auto channels = [&](uint32_t v, int* r, int* g, int* b) {
        if (r10) {
            *r = static_cast<int>(((v & 1023) * 255 + 511) / 1023);
            *g = static_cast<int>((((v >> 10) & 1023) * 255 + 511) / 1023);
            *b = static_cast<int>((((v >> 20) & 1023) * 255 + 511) / 1023);
        } else {
            *b = static_cast<int>(v & 255);
            *g = static_cast<int>((v >> 8) & 255);
            *r = static_cast<int>((v >> 16) & 255);
        }
    };
    // The clear colour, read where no panel window is: the panel can sit at any of six places, so
    // the first of a few points that none of its windows covers (2 px margin).
    const POINT candidates[5] = {{1, static_cast<LONG>(desc.Height / 2)}, {static_cast<LONG>(desc.Width) - 2, static_cast<LONG>(desc.Height / 2)},
                                 {static_cast<LONG>(desc.Width / 2), static_cast<LONG>(desc.Height / 2)},
                                 {1, static_cast<LONG>(desc.Height) - 2}, {static_cast<LONG>(desc.Width) - 2, 1}};
    POINT sample = candidates[0];
    for (const POINT& p : candidates) {
        bool covered = false;
        for (const RECT& w : layout.windows) {
            covered = covered || (p.x >= w.left - 2 && p.x < w.right + 2 && p.y >= w.top - 2 && p.y < w.bottom + 2);
        }
        if (!covered) {
            sample = p;
            break;
        }
    }
    const uint32_t clearValue = raw[static_cast<size_t>(sample.y) * desc.Width + static_cast<size_t>(sample.x)];
    long long inside = 0, changed = 0;
    std::vector<uint32_t> bgra(raw.size());
    for (UINT y = 0; y < desc.Height; ++y) {
        for (UINT x = 0; x < desc.Width; ++x) {
            const uint32_t v = raw[static_cast<size_t>(y) * desc.Width + x];
            int r, g, b;
            channels(v, &r, &g, &b);
            bgra[static_cast<size_t>(y) * desc.Width + x] =
                0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
            bool inWindow = false;
            for (const RECT& w : layout.windows) {
                if (static_cast<LONG>(x) >= w.left - 2 && static_cast<LONG>(x) < w.right + 2 &&
                    static_cast<LONG>(y) >= w.top - 2 && static_cast<LONG>(y) < w.bottom + 2) {
                    inWindow = true;
                    break;
                }
            }
            const bool inMarker = marker && static_cast<LONG>(x) >= marker->left && static_cast<LONG>(x) < marker->right &&
                                  static_cast<LONG>(y) >= marker->top && static_cast<LONG>(y) < marker->bottom;
            if (inWindow) {
                ++inside;
                if (v != clearValue) ++changed;
                if (r > 200 && g > 200 && b > 200) ++result.bright;
            } else if (v != clearValue && !inMarker) {
                ++result.stray;
            }
        }
    }
    if (marker) {
        int r, g, b, dr, dg, db;
        channels(raw[static_cast<size_t>(30) * desc.Width + 30], &r, &g, &b);
        channels(raw[static_cast<size_t>(48) * desc.Width + 48], &dr, &dg, &db);
        result.markerOk = r > 240 && g > 240 && b > 240 && dr < 30 && dg < 30 && db < 30;
    }
    result.changedInside = inside ? static_cast<double>(changed) / static_cast<double>(inside) : 0.0;
    const std::wstring path = g_screensFolder + L"\\" + std::wstring(name, name + strlen(name)) + L".png";
    result.saved = SavePng(bgra, desc.Width, desc.Height, path);
    int cr, cg, cb;
    channels(clearValue, &cr, &cg, &cb);
    printf("  shot %s: %ux%u, %zu panel window(s), %.1f%% of panel pixels drawn, %lld text pixels, %lld stray pixels "
           "outside the panel, clear colour %d %d %d, %s\n",
           name, desc.Width, desc.Height, result.windows, result.changedInside * 100.0, result.bright, result.stray, cr,
           cg, cb, result.saved ? "saved" : "NOT SAVED");
    return result;
}

void CheckShot(const char* label, const ShotResult& shot, bool expectPanel) {
    char name[160];
    if (expectPanel) {
        snprintf(name, sizeof(name), "%s: panel drawn (saved, over 90%% of its pixels drawn, text present, nothing "
                 "drawn outside it)", label);
        Check(name, shot.saved && shot.windows >= 1 && shot.changedInside > 0.9 && shot.bright > 150 && shot.stray == 0);
    } else {
        snprintf(name, sizeof(name), "%s: nothing drawn anywhere", label);
        Check(name, shot.saved && shot.stray == 0 && shot.bright == 0 && shot.changedInside == 0.0);
    }
}

void MoveAway(Host& host) {
    Move(host, OutsidePanel());
    Sync(host);
}

// The panel runs drive the real music engine. tools\run-host-test.ps1 puts at least this many
// generated songs into the run's music folder, which the engine scans on its own thread at start;
// a script that needs the list waits until the scan and the length reads are done.
constexpr int kPanelSongs = 4;
// The file that cannot be played, which some panel runs add to their music folder (the same name
// as in tools\run-host-test.ps1).
const wchar_t kUnplayableSong[] = L"06 Cannot be played.wav";

bool SongsReady(const LayoutFile& l) {
    return l.Int("tracks") >= kPanelSongs && l.Int("scanning") == 0;
}

// UiCorner numbers (src\core\settings.h) and the order the Position list shows them in.
constexpr int kCornerTopLeft = 0, kCornerTopRight = 1, kCornerBottomLeft = 2, kCornerBottomRight = 3,
              kCornerBottomCentre = 4, kCornerTopCentre = 5;
constexpr int kPositionListOrder[6] = {kCornerTopLeft,    kCornerTopCentre,    kCornerTopRight,
                                       kCornerBottomLeft, kCornerBottomCentre, kCornerBottomRight};
const char* const kPositionNames[6] = {"top-left", "top-centre", "top-right", "bottom-left", "bottom-centre", "bottom-right"};

// The bar at its place since 0.3.2: flush with the screen edges the place touches (its outer edge
// within 1 px of the back buffer's edge) and, at the two centre places, centred within 1 px.
bool BarPlaced(const LayoutFile& l, int corner) {
    if (!l.hasBar || l.displayWidth <= 0) return false;
    const bool top = corner == kCornerTopLeft || corner == kCornerTopRight || corner == kCornerTopCentre;
    const bool centre = corner == kCornerBottomCentre || corner == kCornerTopCentre;
    const bool right = corner == kCornerTopRight || corner == kCornerBottomRight;
    const LONG vertical = top ? l.bar.top : l.displayHeight - l.bar.bottom;
    bool ok = vertical >= 0 && vertical <= 1;
    if (centre) {
        ok = ok && std::abs((l.bar.left + l.bar.right) - l.displayWidth) <= 2;   // both halves within 1 px
    } else if (right) {
        ok = ok && l.displayWidth - l.bar.right >= 0 && l.displayWidth - l.bar.right <= 1;
    } else {
        ok = ok && l.bar.left >= 0 && l.bar.left <= 1;
    }
    return ok;
}

bool BarAtBottomCentre(const LayoutFile& l) {
    return BarPlaced(l, kCornerBottomCentre);
}

bool BarAtTopRight(const LayoutFile& l) {
    return BarPlaced(l, kCornerTopRight);
}

// Every window of the panel (the bar with its list and settings row, drop-downs) inside the back buffer.
bool PanelOnScreen(const LayoutFile& l) {
    if (l.windows.empty() || l.displayWidth <= 0) return false;
    for (const RECT& w : l.windows) {
        if (w.left < 0 || w.top < 0 || w.right > l.displayWidth || w.bottom > l.displayHeight) return false;
    }
    return true;
}

// The time row: both times fit their boxes (none is cut off with "..."), and the elapsed time, the
// bar (`bar`: "seek" or "progress") and the total share one centre line within 1 px. The owner's
// 0.3.0 screenshot showed "1:1..." for 1:12:30 and the bar above the numbers' line.
bool TimeRowOk(const LayoutFile& l, const char* bar) {
    const auto elapsed = l.fits.find("elapsed"), total = l.fits.find("total");
    const auto e = l.at.find("elapsed"), t = l.at.find("total"), b = l.at.find(bar);
    if (elapsed == l.fits.end() || total == l.fits.end() || e == l.at.end() || t == l.at.end() || b == l.at.end()) {
        printf("  time row: not all of elapsed, total and %s were reported\n", bar);
        return false;
    }
    printf("  time row: elapsed needs %.1f of %.1f px, total %.1f of %.1f px; centre lines: elapsed %.1f, %s %.1f, total "
           "%.1f\n",
           elapsed->second.first, elapsed->second.second, total->second.first, total->second.second, e->second.second,
           bar, b->second.second, t->second.second);
    const bool fit = elapsed->second.first <= elapsed->second.second + 0.05 && total->second.first <= total->second.second + 0.05;
    const bool centred = std::abs(e->second.second - b->second.second) <= 1.0 && std::abs(t->second.second - b->second.second) <= 1.0;
    return fit && centred;
}

bool SameRect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

// The window beside the bar (status lines, list, settings row) on the side away from the screen
// edge: at a bottom place it ends where the bar starts, at a top place it starts where the bar ends.
bool ExtrasBesideBar(const LayoutFile& l, bool bottom) {
    for (const RECT& w : l.windows) {
        if (SameRect(w, l.bar)) continue;
        const bool touching = bottom ? std::abs(w.bottom - l.bar.top) <= 1 : std::abs(w.top - l.bar.bottom) <= 1;
        if (touching && std::abs(w.left - l.bar.left) <= 1 && std::abs(w.right - l.bar.right) <= 1) return true;
    }
    return false;
}

// A click posted without waiting for it to be handled (for BarHoldsStill, which presents the
// frames itself, one at a time).
void PostClick(Host& host, POINT p) {
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") != 1 || !l.hits.empty(); }, 1000);
    Move(host, p);
    PostMessageW(host.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
    PostMessageW(host.window, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
}

// The owner's decision 6 for 0.3.2: the bar never moves, not even for one frame, when the list,
// the settings row or a status line appears. Runs `action` (which posts messages), then presents
// frames one at a time and reads the layout after each: the bar's window and the centres of its
// play and next buttons must be exactly what they were on the frame before, on every frame until
// `done` has held for 8 frames. While the panel was one window, ImGui's one-frame-late sizing drew
// the bar one list lower on the frame the list opened at a bottom place.
template <typename Action, typename Done>
bool BarHoldsStill(Host& host, const char* what, Action action, Done done, int milliseconds = 5000) {
    PanelFrame(host, 0);
    const LayoutFile before = ReadLayout();
    auto centre = [](const LayoutFile& l, const char* name) {
        const auto it = l.at.find(name);
        return it == l.at.end() ? std::make_pair(-1.0, -1.0) : it->second;
    };
    const auto play = centre(before, "play_pause"), next = centre(before, "next");
    action();
    int frames = 0, moved = 0, doneAt = -1;
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(milliseconds);
    while (GetTickCount64() < end) {
        PanelFrame(host, 0);
        ++frames;
        const LayoutFile l = ReadLayout();
        if (!l.hasBar || !SameRect(l.bar, before.bar) || centre(l, "play_pause") != play || centre(l, "next") != next) {
            if (moved++ == 0) {
                printf("  %s: on frame %d the bar was at %ld,%ld..%ld,%ld (before %ld,%ld..%ld,%ld), play at y %.1f (before %.1f)\n",
                       what, frames, l.bar.left, l.bar.top, l.bar.right, l.bar.bottom, before.bar.left, before.bar.top,
                       before.bar.right, before.bar.bottom, centre(l, "play_pause").second, play.second);
            }
        }
        if (doneAt < 0 && done(l)) doneAt = frames;
        if (doneAt >= 0 && frames - doneAt >= 8) break;
        Sleep(2);
    }
    printf("  %s: %d frames read one by one; the change showed on frame %d; the bar moved on %d of them\n", what, frames,
           doneAt, moved);
    return before.hasBar && play.second >= 0.0 && moved == 0 && doneAt >= 0;
}

void PrintBar(const char* when) {
    const LayoutFile l = ReadLayout();
    printf("  bar %s: %ld,%ld to %ld,%ld in a %dx%d back buffer\n", when, l.bar.left, l.bar.top, l.bar.right, l.bar.bottom,
           l.displayWidth, l.displayHeight);
}

bool ModLogContains(const char* text, const char* sameLine = nullptr);   // media mode section below

// Presents frames until the mod's log contains `text` (and, when given, `sameLine` later on the
// same line) or the time runs out.
bool WaitForModLog(Host& host, const char* text, int milliseconds = 4000, const char* sameLine = nullptr) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(milliseconds);
    for (;;) {
        if (ModLogContains(text, sameLine)) return true;
        if (GetTickCount64() >= end) return false;
        PanelFrame(host, 0);
        Sleep(3);
    }
}

bool PanelReady(Host& host, int seconds) {
    return WaitLayout(host, [](const LayoutFile& l) { return l.values.count("open") != 0; }, seconds * 1000);
}

bool ChoosePosition(Host& host, int listIndex);

// The owner's target for the compact panel: the strip under the game's bottom tabs, about 970 x 70
// px at 2558x1360, with small and medium text. Large text is reported, not required.
void CheckCompactFits(const LayoutFile& l) {
    const LONG w = l.bar.right - l.bar.left, h = l.bar.bottom - l.bar.top;
    const int size = l.Int("textsize");
    printf("  compact panel: %ldx%ld px at %dx%d, text size %d\n", w, h, l.displayWidth, l.displayHeight, size);
    if (l.displayWidth == 2558 && l.displayHeight == 1360 && size <= 1) {
        Check("K6 the compact panel fits 970 x 70 px at 2558x1360 (small or medium text)", l.hasBar && w <= 970 && h <= 70);
    }
}

void ScriptShots(Host& host, const std::string& prefix) {
    const bool ready = WaitLayout(
        host, [](const LayoutFile& l) { return l.Int("drawn") == 1 && l.Has("list") && SongsReady(l); }, 10000);
    Check("S0 the panel opens and reports its layout, with the music folder's songs listed", ready);
    if (!ready) return;
    MoveAway(host);
    CheckShot("S1 bar", Shoot(host, (prefix + "-bar").c_str()), true);
    PrintBar("alone");
    Check("B1 with no saved place the bar sits at the bottom centre, fully on screen",
          BarAtBottomCentre(ReadLayout()) && PanelOnScreen(ReadLayout()));
    Check("T1 My files: both times fit their boxes and share the seek bar's centre line", TimeRowOk(ReadLayout(), "seek"));
    const LayoutFile barAlone = ReadLayout();
    const POINT listButton = Item("list");

    Check("B5 the bar holds still on every frame while the list opens (frame by frame, bar and buttons unmoved)",
          BarHoldsStill(host, "list opening", [&] { PostClick(host, listButton); },
                        [](const LayoutFile& l) { return l.Int("list") == 1 && l.Has("row0"); }));
    Check("S2 Show list opens the list", WaitLayout(host, [](const LayoutFile& l) { return l.Int("list") == 1 && l.Has("row0"); }));
    Pump(host, 4);
    PrintBar("with the list");
    const LayoutFile withList = ReadLayout();
    Check("B2 the list opens above the bar in a window of its own: the bar's window and buttons are unchanged and "
          "the songs are above them",
          BarAtBottomCentre(withList) && PanelOnScreen(withList) && SameRect(withList.bar, barAlone.bar) &&
              std::abs(Item("list").y - listButton.y) <= 1 && Item("row0").y < listButton.y && ExtrasBesideBar(withList, true));
    // Runs whose music folder holds a file that cannot be played (tools\run-host-test.ps1 puts
    // one there for the screenshot and resize runs). The engine finds out when it tries to play
    // it: the first click marks it (and the engine moves on), the list then draws it in that
    // state, and a second click plays nothing.
    const bool hasUnplayable =
        GetFileAttributesW((ModFolder() + L"\\music\\" + kUnplayableSong).c_str()) != INVALID_FILE_ATTRIBUTES;
    if (hasUnplayable) {
        Click(host, Item("row5"));
        Check("S2 a click on the file that cannot be played: the engine marks it so in the list",
              WaitLayout(host, [](const LayoutFile& l) { return l.Int("unplayable") == 1 && l.Has("row5"); }, 6000));
    }
    MoveAway(host);
    CheckShot("S2 list", Shoot(host, (prefix + "-list").c_str()), true);
    if (hasUnplayable) {
        const LayoutFile before = ReadLayout();
        const int lDown = g_gotLDown.load();
        Click(host, Item("row5"));
        Pump(host, 10);
        const LayoutFile after = ReadLayout();
        Check("S2 a second click on it plays nothing and is kept from the game",
              after.Int("index") == before.Int("index") && after.Int("state") == before.Int("state") &&
                  g_gotLDown.load() == lDown);
        MoveAway(host);
    }
    Click(host, Item("list"));

    Check("B6 the bar holds still on every frame while the settings row opens",
          BarHoldsStill(host, "settings row opening", [&] { PostClick(host, Item("settings")); },
                        [](const LayoutFile& l) { return l.Int("settings") == 1 && l.Has("language"); }));
    Check("S3 Settings opens the settings row",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 1 && l.Int("list") == 0 && l.Has("language"); }));
    MoveAway(host);
    CheckShot("S3 settings row", Shoot(host, (prefix + "-settings").c_str()), true);
    Check("B3 the settings row opens above the bar too, with the place to choose, fully on screen",
          BarAtBottomCentre(ReadLayout()) && PanelOnScreen(ReadLayout()) && ReadLayout().Has("position") &&
              Item("language").y < Item("list").y && std::abs(Item("list").y - listButton.y) <= 1);
    Click(host, Item("settings"));

    Click(host, Item("source_other_app"));
    Check("S4 Other app is selected",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 1 && l.Int("settings") == 0; }));
    MoveAway(host);
    CheckShot("S4 other app", Shoot(host, (prefix + "-other-app").c_str()), true);
    // The example app of the screenshot runs plays a 1:12:30 video at 24:25 (the owner's case).
    Check("T2 Other app, 24:25 of 1:12:30: neither time is cut off and both share the progress line's centre",
          TimeRowOk(ReadLayout(), "progress"));

    // The six places, chosen in the settings row as a player would: at each one the bar alone and
    // the bar with the song list and the settings row open, flush with the edges it touches.
    Click(host, Item("source_my_files"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 0; });
    for (int i = 0; i < 6; ++i) {
        const int corner = kPositionListOrder[i];
        if (!ChoosePosition(host, i)) {
            Check((std::string("P0 choosing ") + kPositionNames[i] + " in the settings row").c_str(), false);
            continue;
        }
        Check(("B7 " + std::string(kPositionNames[i]) + ": the bar holds still on every frame while the list opens").c_str(),
              BarHoldsStill(host, kPositionNames[i], [&] { PostClick(host, Item("list")); },
                            [](const LayoutFile& l) { return l.Int("list") == 1 && l.Has("row0"); }));
        WaitLayout(host, [](const LayoutFile& l) { return l.Int("list") == 1 && l.Int("settings") == 1 && l.Has("row0"); });
        Pump(host, 4);
        MoveAway(host);
        const std::string open = prefix + "-" + kPositionNames[i] + "-open";
        CheckShot(("P1 " + std::string(kPositionNames[i]) + " with the list and settings row").c_str(), Shoot(host, open.c_str()), true);
        LayoutFile l = ReadLayout();
        PrintBar(kPositionNames[i]);
        const bool bottomPlace = corner == kCornerBottomLeft || corner == kCornerBottomCentre || corner == kCornerBottomRight;
        Check(("P2 " + std::string(kPositionNames[i]) + ": flush with its screen edges (within 1 px), centred within 1 px "
               "at a centre place, everything on screen, list and settings row open beside the bar, away from the edge")
                  .c_str(),
              BarPlaced(l, corner) && PanelOnScreen(l) && ExtrasBesideBar(l, bottomPlace));
        Click(host, Item("list"));
        Click(host, Item("settings"));
        WaitLayout(host, [](const LayoutFile& l) { return l.Int("list") == 0 && l.Int("settings") == 0; });
        Pump(host, 4);
        MoveAway(host);
        CheckShot(("P3 " + std::string(kPositionNames[i]) + " bar alone").c_str(),
                  Shoot(host, (prefix + "-" + kPositionNames[i] + "-bar").c_str()), true);
        l = ReadLayout();
        Check(("P4 " + std::string(kPositionNames[i]) + ": the bar alone is flush there too, and its times fit").c_str(),
              BarPlaced(l, corner) && PanelOnScreen(l) && TimeRowOk(l, "seek"));

        // The compact panel at the same place, through the full panel's button and back.
        Click(host, Item("compact"));
        const bool compact = WaitLayout(host, [](const LayoutFile& c) { return c.Int("compact") == 1 && c.Has("expand") && c.Has("title"); });
        Pump(host, 4);
        MoveAway(host);
        CheckShot(("K1 " + std::string(kPositionNames[i]) + " compact").c_str(),
                  Shoot(host, (prefix + "-" + kPositionNames[i] + "-compact").c_str()), true);
        l = ReadLayout();
        PrintBar("compact");
        Check(("K2 " + std::string(kPositionNames[i]) + ": the compact panel is one window, flush at the same place, its "
               "times fit and share the seek line's centre, with its own small volume slider")
                  .c_str(),
              compact && l.windows.size() == 1 && BarPlaced(l, corner) && PanelOnScreen(l) && TimeRowOk(l, "seek") &&
                  l.Has("compact_volume") && !l.Has("volume") && !l.Has("loop") && !l.Has("list") && !l.Has("settings"));
        if (i == 0) CheckCompactFits(l);
        Click(host, Item("expand"));
        Check(("K3 " + std::string(kPositionNames[i]) + ": the expand button brings the full panel back").c_str(),
              WaitLayout(host, [](const LayoutFile& c) { return c.Int("compact") == 0 && c.Has("list"); }));
    }
    ChoosePosition(host, 4);   // back to bottom centre
    Click(host, Item("settings"));

    // The compact panel with the other app (the example plays 24:25 of a 1:12:30 video).
    Click(host, Item("source_other_app"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 1; });
    Click(host, Item("compact"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("compact") == 1 && l.Has("progress"); });
    Pump(host, 4);
    MoveAway(host);
    CheckShot("K4 compact, Other app", Shoot(host, (prefix + "-compact-other-app").c_str()), true);
    const LayoutFile other = ReadLayout();
    Check("K5 compact, Other app at 24:25 of 1:12:30: neither time is cut off, both on the progress line's centre, flush "
          "at the bottom centre, no volume slider (another app's volume is not the mod's)",
          TimeRowOk(other, "progress") && BarPlaced(other, kCornerBottomCentre) && !other.Has("compact_volume"));
    CheckCompactFits(other);
    Click(host, Item("expand"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("compact") == 0; });
    Click(host, Item("source_my_files"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 0; });
}

// Opens the settings row (if it is not open) and picks the place at `listIndex` of the Position
// list. True once the panel reports that place and a save.
bool ChoosePosition(Host& host, int listIndex) {
    if (ReadLayout().Int("settings") != 1) Click(host, Item("settings"));
    if (!WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 1 && l.Has("position"); })) return false;
    Pump(host, 4);
    char item[32];
    snprintf(item, sizeof(item), "position_item%d", listIndex);
    Click(host, Item("position"));
    if (!WaitLayout(host, [&](const LayoutFile& l) { return l.Has(item); })) return false;
    Click(host, Item(item));
    const int corner = kPositionListOrder[listIndex];
    const bool ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("corner") == corner; });
    Pump(host, 4);
    return ok;
}

void ScriptShot1(Host& host, const std::string& name) {
    const bool ready = WaitLayout(host, [](const LayoutFile& l) { return l.Int("drawn") == 1 && l.Has("next"); });
    Check("S0 the panel opens and reports its layout", ready);
    if (!ready) return;
    MoveAway(host);
    CheckShot(("S5 " + name).c_str(), Shoot(host, name.c_str()), true);
    const LayoutFile placed = ReadLayout();
    printf("panel corner: %d\n", placed.Int("corner"));
    Check("B4 the bar sits flush at the place the settings file chose", BarPlaced(placed, placed.Int("corner")) && PanelOnScreen(placed));
    if (ReadLayout().Has("progress")) {
        Check("T2 the other app's times fit their boxes and share the progress line's centre", TimeRowOk(ReadLayout(), "progress"));
    }
}

void ScriptResize(Host& host) {
    const bool ready = WaitLayout(
        host, [](const LayoutFile& l) { return l.Int("drawn") == 1 && l.Has("row0") && SongsReady(l); }, 10000);
    Check("R0 the panel and its list are drawn", ready);
    if (!ready) return;
    const UINT sizes[5][2] = {{1920, 1080}, {3840, 2160}, {1280, 720}, {1024, 576}, {2558, 1360}};
    for (const auto& size : sizes) {
        Pump(host, 2);
        ReleaseBackBuffer(host);
        const HRESULT hr = host.chain->ResizeBuffers(kGameLayout.buffers, size[0], size[1], DXGI_FORMAT_UNKNOWN, 0);
        char name[128];
        snprintf(name, sizeof(name), "R1 ResizeBuffers to %ux%u with the panel drawing (0x%08lx)", size[0], size[1],
                 static_cast<unsigned long>(hr));
        const bool resized = SUCCEEDED(hr) && AcquireBackBuffer(host);
        Check(name, resized);
        if (!resized) return;
        Pump(host, 8);
        char shot[64];
        snprintf(shot, sizeof(shot), "resize-%ux%u", size[0], size[1]);
        const ShotResult result = Shoot(host, shot);
        snprintf(name, sizeof(name), "R2 at %ux%u", size[0], size[1]);
        CheckShot(name, result, true);
        Check("R2 the screenshot has the new size", result.width == size[0] && result.height == size[1]);
        PrintBar("after the resize");
        snprintf(name, sizeof(name),
                 "R3 at %ux%u the bar sits at the bottom centre and the panel, with its list and settings row, is fully "
                 "on screen",
                 size[0], size[1]);
        const LayoutFile placed = ReadLayout();
        Check(name, BarAtBottomCentre(placed) && PanelOnScreen(placed) && placed.displayWidth == static_cast<int>(size[0]));
    }
}

DWORD WINAPI FlushContextThread(LPVOID param) {
    static_cast<ID3D11DeviceContext*>(param)->Flush();
    return 0;
}

void ScriptFault(Host& host) {
    const bool ready = WaitLayout(host, [](const LayoutFile& l) { return l.Int("drawn") == 1 && l.Has("next"); });
    Check("F0 the panel is drawn before the fault", ready);
    if (!ready) return;
    const POINT next = Item("next");
    Pump(host, 120);   // the fault is scheduled for panel frame 60
    CheckShot("F1 after the fault", Shoot(host, "after-fault"), false);
    Check("F2 the game's pipeline state was intact after every frame, the faulting one included", g_stateFailures == 0);
    // With the Smooth Motion stand-in (run 36b) the fault came while the panel held Direct3D's lock.
    // This thread owns that lock if it leaked (it is the drawing thread, and the lock lets its owner
    // in again), so another thread must try: a leaked lock would keep it, like the game's own render
    // thread in the game, waiting for ever.
    if (GetEnvironmentVariableA("RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL", nullptr, 0) > 0) {
        const HANDLE other = CreateThread(nullptr, 0, FlushContextThread, host.context, 0, nullptr);
        const bool done = other && WaitForSingleObject(other, 3000) == WAIT_OBJECT_0;
        Check("F5 with Smooth Motion on, another thread can use the drawing context after the fault (the panel gave "
              "Direct3D's lock back)",
              done);
        if (other) CloseHandle(other);   // one still waiting ends with the host
    }
    ReleaseBackBuffer(host);
    const HRESULT hr = host.chain->ResizeBuffers(kGameLayout.buffers, 1920, 1080, DXGI_FORMAT_UNKNOWN, 0);
    printf("  ResizeBuffers after the panel fault: 0x%08lx\n", static_cast<unsigned long>(hr));
    Check("F3 ResizeBuffers succeeds after the panel fault (no back-buffer reference leaked)", SUCCEEDED(hr));
    if (SUCCEEDED(hr)) AcquireBackBuffer(host);
    const int insertDown = g_gotKeyDown[VK_INSERT].load();
    const int lDown = g_gotLDown.load();
    Key(host, VK_INSERT);
    Click(host, next);
    Check("F4 after the fault the game gets every key and click again (Insert and a click on the old panel spot)",
          g_gotKeyDown[VK_INSERT].load() == insertDown + 1 && g_gotLDown.load() == lDown + 1);
}

void ScriptInput(Host& host) {
    const bool ready = WaitLayout(host, [](const LayoutFile& l) { return l.Int("enabled") == 1; }, 10000);
    Check("I0 the panel is ready and watching the window", ready);
    if (!ready) return;
    Check("I0 the music engine listed the songs in the music folder", WaitLayout(host, SongsReady, 10000));

    // Insert opens the panel; the game never sees the key.
    int down = g_gotKeyDown[VK_INSERT].load(), up = g_gotKeyUp[VK_INSERT].load();
    Key(host, VK_INSERT);
    bool ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Int("drawn") == 1 && l.Has("next"); });
    Check("I1 Insert opens the panel and is kept from the game",
          ok && g_gotKeyDown[VK_INSERT].load() == down && g_gotKeyUp[VK_INSERT].load() == up);

    // A driving key goes to the game.
    down = g_gotKeyDown['W'].load();
    up = g_gotKeyUp['W'].load();
    Key(host, 'W');
    Check("I2 a driving key (W) reaches the game while the panel is open",
          g_gotKeyDown['W'].load() == down + 1 && g_gotKeyUp['W'].load() == up + 1);

    const POINT outside = OutsidePanel();
    int moves = g_gotMove.load();
    Move(host, outside);
    Sync(host);
    Check("I3 a mouse move outside the panel reaches the game", g_gotMove.load() == moves + 1);
    moves = g_gotMove.load();
    Move(host, Item("next"));
    Sync(host);
    Check("I4 a mouse move over the panel is kept from the game", g_gotMove.load() == moves);

    int lDown = g_gotLDown.load(), lUp = g_gotLUp.load();
    Click(host, outside);
    Check("I5 a click outside the panel reaches the game (down and up)",
          g_gotLDown.load() == lDown + 1 && g_gotLUp.load() == lUp + 1);

    LayoutFile layout = ReadLayout();
    const int tracks = layout.Int("tracks");
    int index = layout.Int("index");
    lDown = g_gotLDown.load();
    lUp = g_gotLUp.load();
    Click(host, Item("next"));
    int expected = (index + 1) % tracks;
    ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("index") == expected; });
    Check("I6 a click on Next presses it and is kept from the game",
          ok && g_gotLDown.load() == lDown && g_gotLUp.load() == lUp);

    // Hotkeys with the panel open. None of them reaches the game.
    const UINT keys[6] = {VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10};
    int keyDowns[6], keyUps[6];
    for (int i = 0; i < 6; ++i) {
        keyDowns[i] = g_gotKeyDown[keys[i]].load();
        keyUps[i] = g_gotKeyUp[keys[i]].load();
    }
    index = ReadLayout().Int("index");
    Key(host, VK_F8);
    expected = (index + 1) % tracks;
    Check("I7 F8 plays the next song", WaitLayout(host, [&](const LayoutFile& l) { return l.Int("index") == expected; }));
    Key(host, VK_F6);
    Check("I7 F6 plays the previous song", WaitLayout(host, [&](const LayoutFile& l) { return l.Int("index") == index; }));
    const int state = ReadLayout().Int("state");
    Key(host, VK_F7);
    Check("I7 F7 plays or pauses", WaitLayout(host, [&](const LayoutFile& l) { return l.Int("state") != state; }));
    const int loop = ReadLayout().Int("loop");
    Key(host, VK_F9);
    Check("I7 F9 changes what repeats",
          WaitLayout(host, [&](const LayoutFile& l) { return l.Int("loop") == (loop + 1) % 3; }));
    // Two presses before the engine has published its new state: both must count.
    const int loopBefore = ReadLayout().Int("loop");
    PostKey(host, VK_F9, true);
    PostKey(host, VK_F9, false);
    PostKey(host, VK_F9, true);
    PostKey(host, VK_F9, false);
    Sync(host);
    const bool reached = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("loop") == (loopBefore + 2) % 3; });
    Pump(host, 20);   // and it stays there
    printf("  repeat mode before %d, after two quick F9 presses %d\n", loopBefore, ReadLayout().Int("loop"));
    Check("I22 F9 pressed twice quickly steps what repeats twice",
          reached && ReadLayout().Int("loop") == (loopBefore + 2) % 3);
    // Shuffle (0.3.3): F10, sent as the system key Windows makes of it, and the button. Ends off,
    // so the steps below still find the songs in list order.
    const int shuffleBefore = ReadLayout().Int("shuffle");
    Key(host, VK_F10);
    Check("I7 F10 (a system key, as Windows sends it) switches shuffle",
          WaitLayout(host, [&](const LayoutFile& l) { return l.Int("shuffle") == 1 - shuffleBefore; }));
    const int shuffleNow = ReadLayout().Int("shuffle");
    Click(host, Item("shuffle"));
    Check("I7 the shuffle button switches it back",
          WaitLayout(host, [&](const LayoutFile& l) { return l.Int("shuffle") == 1 - shuffleNow; }));
    if (ReadLayout().Int("shuffle") == 1) {
        Click(host, Item("shuffle"));
        WaitLayout(host, [](const LayoutFile& l) { return l.Int("shuffle") == 0; });
    }
    Key(host, VK_F7);   // back to playing, so Stop has something to stop
    Key(host, VK_F5);
    Check("I7 F5 stops", WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 0; }));
    bool none = true;
    for (int i = 0; i < 6; ++i) {
        none = none && g_gotKeyDown[keys[i]].load() == keyDowns[i] && g_gotKeyUp[keys[i]].load() == keyUps[i];
    }
    Check("I7 none of F5-F10 reached the game (F10 would have opened the window menu)", none);

    // Auto-repeat of a held hotkey is kept from the game and does not act again.
    index = ReadLayout().Int("index");
    PostKey(host, VK_F8, true);
    PostKey(host, VK_F8, true, true);
    PostKey(host, VK_F8, true, true);
    PostKey(host, VK_F8, false);
    Sync(host);
    Pump(host, 6);
    Check("I8 a held F8 (with auto-repeat) acts once",
          ReadLayout().Int("index") == (index + 1) % tracks && g_gotKeyDown[VK_F8].load() == keyDowns[3]);

    // Insert closes the panel; hotkeys still work; clicks on the empty spot go to the game.
    const POINT nextPoint = Item("next");
    Key(host, VK_INSERT);
    Check("I9 Insert closes the panel", WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 0; }));
    index = ReadLayout().Int("index");
    Key(host, VK_F8);
    expected = (index + 1) % tracks;
    Check("I9 F8 works with the panel closed", WaitLayout(host, [&](const LayoutFile& l) { return l.Int("index") == expected; }));
    Key(host, VK_F9);
    Check("I9 F9 with the panel closed shows a short notice of what now repeats",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("toast") == 1; }));
    lDown = g_gotLDown.load();
    Click(host, nextPoint);
    Check("I9 with the panel closed a click where it was reaches the game", g_gotLDown.load() == lDown + 1);

    // The list, and the wheel over it.
    Key(host, VK_INSERT);
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Has("list"); });
    Click(host, Item("list"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("list") == 1 && l.Has("row3"); });
    Pump(host, 4);   // the list opens upward at the bottom; its rows settle a frame later
    Check("I10 Show list opens the list", ok);
    int wheels = g_gotWheel.load();
    Wheel(host, Item("row0"), -1);
    Check("I10 the wheel over the list is kept from the game", g_gotWheel.load() == wheels);
    Wheel(host, outside, -1);
    Check("I10 the wheel outside the panel reaches the game", g_gotWheel.load() == wheels + 1);
    Wheel(host, Item("row3"), 1);   // scroll the list back to the top
    WaitLayout(host, [](const LayoutFile& l) { return l.Has("row0") && l.Has("remove0"); });

    const int before = ReadLayout().Int("tracks");
    Click(host, Item("add_files"));
    // In the test host the engine's picker prepares the dialog but never shows it and reports a cancel.
    Check("I11 Add files asks the engine's picker for a window owned by the game's top-level window (never shown "
          "in the test host)",
          WaitForModLog(host, "music: file dialog suppressed (test mode); reporting cancel (owned by a top-level window)") &&
              ReadLayout().Int("tracks") == before);
    Click(host, Item("remove0"));
    Check("I11 the remove button takes a song off the list",
          WaitLayout(host, [&](const LayoutFile& l) { return l.Int("tracks") == before - 1; }));
    Click(host, Item("row3"));
    Check("I11 clicking a song plays it", WaitLayout(host, [](const LayoutFile& l) { return l.Int("index") == 3; }));

    // ClearInputMouse after a gap: press on the volume slider, close the panel, release, reopen,
    // move along the slider. If the press were still held, the volume would follow the pointer.
    const POINT volume = Item("volume");
    Move(host, volume);
    PostMessageW(host.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(volume.x, volume.y));
    Sync(host);
    const int volumeAfterPress = ReadLayout().Int("volume");
    lUp = g_gotLUp.load();
    Key(host, VK_INSERT);
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 0; });
    PostMessageW(host.window, WM_LBUTTONUP, 0, MAKELPARAM(volume.x, volume.y));
    Sync(host);
    Key(host, VK_INSERT);
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Int("drawn") == 1; });
    Move(host, POINT{volume.x - 60, volume.y});
    Sync(host);
    Move(host, POINT{volume.x - 90, volume.y});
    Sync(host);
    const int volumeAfterGap = ReadLayout().Int("volume");
    printf("  volume after the press %d, after closing, releasing, reopening and moving %d\n", volumeAfterPress,
           volumeAfterGap);
    Check("I12 a press held across closing the panel is let go when it reopens (the slider does not follow)",
          volumeAfterGap == volumeAfterPress && g_gotLUp.load() == lUp);

    // The harness posts move, press and release in one go. Sent within a frame or two of a
    // drop-down opening or closing, such a click is sometimes not taken (I23 failed about 1 run in
    // 5 to 8, 2026-11-15, and I13 once in five runs on 2026-11-18; a person cannot click that fast,
    // and the cause inside the frame timing is not pinned down). A missed choice also left the language list open over the Position row, so
    // the next click chose "Same as Windows". Choosing from a drop-down therefore opens it if
    // needed, clicks the entry, and tries again (at most three times) until the choice is taken.
    auto choose = [&](const char* combo, const char* entry, const std::function<bool(const LayoutFile&)>& taken) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (!ReadLayout().Has(entry)) {
                Pump(host, 4);
                Click(host, Item(combo));
                if (!WaitLayout(host, [&](const LayoutFile& l) { return l.Has(entry); }, 1500)) continue;
            }
            Click(host, Item(entry));
            if (WaitLayout(host, [&](const LayoutFile& l) { return taken(l) && !l.Has(entry); }, 3000)) return true;
            printf("  choosing %s did not take on attempt %d; again\n", entry, attempt + 1);
        }
        return false;
    };

    // Settings row: language drop-down, saved to settings.ini.
    Click(host, Item("list"));
    Click(host, Item("settings"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 1 && l.Has("language"); });
    Pump(host, 4);   // the panel grows upward at the bottom; its contents settle a frame later
    ok = ok && choose("language", "language_item2",
                      [](const LayoutFile& l) { return l.Int("language") == 2 && l.Int("saves") >= 1; });
    const std::string ini = ReadWholeFile(ModFolder() + L"\\settings.ini");
    printf("  settings.ini after the change:\n%s\n", ini.c_str());
    Check("I13 choosing Traditional Chinese in the settings row switches the panel and saves language=zh-TW",
          ok && ini.find("language=zh-TW") != std::string::npos);
    choose("language", "language_item1", [](const LayoutFile& l) { return l.Int("language") == 1; });
    Pump(host, 4);

    // Where the panel sits: bottom centre by default, six places to choose from, saved.
    long savesBefore = ReadLayout().Int("saves");
    // listed: top left, top centre, top right, bottom left, bottom centre, bottom right
    ok = choose("position", "position_item2", [&](const LayoutFile& l) {
        return l.Int("corner") == 1 && l.Int("saves") > savesBefore && BarAtTopRight(l) && PanelOnScreen(l);
    });
    PrintBar("at the top right");
    std::string placeIni = ReadWholeFile(ModFolder() + L"\\settings.ini");
    Check("I23 choosing Top right in the settings row moves the panel there and saves corner=top-right",
          ok && placeIni.find("corner=top-right") != std::string::npos);
    savesBefore = ReadLayout().Int("saves");
    ok = choose("position", "position_item4", [&](const LayoutFile& l) {
        return l.Int("corner") == 4 && l.Int("saves") > savesBefore && BarAtBottomCentre(l) && PanelOnScreen(l);
    });
    placeIni = ReadWholeFile(ModFolder() + L"\\settings.ini");
    Check("I23 ... and Bottom centre moves it back and saves corner=bottom-centre",
          ok && placeIni.find("corner=bottom-centre") != std::string::npos);

    // A click outside closes an open drop-down, and reaches the game.
    const size_t windowsBefore = ReadLayout().windows.size();   // the bar and the window beside it
    Click(host, Item("text_size"));
    ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Has("text_size_item0") && l.windows.size() > windowsBefore; });
    lDown = g_gotLDown.load();
    Click(host, outside);
    ok = ok && WaitLayout(host, [&](const LayoutFile& l) { return !l.Has("text_size_item0") && l.windows.size() == windowsBefore; });
    Check("I14 a click outside closes the open drop-down and reaches the game", ok && g_gotLDown.load() == lDown + 1);

    // Text field: keys are the panel's only while it has focus.
    Click(host, Item("test_field"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("wanttext") == 1; });
    down = g_gotKeyDown['A'].load();
    const int chars = g_gotChar.load();
    PostKey(host, 'A', true);
    PostMessageW(host.window, WM_CHAR, 'a', 1);
    PostKey(host, 'A', false);
    Sync(host);
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Text("textfield") == "a"; });
    Check("I15 typing into a focused text field goes to the panel, not the game",
          ok && g_gotKeyDown['A'].load() == down && g_gotChar.load() == chars);
    Click(host, outside);
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("wanttext") == 0; });
    PostKey(host, 'A', true);
    PostMessageW(host.window, WM_CHAR, 'a', 1);
    PostKey(host, 'A', false);
    Sync(host);
    Check("I15 after clicking into the game, typing goes to the game again",
          ok && g_gotKeyDown['A'].load() == down + 1 && g_gotChar.load() == chars + 1);

    // The game losing and regaining focus is passed on (to the game and to the player).
    const int activations = g_gotActivateApp.load();
    PostMessageW(host.window, WM_ACTIVATEAPP, FALSE, 0);
    Sync(host);
    PostMessageW(host.window, WM_ACTIVATEAPP, TRUE, 0);
    Sync(host);
    Check("I16 focus changes reach the game", g_gotActivateApp.load() == activations + 2);

    // "Other app": hotkeys go to the other app; the keyboard's media keys are left to Windows.
    Click(host, Item("settings"));
    Click(host, Item("source_other_app"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 1; });
    Key(host, VK_F7);   // the example browser allows play and pause
    Key(host, VK_F8);   // ... but not next: refused, nothing sent to it
    const int mediaDown = g_gotKeyDown[VK_MEDIA_NEXT_TRACK].load();
    Key(host, VK_MEDIA_NEXT_TRACK);
    Check("I17 with Other app chosen the keyboard's media keys are left to Windows",
          ok && g_gotKeyDown[VK_MEDIA_NEXT_TRACK].load() == mediaDown + 1);
    Key(host, VK_INSERT);
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 0; });
    Key(host, VK_F5);   // the example app does not allow Stop
    Check("I17 a key the other app refuses shows a notice with the reason",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("toast") == 1; }));
    Key(host, VK_INSERT);
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Has("source_my_files"); });
    Click(host, Item("source_my_files"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 0; });
    index = ReadLayout().Int("index");
    const int tracksNow = ReadLayout().Int("tracks");
    Key(host, VK_MEDIA_NEXT_TRACK);
    Check("I17 with My files chosen the media key Next is the panel's",
          WaitLayout(host, [&](const LayoutFile& l) { return l.Int("index") == (index + 1) % tracksNow; }) &&
              g_gotKeyDown[VK_MEDIA_NEXT_TRACK].load() == mediaDown + 1);

    // The compact panel: its button, remembered in settings.ini, Insert shows and hides it (it
    // stays compact), its buttons work, and the full panel comes back with the expand button or
    // with "Compact panel" in the settings row.
    long compactSaves = ReadLayout().Int("saves");
    Click(host, Item("compact"));
    ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("compact") == 1 && l.Int("saves") > compactSaves && l.Has("expand"); });
    std::string compactIni = ReadWholeFile(ModFolder() + L"\\settings.ini");
    Check("I24 the compact button makes the panel one row and saves compact=1",
          ok && compactIni.find("compact=1") != std::string::npos);
    index = ReadLayout().Int("index");
    const int compactTracks = ReadLayout().Int("tracks");
    Click(host, Item("next"));
    Check("I24 the compact panel's Next plays the next song",
          WaitLayout(host, [&](const LayoutFile& l) { return l.Int("index") == (index + 1) % compactTracks; }));
    // The owner (2026-11-15): the volume without going back to the full panel. A click in the
    // middle of the compact slider sets about half.
    const int volumeBefore = ReadLayout().Int("volume");
    Click(host, Item("compact_volume"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("volume") >= 40 && l.Int("volume") <= 60; });
    printf("  volume %d before, %d after a click in the middle of the compact slider\n", volumeBefore, ReadLayout().Int("volume"));
    Check("I24 the compact panel's volume slider sets the volume", ok);
    Key(host, VK_INSERT);
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 0; });
    Key(host, VK_INSERT);
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Int("compact") == 1 && l.Has("expand"); });
    Check("I24 Insert hides and shows the compact panel, which stays compact", ok);
    compactSaves = ReadLayout().Int("saves");
    Click(host, Item("expand"));
    ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("compact") == 0 && l.Int("saves") > compactSaves && l.Has("list"); });
    compactIni = ReadWholeFile(ModFolder() + L"\\settings.ini");
    Check("I24 the expand button brings the full panel back and saves compact=0",
          ok && compactIni.find("compact=0") != std::string::npos);
    Click(host, Item("settings"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 1 && l.Has("compact_setting"); });
    Pump(host, 4);
    Click(host, Item("compact_setting"));
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("compact") == 1 && l.Has("expand"); });
    Click(host, Item("expand"));
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("compact") == 0 && l.Has("list"); });
    Check("I24 \"Compact panel\" in the settings row switches to the compact panel too", ok);
    Click(host, Item("settings"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 0; });

    // A drag on the volume slider let go after the cursor left the game window (windowed mode,
    // two monitors): the release goes to another window, so the next message the game window
    // gets is a move whose button flags show nothing held.
    const POINT volumeAgain = Item("volume");
    Move(host, volumeAgain);
    PostMessageW(host.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(volumeAgain.x, volumeAgain.y));
    Sync(host);
    Pump(host, 4);
    const int volumeHeld = ReadLayout().Int("volume");
    moves = g_gotMove.load();
    PostMessageW(host.window, WM_MOUSEMOVE, 0, MAKELPARAM(outside.x, outside.y));   // no MK_LBUTTON
    Sync(host);
    Pump(host, 4);
    const int volumeAfterMove = ReadLayout().Int("volume");
    printf("  volume while held %d, after a button-less move over the game %d\n", volumeHeld, volumeAfterMove);
    Check("I19 after a drag on the panel is let go outside the game window, the next move reaches the game",
          g_gotMove.load() == moves + 1);
    Check("I20 ... and the volume stays where it was (the slider no longer follows the cursor)",
          volumeAfterMove == volumeHeld);
    lDown = g_gotLDown.load();
    lUp = g_gotLUp.load();
    Click(host, outside);
    Check("I21 ... and the next click outside the panel reaches the game (down and up)",
          g_gotLDown.load() == lDown + 1 && g_gotLUp.load() == lUp + 1);

    // Heartbeat: when the panel stops being drawn, the mouse goes back to the game within half a
    // second, even though the panel is still "open".
    const POINT nextAgain = Item("next");
    Sleep(800);
    lDown = g_gotLDown.load();
    Move(host, nextAgain);
    PostMessageW(host.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(nextAgain.x, nextAgain.y));
    PostMessageW(host.window, WM_LBUTTONUP, 0, MAKELPARAM(nextAgain.x, nextAgain.y));
    Sync(host, false);
    Check("I18 a click over the panel reaches the game when the panel has not been drawn for 0.8 s",
          g_gotLDown.load() == lDown + 1);
    Pump(host, 10);
}

// End to end: the panel driving the real music engine, with the songs musictest.exe --fixtures
// made (FLAC, MP3, tagged Opus and OGG Vorbis in the music folder; a WAV the picker hands over).
// The test-only detection marker is on for this run (RACING_MASTER_MOD_TEST_MARKER), so the
// screenshot shows it next to the panel and the frame-vs-marker check has something to find.
void ScriptIntegrated(Host& host) {
    bool ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("enabled") == 1; }, 10000);
    Check("E0 the panel is ready and watching the window", ok);
    if (!ok) return;
    Check("E0 the music engine listed the four songs from the music folder (FLAC, MP3, Opus, OGG Vorbis)",
          WaitLayout(host, SongsReady, 15000));

    Key(host, VK_INSERT);
    Check("E1 Insert opens the panel",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Int("drawn") == 1 && l.Has("list"); }));
    Click(host, Item("list"));
    Check("E1 Show list lists the songs", WaitLayout(host, [](const LayoutFile& l) { return l.Int("list") == 1 && l.Has("row3"); }));
    Pump(host, 4);   // the list opens upward at the bottom; its rows settle a frame later

    Click(host, Item("row1"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("index") == 1 && l.Int("state") == 1; });
    const ULONGLONG clicked = GetTickCount64();
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("position") >= 2; }, 6000);
    printf("  position reached 2 s after %llu ms of playing\n", GetTickCount64() - clicked);
    Check("E2 a click on a song plays it (second song, playing) and the engine's position advances past 2 s", ok);

    Key(host, VK_F7);
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 2; });
    Pump(host, 30);
    const int pausedAt = ReadLayout().Int("position");
    const ULONGLONG waitUntil = GetTickCount64() + 1500;
    while (GetTickCount64() < waitUntil) {
        PanelFrame(host, 0);
        Sleep(5);
    }
    Check("E3 F7 pauses: the engine reports paused and the position stays put for 1.5 s",
          ok && ReadLayout().Int("state") == 2 && ReadLayout().Int("position") == pausedAt);

    Key(host, VK_F8);
    Check("E4 F8 plays the next song (third song, playing)",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("index") == 2 && l.Int("state") == 1; }));

    const int loop = ReadLayout().Int("loop");
    Key(host, VK_F9);
    Check("E5 F9 changes what repeats", WaitLayout(host, [&](const LayoutFile& l) { return l.Int("loop") == (loop + 1) % 3; }));

    const int before = ReadLayout().Int("tracks");
    Check("E6 the bar holds still on every frame while the engine's status line (\"Added ...\") appears",
          BarHoldsStill(host, "status line appearing", [&] { PostClick(host, Item("add_files")); },
                        [](const LayoutFile& l) { return l.Int("message") == 1; }, 8000));
    ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("tracks") == before + 1 && l.Int("scanning") == 0 && l.Has("row4"); },
                    8000);
    Check("E6 Add files hands the chosen file to the engine (no window shown) and the list shows it",
          ok && ModLogContains("music: added 1 file(s)"));
    {
        // The engine's status line ("Added ...") comes and goes. At the bottom of the screen it must
        // sit above the bar: below it, it would push the bottom-anchored bar up while it shows. So
        // nothing may be under the time row: from the time row to the panel's bottom is less than
        // from the buttons to the time row.
        const POINT next = Item("next");
        const POINT seek = Item("seek");
        const LayoutFile shown = ReadLayout();
        RECT client = {};
        GetClientRect(host.window, &client);
        printf("  status line %s; buttons at y %ld, time row at y %ld, panel %ld..%ld in a %dx%d back buffer, client %ldx%ld\n",
               shown.Int("message") == 1 ? "showing" : "not showing", next.y, seek.y, shown.bar.top, shown.bar.bottom,
               shown.displayWidth, shown.displayHeight, client.right, client.bottom);
        // Widget centres are in client coordinates, the panel in back-buffer pixels.
        const double toBuffer = client.bottom > 0 ? static_cast<double>(shown.displayHeight) / client.bottom : 1.0;
        const double nextY = next.y * toBuffer, seekY = seek.y * toBuffer;
        Check("E6 the engine's status line shows above the bar, so the bar does not move with it",
              shown.Int("message") == 1 && shown.hasBar && seekY > nextY && shown.bar.bottom - seekY < seekY - nextY);
    }

    Click(host, Item("settings"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 1 && l.Has("pause"); });
    // At the bottom of the screen the panel grows upward: ImGui sizes an auto-sized window one
    // frame late, so its contents settle a frame or two after the row opens.
    Pump(host, 4);
    Click(host, Item("pause"));
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("pause") == 1 && l.Int("state") == 1; });
    PostMessageW(host.window, WM_ACTIVATEAPP, FALSE, 0);
    Sync(host);
    const bool pausedByFocus = WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 2; });
    PostMessageW(host.window, WM_ACTIVATEAPP, TRUE, 0);
    Sync(host);
    const bool resumed = WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 1; });
    printf("  ticked and playing %d, paused on focus loss %d, playing again %d\n", ok ? 1 : 0, pausedByFocus ? 1 : 0,
           resumed ? 1 : 0);
    Check("E7 with \"pause when the game is not in focus\" ticked, losing focus pauses the music and coming back plays on",
          ok && pausedByFocus && resumed);
    Click(host, Item("settings"));
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("settings") == 0 && l.Has("row4"); });

    MoveAway(host);
    const ShotResult shot = Shoot(host, "integrated-my-files", &kMarkerArea);
    CheckShot("E8 the panel with the engine's songs", shot, true);
    Check("E8 the test detection marker is drawn in the same frame as the panel", shot.markerOk);

    // The player clicks the window's X (SC_CLOSE), and the game does not close (yet): the mod
    // saves the song and its place at once, and the music plays on. main() then closes the
    // window for real (WM_CLOSE) and ends the process the moment the window is gone.
    g_refuseClose = true;
    const int requests = g_gotCloseRequest.load();
    // A place well into the song, so the saved position_ms tells this save from the one made when
    // the song started.
    WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 1 && l.Int("position") >= 2; }, 5000);
    const int playingAt = ReadLayout().Int("position");
    PostMessageW(host.window, WM_SYSCOMMAND, SC_CLOSE, 0);
    Sync(host);
    ok = WaitForModLog(host, "music: the game was asked to close; the song and its place are saved now", 3000);
    std::string ini;
    long long savedMs = -1;
    const ULONGLONG saveDeadline = GetTickCount64() + 3000;
    while (ok && GetTickCount64() < saveDeadline) {
        ini = ReadWholeFile(ModFolder() + L"\\settings.ini");
        const size_t at = ini.find("position_ms=");
        savedMs = at == std::string::npos ? -1 : atoll(ini.c_str() + at + 12);
        if (savedMs >= playingAt * 1000LL) break;
        PanelFrame(host, 0);
        Sleep(20);
    }
    printf("  position %d s when the close was asked for; settings.ini then held position_ms=%lld\n", playingAt, savedMs);
    Check("C1 the close request (the window's X) reaches the game, and the mod saves the song and its place at once",
          ok && g_gotCloseRequest.load() == requests + 1 && savedMs >= playingAt * 1000LL &&
              ini.find("current=") != std::string::npos);
    const int afterRequest = ReadLayout().Int("position");
    ok = WaitLayout(host, [&](const LayoutFile& l) { return l.Int("state") == 1 && l.Int("position") >= afterRequest + 1; },
                    4000);
    Check("C2 the game stayed open, so the music plays on", ok && IsWindow(host.window));
    Check("C2 the log says the game is still open and the music carries on",
          WaitForModLog(host, "music: the game is still open 3 s after it was asked to close", 5000));
    Key(host, VK_F7);
    Check("C3 the panel still works after a close that did not happen (F7 pauses)",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 2; }));
    Key(host, VK_F7);
    Check("C3 ... and plays again", WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 1; }));
    g_refuseClose = false;
}

// 0.3.2's additions, end to end: the engine's status line going away by itself, and Clear list
// with its question.
void ScriptExtras(Host& host) {
    bool ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("enabled") == 1; }, 10000);
    Check("X0 the panel is ready and watching the window", ok);
    if (!ok) return;
    Check("X0 the music engine listed the songs from the music folder", WaitLayout(host, SongsReady, 15000));

    // The engine's "Added ... from the music folder" shows when the panel opens, then goes (6 s
    // after the panel first drew it).
    Key(host, VK_INSERT);
    const ULONGLONG openedAt = GetTickCount64();
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Has("list"); });
    Pump(host, 4);
    const bool shownAtFirst = ReadLayout().Int("message") == 1;
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("message") == 0; }, 9000);
    printf("  status line shown at first %d, gone after %llu ms\n", shownAtFirst ? 1 : 0, GetTickCount64() - openedAt);
    Check("M1 the engine's status line shows when the panel opens and goes by itself a few seconds later",
          shownAtFirst && ok && GetTickCount64() - openedAt >= 4000);

    Click(host, Item("list"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("list") == 1 && l.Has("clear_list"); });
    Pump(host, 4);
    const int tracks = ReadLayout().Int("tracks");
    Click(host, Item("clear_list"));
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("clearask") == 1 && l.Has("clear_no"); });
    Pump(host, 4);
    Click(host, Item("clear_no"));
    ok = ok && WaitLayout(host, [&](const LayoutFile& l) { return l.Int("clearask") == 0 && l.Int("tracks") == tracks; });
    Check("L1 Clear list asks first, and Cancel keeps every song", ok && tracks > 0);
    Pump(host, 4);
    Click(host, Item("clear_list"));
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("clearask") == 1 && l.Has("clear_yes"); });
    Pump(host, 4);
    Click(host, Item("clear_yes"));
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("tracks") == 0 && l.Int("clearask") == 0; }, 5000);
    char line[96];
    snprintf(line, sizeof(line), "music: the list was cleared (%d song(s) taken off)", tracks);
    Check("L2 Clear takes every song off in one go, and the log says how many", ok && WaitForModLog(host, line, 3000));
}

// End to end, "Other app": the real media remote controlling the host's silent fake player
// (published by main() when RACING_MASTER_MOD_TEST_FAKE_PLAYER=1). The mod's test guard lets
// commands reach that player only.
void ScriptOtherReal(Host& host) {
    bool ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("enabled") == 1; }, 10000);
    Check("O0 the panel is ready and watching the window", ok);
    if (!ok) return;
    Key(host, VK_INSERT);
    ok = WaitLayout(host, [](const LayoutFile& l) { return l.Int("open") == 1 && l.Int("drawn") == 1 && l.Has("play_pause"); });
    ok = ok && WaitLayout(host, [](const LayoutFile& l) { return l.Int("source") == 1 && l.Int("other_session") == 1; }, 15000);
    Check("O1 \"Other app\" (the last choice) shows the silent test player through Windows' media sessions", ok);
    if (!ok) return;

    Click(host, Item("play_pause"));
    Check("O2 a click on play makes the other app play",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("other_playing") == 1; }, 6000));
    // This run's own fake player, by its id (see fake_player.h), never just "a fake player".
    const std::string id = fake_player::AppIdUtf8();
    Key(host, VK_F8);
    Check("O3 F8 sends \"next track\" to the other app and it accepts",
          WaitForModLog(host, ("\"next track\" sent to " + id + ": accepted").c_str(), 6000));
    Key(host, VK_F9);
    Check("O4 F9 changes what the other app repeats",
          WaitForModLog(host, ("\"loop one\" sent to " + id + ": accepted").c_str(), 6000));
    Key(host, VK_F7);
    Check("O5 F7 pauses the other app", WaitLayout(host, [](const LayoutFile& l) { return l.Int("other_playing") == 0; }, 6000));
    const int shuffleOwn = ReadLayout().Int("shuffle");
    Key(host, VK_F10);
    Check("O7 F10 with Other app says shuffle is for your own songs and changes nothing",
          WaitLayout(host, [](const LayoutFile& l) { return l.Int("toast") == 1; }) && ReadLayout().Int("shuffle") == shuffleOwn);

    MoveAway(host);
    CheckShot("O6 the panel showing the other app", Shoot(host, "integrated-other-app"), true);
}

// The panel switching itself off without a fault in the frame code, at the first F12: a fault in
// the mod's part of the window procedure (RACING_MASTER_MOD_TEST_PANEL_OFF=wndproc) or a Dear
// ImGui assertion (=assert). Either way the panel closes, the game gets every key and click, and
// the worker pauses the song that was playing (the script checks its log line).
void ScriptPanelOff(Host& host) {
    bool ok = WaitLayout(host, [](const LayoutFile& l) {
        return l.Int("enabled") == 1 && l.Int("open") == 1 && l.Int("drawn") == 1 && l.Has("next");
    }, 10000);
    ok = ok && WaitLayout(host, SongsReady, 10000);
    Check("W0 the panel is open, watching the window, with the songs listed", ok);
    if (!ok) return;
    const POINT next = Item("next");
    Key(host, VK_F7);
    Check("W0 F7 plays a song", WaitLayout(host, [](const LayoutFile& l) { return l.Int("state") == 1; }));
    Key(host, VK_F12);
    Check("W1 the worker paused the music once the panel had switched itself off",
          WaitForModLog(host, "music: paused, because the music panel has switched itself off", 6000));
    Pump(host, 4);
    CheckShot("W2 after the panel switched itself off", Shoot(host, "panel-off"), false);
    const int insertDown = g_gotKeyDown[VK_INSERT].load();
    const int f7Down = g_gotKeyDown[VK_F7].load();
    const int lDown = g_gotLDown.load();
    Key(host, VK_INSERT);
    Key(host, VK_F7);
    Click(host, next);
    Check("W3 the game gets every key and click again (Insert, F7 and a click on the old panel spot)",
          g_gotKeyDown[VK_INSERT].load() == insertDown + 1 && g_gotKeyDown[VK_F7].load() == f7Down + 1 &&
              g_gotLDown.load() == lDown + 1);
}

// Two threads presenting the same swap chain at the same time, as NVIDIA Smooth Motion may do in
// the game. This thread is "the game's render thread": before each of its presents it binds the
// game's pipeline state on the immediate context and checks it afterwards (PanelFrame). The second
// thread stands in for a driver thread and only presents. The device is multithread-protected, so
// each context call is atomic, as a driver's own presents would need; but a sequence of calls is
// not, so if the mod drew on the second thread (its state swap, its draws) while this thread was
// between binding and checking its state, the check would see the panel's state.
//
// The mod must draw only on the thread that showed the game's frames first, pass the second
// thread's presents straight on (counted, "otherthread" in the layout file), never need its
// one-at-a-time guard ("skips" stays 0), and follow the frames to the other thread only after the
// first has shown none for a second (a game that moves its rendering to a new thread).
//
// The second thread calls Present through a few bytes of generated code (no module), the way a
// driver or an overlay may, so the present probe's "called from code in no module" line gets its
// outcomes (run 46).
struct SecondPresenter {
    Host* host;
    volatile LONG stop;
    volatile LONG presents;
};

using ThunkPresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);

// sub rsp,28h; mov rax,<target>; call rax; add rsp,28h; ret - calls `target` with the same
// arguments, from memory that belongs to no module. Never freed (the host process ends soon).
ThunkPresentFn MakePresentThunk(void* target) {
    unsigned char code[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0xC3};
    memcpy(code + 6, &target, sizeof(target));
    void* memory = VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!memory) return nullptr;
    memcpy(memory, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), memory, sizeof(code));
    return reinterpret_cast<ThunkPresentFn>(memory);
}

DWORD WINAPI SecondPresenterThread(LPVOID param) {
    auto* job = static_cast<SecondPresenter*>(param);
    // The swap chain's Present entry as it is now: the mod's hook.
    void* present = (*reinterpret_cast<void***>(job->host->chain))[8];
    const ThunkPresentFn thunk = MakePresentThunk(present);
    while (!job->stop) {
        if (thunk) {
            thunk(job->host->chain, 0, 0);
        } else {
            job->host->chain->Present(0, 0);
        }
        InterlockedIncrement(&job->presents);
    }
    return 0;
}

void ScriptConcurrent(Host& host) {
    const bool ready = WaitLayout(host, [](const LayoutFile& l) { return l.Int("drawn") == 1 && l.Has("next"); });
    Check("K0 the panel is drawn before the second thread starts", ready);
    if (!ready) return;
    const std::string mainId = std::to_string(GetCurrentThreadId());
    ID3D11Multithread* protect = nullptr;
    if (SUCCEEDED(host.context->QueryInterface(__uuidof(ID3D11Multithread), reinterpret_cast<void**>(&protect)))) {
        protect->SetMultithreadProtected(TRUE);
        protect->Release();
    }
    SecondPresenter job = {&host, 0, 0};
    DWORD secondThreadId = 0;
    const HANDLE thread = CreateThread(nullptr, 0, SecondPresenterThread, &job, 0, &secondThreadId);
    const std::string secondId = std::to_string(secondThreadId);

    // 1. Both threads present for 2 s.
    const int failuresBefore = g_stateFailures;
    LONG mine = 0;
    std::string drewOn = mainId;
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < 2000) {
        PanelFrame(host, 0);
        ++mine;
        const std::string now = ReadLayout().Text("thread");
        if (!now.empty() && now != mainId) drewOn = now;
    }
    const int failuresDuring = g_stateFailures - failuresBefore;
    const LONG secondDuring = job.presents;

    // 2. This thread stops presenting: after a second the second thread takes the frames over; with
    // Smooth Motion seen, after 50 ms (the owner's game run of 2026-12-05: NVIDIA moved its presents to
    // another thread once and the gauge was gone for that second).
    const ULONGLONG quietStart = GetTickCount64();
    const ULONGLONG quietUntil = quietStart + 4000;
    bool movedToSecond = false;
    while (!movedToSecond && GetTickCount64() < quietUntil) {
        Sleep(10);
        movedToSecond = ReadLayout().Text("thread") == secondId;
    }
    const ULONGLONG moveMs = GetTickCount64() - quietStart;

    // 2b. NVIDIA Smooth Motion as the owner's game showed it (2026-11-18): the game keeps drawing on
    // its own thread but presents to the driver's wrapper, which never reaches the mod, while the
    // driver's thread presents the real swap chain and the mod draws there. Here this thread binds
    // its state and reads it back without presenting, while the second thread presents and the mod
    // draws on it. With Smooth Motion seen (the stand-in DLL of run 46) the panel holds Direct3D's
    // own lock from the moment its state goes in until the game's is back, so this thread never
    // reads the panel's state (and the panel never draws with this thread's). Without Smooth Motion
    // (run 45; the real game has no second presenting thread then) the counts are only printed.
    int sharedChecks = 0;
    int sharedFailures = 0;
    const LONG secondBeforeShared = job.presents;
    if (movedToSecond) {
        const ULONGLONG sharedUntil = GetTickCount64() + 2000;
        while (GetTickCount64() < sharedUntil) {
            SetGameState(host.context);
            ++sharedChecks;
            if (!GameStateIntact(host.context)) {
                ++sharedFailures;
            }
        }
    }
    const LONG secondDuringShared = job.presents - secondBeforeShared;
    const LayoutFile shared = ReadLayout();
    const bool smoothMotion = GetEnvironmentVariableA("RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL", nullptr, 0) > 0;
    printf("  the frames moved to the second thread %llu ms after this one stopped presenting (Smooth Motion stand-in %s)\n",
           moveMs, smoothMotion ? "on" : "off");
    if (smoothMotion) {
        Check("K7 with Smooth Motion on, the frames followed the second thread within 400 ms", movedToSecond && moveMs < 400);
    } else {
        // Measured from this thread's last return from Present; the mod counts from that present's start, which with the
        // device's lock held by the second thread can be 100 ms or more earlier (859 ms seen once, 2026-12-05).
        Check("K7 without Smooth Motion, the frames waited about a second before following the second thread",
              movedToSecond && moveMs >= 600);
    }
    printf("  shared context: this thread drew without presenting %d times while the second presented %ld times; "
           "its state differed %d times (Smooth Motion stand-in %s)\n",
           sharedChecks, secondDuringShared, sharedFailures, smoothMotion ? "on" : "off");
    if (smoothMotion) {
        Check("K6 with Smooth Motion on, the mod kept drawing the panel on the second thread while this thread drew",
              movedToSecond && sharedChecks >= 100 && secondDuringShared >= 10 && shared.Text("thread") == secondId &&
                  shared.Int("drawn") == 1);
        Check("K6 ... and this thread's pipeline state was intact at every one of its checks", sharedFailures == 0);
    }
    InterlockedExchange(&job.stop, 1);
    if (thread) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    const LONG secondAll = job.presents;
    // 3. The second thread has stopped: a second later the frames are this thread's again.
    const bool backToMain = WaitLayout(host, [&](const LayoutFile& l) { return l.Text("thread") == mainId; }, 5000);
    Pump(host, 10);
    const LayoutFile after = ReadLayout();
    printf("  presents: %ld from this thread in the 2 s overlap, %ld from the second (%ld in all); passed on as another "
           "thread's: %d; passed on while the other was drawing: %d; state differed after %d of this thread's presents\n",
           mine, secondDuring, secondAll, after.Int("otherthread", -1), after.Int("skips", -1), failuresDuring);
    // The present probe ([debug] present_probe=1): the script checks this against the run's settings.
    printf("probe calls recorded: %d\n", after.Int("probe", 0));
    printf("thread ids: this %s, second %s\n", mainId.c_str(), secondId.c_str());
    if (after.Int("probe", 0) > 0) {
        // Let the worker write probe blocks that cover the overlap (the test asks for one every 2 s);
        // Windows' present count shows as a change from the second block on.
        WaitForModLog(host, "at most 2 threads inside the hook at once", 8000);
        WaitForModLog(host, "Windows counted", 8000);
        // The script also looks for this thread's presents of step 3 (passed on until the frames
        // came back) on the host program's own line, so a block written after them must be in the
        // log. Since K6 made this script 2 s longer, step 3 starts right where a block is due: the
        // last block held one such present in one run and none in another (2026-11-18).
        WaitForModLog(host, "present probe: called from testhost.exe", 8000,
                      "game frame from a thread the mod does not draw on");
    }
    // The second thread presents flat out and, with the device's lock, leaves this one few turns
    // (38-2057 presents in 2 s seen on this PC); a handful is enough for the checks below.
    Check("K1 both threads presented at the same time", thread != nullptr && mine >= 10 && secondDuring > 100);
    if (!smoothMotion) {
        Check("K1 the mod drew only on this thread while both presented, and never needed its one-at-a-time guard",
              drewOn == mainId && after.Int("skips", -1) == 0);
        // The count also holds this thread's presents in step 3 before the frames came back to it.
        Check("K1 every present of the second thread while both presented was passed on untouched and counted",
              after.Int("otherthread", -1) >= secondDuring);
    } else {
        // With Smooth Motion seen the frames follow a thread after 50 ms without frames from the other (K7), so with this thread
        // slowed down by the device's lock they may change hands during the overlap; the drawing still takes turns under that
        // lock, which K1's state check below and K6 hold to.
        printf("  with Smooth Motion on the mod drew on %s during the overlap\n", drewOn == mainId ? "this thread only" : "both threads");
    }
    Check("K1 the game's pipeline state on this thread was intact after every present while both presented",
          failuresDuring == 0);
    Check("K2 with this thread quiet for a second, the mod followed the frames to the second thread", movedToSecond);
    Check("K3 and back to this thread once the second stopped", backToMain);
    Check("K4 the worker logged the second thread once, in plain words",
          WaitForModLog(host, "the game's frames also arrive from a second thread", 3000));
    Check("K4 ... and the move to another thread", WaitForModLog(host, "the game's frames now come from another thread", 3000));
    MoveAway(host);
    CheckShot("K5 the panel is still drawn afterwards", Shoot(host, "concurrent"), true);
}

// A whole texture as raw 32-bit pixels, through a staging copy. Empty when it could not be read.
std::vector<uint32_t> ReadTexture(Host& host, ID3D11Texture2D* texture) {
    std::vector<uint32_t> raw;
    D3D11_TEXTURE2D_DESC desc = {};
    texture->GetDesc(&desc);
    const UINT width = desc.Width, height = desc.Height;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    if (FAILED(host.device->CreateTexture2D(&desc, nullptr, &staging))) return raw;
    host.context->CopyResource(staging, texture);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (SUCCEEDED(host.context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        raw.resize(static_cast<size_t>(width) * height);
        for (UINT y = 0; y < height; ++y) {
            memcpy(raw.data() + static_cast<size_t>(y) * width,
                   static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, width * 4);
        }
        host.context->Unmap(staging, 0);
    }
    staging->Release();
    return raw;
}

// The mod behind a driver's layer (fake_layer.h; run 47): the host was handed the layer's object
// instead of its swap chain, renders into the layer's hidden buffer and presents to the layer, and
// the layer's own thread shows every frame twice through the real swap chain. This is NVIDIA
// Smooth Motion as the owner's game runs showed it (2026-11-18), where the panel drawn on the
// driver's presents shimmered. The mod must draw into the game's own frame, on the game's thread,
// and leave the layer's presents alone.
void ScriptLayer(Host& host) {
    Check("Y0 the host's swap chain was answered with the layer's object", FakeLayerGetCounts().made);
    const bool ready = WaitLayout(host, [](const LayoutFile& l) { return l.Int("drawn") == 1 && l.Has("next"); });
    Check("Y1 the panel is drawn with a layer between the game and its frames", ready);
    if (!ready) return;
    const std::string mainId = std::to_string(GetCurrentThreadId());
    const FakeLayerCounts before = FakeLayerGetCounts();
    Pump(host, 120);
    const LayoutFile layout = ReadLayout();
    const FakeLayerCounts after = FakeLayerGetCounts();
    printf("  presents: %ld by the game to the layer, %ld by the layer of the real swap chain; the mod drew on thread "
           "%s (the game's is %s); passed on as another thread's: %d; passed on while the other was drawing: %d\n",
           after.gamePresents, after.realPresents, layout.Text("thread").c_str(), mainId.c_str(),
           layout.Int("otherthread", -1), layout.Int("skips", -1));
    Check("Y2 the mod draws on the game's own thread, in the frame the game hands to the layer",
          layout.Text("thread") == mainId && layout.Int("drawn") == 1);
    Check("Y3 the layer showed every frame of the game twice, from its own thread",
          after.gamePresents - before.gamePresents >= 120 &&
              after.realPresents - before.realPresents == 2 * (after.gamePresents - before.gamePresents));
    Check("Y4 none of the game's frames went without the frame work because the layer was presenting",
          layout.Int("skips", -1) == 0);
    MoveAway(host);
    // The shot reads buffer 0 of the host's swap chain, which is the layer's hidden buffer: the
    // game's own frame. Its last present is not sequenced, so the real swap chain's buffer 0 still
    // holds what the layer copied there and showed.
    CheckShot("Y5 the game's own frame (the layer's hidden buffer) holds the panel", Shoot(host, "layer"), true);
    ID3D11Texture2D* gameFrame = nullptr;
    ID3D11Texture2D* shown = nullptr;
    IDXGISwapChain* real = FakeLayerRealChain();
    long long different = -1;
    size_t pixels = 0;
    if (real && SUCCEEDED(host.chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&gameFrame))) &&
        SUCCEEDED(real->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&shown)))) {
        const std::vector<uint32_t> a = ReadTexture(host, gameFrame);
        const std::vector<uint32_t> b = ReadTexture(host, shown);
        if (!a.empty() && a.size() == b.size()) {
            pixels = a.size();
            different = 0;
            for (size_t i = 0; i < a.size(); ++i) {
                if (a[i] != b[i]) ++different;
            }
        }
    }
    if (gameFrame) gameFrame->Release();
    if (shown) shown->Release();
    printf("  the frame the layer showed against the game's own: %lld of %zu pixels differ\n", different, pixels);
    Check("Y6 what the layer showed is the game's frame with the panel in it, and nothing was drawn on top",
          different == 0 && pixels > 0);
    ID3D11Multithread* protect = nullptr;
    BOOL lockOn = TRUE;
    if (SUCCEEDED(host.context->QueryInterface(__uuidof(ID3D11Multithread), reinterpret_cast<void**>(&protect)))) {
        lockOn = protect->GetMultithreadProtected();
        protect->Release();
    }
    Check("Y7 Direct3D's own lock was left off: the mod takes no turns when it draws in the game's frame", !lockOn);
    printf("probe calls recorded: %d\n", ReadLayout().Int("probe", 0));
    printf("thread ids: this %s\n", mainId.c_str());
    if (ReadLayout().Int("probe", 0) > 0) {
        // A probe block that covers the layer's presents (the test asks for one every 2 s).
        WaitForModLog(host, "present probe: called from testhost.exe", 8000,
                      "shown by the layer below with the panel already in it");
    }
    Check("Y8 the worker says where the panel is drawn",
          WaitForModLog(host, "the game's own frames reach the mod through another program's layer", 3000));
}

// ---- the meters (runs 49-52) ---------------------------------------------------------------------------------
//
// The pixel test skin (tools\testhost\meters\test_skin.h) is drawn by the mod through the panel's frame
// from the demo drive frozen at RACING_MASTER_MOD_TEST_DEMO_TIME. The host reads the finished frame
// back and checks what the skin must look like for exactly those numbers: the needle's direction, how far
// the bars are filled, which digits (as colours) stand in which places, where the skin sits and how big it is.

struct Rgb8 {
    int r = 0, g = 0, b = 0;
};

// The frame as the game would show it, after the mod drew on it (the host's read-back rule).
bool ReadScreen(Host& host, int* width, int* height, std::vector<Rgb8>* pixels) {
    PanelFrame(host, 0);
    PanelFrame(host, DXGI_PRESENT_DO_NOT_SEQUENCE);
    ID3D11Texture2D* buffer = nullptr;
    if (FAILED(host.chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer)))) return false;
    D3D11_TEXTURE2D_DESC desc = {};
    buffer->GetDesc(&desc);
    const std::vector<uint32_t> raw = ReadTexture(host, buffer);
    buffer->Release();
    if (raw.empty()) return false;
    *width = static_cast<int>(desc.Width);
    *height = static_cast<int>(desc.Height);
    pixels->assign(raw.size(), Rgb8());
    const bool r10 = desc.Format == DXGI_FORMAT_R10G10B10A2_UNORM;
    for (size_t i = 0; i < raw.size(); ++i) {
        const uint32_t v = raw[i];
        Rgb8& p = (*pixels)[i];
        if (r10) {
            p.r = static_cast<int>(((v & 1023) * 255 + 511) / 1023);
            p.g = static_cast<int>((((v >> 10) & 1023) * 255 + 511) / 1023);
            p.b = static_cast<int>((((v >> 20) & 1023) * 255 + 511) / 1023);
        } else {
            p.b = static_cast<int>(v & 255);
            p.g = static_cast<int>((v >> 8) & 255);
            p.r = static_cast<int>((v >> 16) & 255);
        }
    }
    return true;
}

bool Near(const Rgb8& p, int r, int g, int b, int tolerance = 3) {
    return std::abs(p.r - r) <= tolerance && std::abs(p.g - g) <= tolerance && std::abs(p.b - b) <= tolerance;
}

std::string EnvText(const char* name, const char* fallback) {
    char text[64] = "";
    const DWORD n = GetEnvironmentVariableA(name, text, sizeof(text));
    return n > 0 && n < sizeof(text) ? std::string(text) : std::string(fallback);
}

void ScriptMeters(Host& host) {
    const std::string expect = EnvText("RACING_MASTER_MOD_TEST_METERS_EXPECT", "good");
    const double demoTime = atof(EnvText("RACING_MASTER_MOD_TEST_DEMO_TIME", "20").c_str());
    const double scale = atof(EnvText("RACING_MASTER_MOD_TEST_METERS_SCALE", "100").c_str()) / 100.0;
    const std::string corner = EnvText("RACING_MASTER_MOD_TEST_METERS_CORNER", "top-left");
    const double margin = atof(EnvText("RACING_MASTER_MOD_TEST_METERS_MARGIN", "0").c_str());

    int width = 0, height = 0;
    std::vector<Rgb8> screen;
    if (expect == "perf") {
        // The cost of the frame with the meters on or off: how long a present takes on average over 3 s, the
        // host's own drawing and checks included (the same in every run, so only the difference means anything).
        Pump(host, 120);
        LARGE_INTEGER frequency, start, now;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        long frames = 0;
        do {
            PanelFrame(host, 0);
            ++frames;
            QueryPerformanceCounter(&now);
        } while ((now.QuadPart - start.QuadPart) * 1000 < 3000 * frequency.QuadPart);
        const double ms = static_cast<double>(now.QuadPart - start.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart);
        printf("  perf: %ld frames in %.0f ms: %.4f ms per frame\n", frames, ms, ms / static_cast<double>(frames));
        Check("Z0 the frame time was measured", frames > 100);
        return;
    }
    if (expect == "search") {
        // Run 56f: the stand-in layer sits on top of the mod's watch, so the mod draws on the frames the layer shows and its log-only
        // layer search looks for the stand-in in memory. The host only keeps presenting long enough for the search, then says which
        // object it was handed; the script compares that with the log.
        const ULONGLONG until = GetTickCount64() + 12000;
        while (GetTickCount64() < until) Pump(host, 10);
        printf("  the stand-in object the host was handed: %p; the real swap chain behind it: %p\n", FakeLayerObject(),
               static_cast<void*>(FakeLayerRealChain()));
        Check("Z0 the host was handed the stand-in layer's object, and the layer presented the real swap chain",
              FakeLayerObject() != nullptr && FakeLayerGetCounts().realPresents > 0);
        return;
    }
    if (expect == "shot") {
        // Whatever the mod draws, saved as a PNG for a person to look at (the sample skins). The frames
        // pumped first give the skin time to load and appear.
        Pump(host, 90);
        const std::string shotName = EnvText("RACING_MASTER_MOD_TEST_METERS_SHOT", "meters");
        const ShotResult shot = Shoot(host, shotName.c_str());
        printf("  screenshot %s: %s\n", shotName.c_str(), shot.saved ? "saved" : "NOT saved");
        Check("Z0 a screenshot of the meters was saved", shot.saved);
        // And something was drawn: pixels that are not the host's own background.
        long long drawn = -1;
        if (ReadScreen(host, &width, &height, &screen)) {
            drawn = 0;
            for (const Rgb8& p : screen) {
                if (!Near(p, 115, 115, 115, 4)) ++drawn;
            }
        }
        printf("  pixels drawn over the background: %lld\n", drawn);
        Check("Z1 the skin drew a good many pixels over the host's background (more than 5,000)", drawn > 5000);
        return;
    }
    if (expect != "good") {
        // Nothing may be drawn at all: every pixel is the host's own background.
        Pump(host, 60);
        const bool read = ReadScreen(host, &width, &height, &screen);
        long long different = -1;
        if (read) {
            different = 0;
            for (const Rgb8& p : screen) {
                if (!Near(p, screen[0].r, screen[0].g, screen[0].b, 2)) ++different;
            }
        }
        printf("  pixels that are not the host's background: %lld\n", different);
        Check("Z0 nothing of the meters is drawn (every pixel is the game's own background)", read && different == 0);
        return;
    }

    // The skin's place on the screen, and where a point of the skin lands.
    const double w = testskin::kWidth * scale, h = testskin::kHeight * scale;
    const meters::Reading reading = meters::DemoReading(demoTime);
    double originX = margin, originY = margin;
    bool ready = false;
    for (int attempt = 0; attempt < 400 && !ready; ++attempt) {
        if (!ReadScreen(host, &width, &height, &screen)) continue;
        const bool right = corner.find("right") != std::string::npos;
        originX = right ? width - margin - w : margin;
        originY = corner.find("bottom") != std::string::npos ? height - margin - h : margin;
        const int px = static_cast<int>(originX + (testskin::kWidth - 10) * scale);
        const int py = static_cast<int>(originY + (testskin::kHeight - 10) * scale);
        ready = px >= 0 && py >= 0 && px < width && py < height &&
                Near(screen[static_cast<size_t>(py) * width + px], testskin::kBgR, testskin::kBgG, testskin::kBgB);
        if (!ready) Pump(host, 2);
    }
    Check("Z0 the skin appears on the frame within a few seconds of the panel being ready", ready);
    if (!ready) return;
    auto pixel = [&](double x, double y) {
        const int px = static_cast<int>(std::lround(originX + x * scale));
        const int py = static_cast<int>(std::lround(originY + y * scale));
        if (px < 0 || py < 0 || px >= width || py >= height) return Rgb8{-100, -100, -100};
        return screen[static_cast<size_t>(py) * width + px];
    };
    printf("  skin at %.0f,%.0f, scale %.2f; demo %.1f s: speed %.2f km/h, rpm %.3f, gear %d\n", originX, originY, scale,
           demoTime, static_cast<double>(reading.speedKph), static_cast<double>(reading.rpmFraction), reading.gear);

    using namespace testskin;
    Check("Z1 the skin's own background fills its area and the face sits on it",
          Near(pixel(390, 290), kBgR, kBgG, kBgB) && Near(pixel(6, 196), kFaceR, kFaceG, kFaceB) &&
              Near(pixel(300, 150), kBgR, kBgG, kBgB));
    // Beside the skin the frame is untouched: the host's grey. Sampled on the right and, when there is room, to the left.
    const Rgb8 grey{115, 115, 115};   // kPanelClearColour (0.45) as the 8-bit value the frame holds
    // A point beyond the screen's edge reads as -100: nothing to check there.
    auto greyOrOffScreen = [&](double x, double y) {
        const Rgb8 p = pixel(x, y);
        return p.r == -100 || Near(p, grey.r, grey.g, grey.b, 4);
    };
    const bool outside = greyOrOffScreen(kWidth + 6, 20) && greyOrOffScreen(-6, 20) && greyOrOffScreen(20, -6) &&
                         greyOrOffScreen(20, kHeight + 6) && greyOrOffScreen(kWidth + 6, kHeight + 6);
    Check("Z2 nothing is drawn beside the skin's area", outside);

    // The needle points along the angle the demo's speed asks for, from the centre, and not the other way.
    const double speedShare = std::min(1.0, static_cast<double>(reading.speedKph) / kMaxSpeed);
    const double angle = (kMinAngle + (kMaxAngle - kMinAngle) * speedShare) * 3.14159265358979 / 180.0;
    const double dx = std::sin(angle), dy = -std::cos(angle);
    bool along = true, opposite = true, beside = true;
    for (int r : {20, 40, 60, 80}) {
        along = along && Near(pixel(kCentreX + dx * r, kCentreY + dy * r), kNeedleR, kNeedleG, kNeedleB);
        opposite = opposite && Near(pixel(kCentreX - dx * r, kCentreY - dy * r), kFaceR, kFaceG, kFaceB);
        beside = beside && Near(pixel(kCentreX + dx * r - dy * 12, kCentreY + dy * r + dx * 12), kFaceR, kFaceG, kFaceB);
    }
    const bool endsAt90 = !Near(pixel(kCentreX + dx * 96, kCentreY + dy * 96), kNeedleR, kNeedleG, kNeedleB);
    printf("  needle angle %.1f degrees from straight up, clockwise\n", angle * 180.0 / 3.14159265358979);
    Check("Z3 the needle lies along the angle the speed asks for (clockwise from straight up)", along);
    Check("Z4 nothing of the needle is on the opposite side, beside it, or past its length", opposite && beside && endsAt90);

    // The bars: how far they are filled.
    const int tachoEdge = static_cast<int>(kTachoWidth * reading.rpmFraction);
    // The strip at the left (10 px) shows when the picture is clipped, not squashed; the right part of the picture
    // (not the left) is what shows next to it.
    const bool tacho = Near(pixel(tachoEdge - 6, kTachoY + 10), kTachoR, kTachoG, kTachoB) &&
                       Near(pixel(tachoEdge + 6, kTachoY + 10), kBgR, kBgG, kBgB) &&
                       Near(pixel(5, kTachoY + 10), kTachoStripR, kTachoStripG, kTachoStripB) &&
                       Near(pixel(15, kTachoY + 10), kTachoR, kTachoG, kTachoB);
    printf("  rpm bar edge at %d\n", tachoEdge);
    Check("Z5 the rpm bar is filled from the left as far as the rpm says", tacho);
    const int vTop = kVBarY + kVBarHeight - static_cast<int>(kVBarHeight * speedShare);
    // A near-empty bar (a few pixels) is checked only for what it must not show: yellow ten pixels above the bottom.
    const bool vbar = speedShare < 0.1 ? Near(pixel(kVBarX + 10, kVBarY + kVBarHeight - 12), kBgR, kBgG, kBgB)
                                       : Near(pixel(kVBarX + 10, vTop + 6), kVBarR, kVBarG, kVBarB) &&
                                             Near(pixel(kVBarX + 10, vTop - 6), kBgR, kBgG, kBgB) &&
                                             Near(pixel(kVBarX + 10, kVBarY + kVBarHeight - 4), kVBarStripR, kVBarStripG, kVBarStripB) &&
                                             Near(pixel(kVBarX + 10, kVBarY + kVBarHeight - 15), kVBarR, kVBarG, kVBarB);
    printf("  speed bar top at %d\n", vTop);
    Check("Z6 the speed bar is filled from the bottom as far as the speed says", vbar);

    // Digits: each place is a colour; a leading zero place is blank (the skin's background). The speed drops its fraction, as the game's own number does.
    const int number = static_cast<int>(reading.speedKph + 0.001f);
    bool digits = true;
    int power = 1;
    for (int place = 0; place < 3; ++place) {
        const double x = kSpeedX + (2 - place) * (kCellWidth + kCellSpacing) + kCellWidth / 2.0;
        const double y = kSpeedY + kCellHeight / 2.0;
        const bool leading = place > 0 && number < power;
        int r, g, b;
        if (leading) {
            r = kBgR; g = kBgG; b = kBgB;
        } else {
            DigitColour((number / power) % 10, &r, &g, &b);
        }
        digits = digits && Near(pixel(x, y), r, g, b);
        power *= 10;
    }
    printf("  speed shown as %d\n", number);
    Check("Z7 the speed digits show the speed, right-aligned, with blank places in front", digits);
    int gr, gg, gb;
    DigitColour(reading.gear > 0 ? reading.gear : 10, &gr, &gg, &gb);
    printf("  gear shown as %d\n", reading.gear);
    Check("Z8 the gear digit shows the gear (N when it is 0)",
          Near(pixel(kGearX + kCellWidth / 2.0, kGearY + kCellHeight / 2.0), gr, gg, gb));

    // The tachometer in rpm: the needle shows the bar's fill times the rev limit the run gave, on a 0 to 9000 scale.
    const double revLimit = atof(EnvText("RACING_MASTER_MOD_TEST_METERS_REVLIMIT", "8000").c_str());
    const double rpm = reading.rpmFraction * revLimit;
    const double rAngle = (kRDialMinAngle + (kRDialMaxAngle - kRDialMinAngle) * std::min(1.0, rpm / kRDialMax)) *
                          3.14159265358979 / 180.0;
    const double rdx = std::sin(rAngle), rdy = -std::cos(rAngle);
    bool rAlong = true, rOpposite = true;
    for (int r : {8, 16, 24, 32}) {
        rAlong = rAlong && Near(pixel(kRDialX + rdx * r, kRDialY + rdy * r), kRNeedleR, kRNeedleG, kRNeedleB);
        rOpposite = rOpposite && Near(pixel(kRDialX - rdx * r, kRDialY - rdy * r), kBgR, kBgG, kBgB);
    }
    printf("  rpm %.0f (fill %.3f x limit %.0f): needle at %.1f degrees\n", rpm, static_cast<double>(reading.rpmFraction),
           revLimit, rAngle * 180.0 / 3.14159265358979);
    Check("Z9 the rpm dial's needle points where the bar's fill times the rev limit says, on a scale of real rpm",
          rAlong && rOpposite);

    // The zone: an arc from 1000 rpm below the limit up to it, on that same scale, and nowhere else.
    auto zoneAt = [&](double rpmValue, double radius) {
        const double a = (kRDialMinAngle + (kRDialMaxAngle - kRDialMinAngle) * std::min(1.0, rpmValue / kRDialMax)) *
                         3.14159265358979 / 180.0;
        return pixel(kRDialX + std::sin(a) * radius, kRDialY - std::cos(a) * radius);
    };
    const double middleRadius = kZoneRadius - kZoneThickness / 2.0;
    const bool zoneIn = Near(zoneAt(revLimit - 500.0, middleRadius), kZoneR, kZoneG, kZoneB) &&
                        Near(zoneAt(revLimit - 900.0, middleRadius), kZoneR, kZoneG, kZoneB) &&
                        Near(zoneAt(revLimit - 100.0, middleRadius), kZoneR, kZoneG, kZoneB);
    const bool zoneOut = !Near(zoneAt(revLimit - 1300.0, middleRadius), kZoneR, kZoneG, kZoneB) &&
                         !Near(zoneAt(revLimit + 350.0, middleRadius), kZoneR, kZoneG, kZoneB) &&
                         !Near(zoneAt(revLimit - 500.0, kZoneRadius - kZoneThickness - 6.0), kZoneR, kZoneG, kZoneB) &&
                         !Near(zoneAt(revLimit - 500.0, kZoneRadius + 6.0), kZoneR, kZoneG, kZoneB);
    Check("Z10 the zone covers the last 1000 rpm up to the rev limit on the dial, and not the scale before or after it",
          zoneIn && zoneOut);
}

void RunPanel(Host& host, const char* outputFolder, int seconds, const char* script, const char* name) {
    // The mod notes every swap chain made after its start (the game makes its own seconds after
    // the mod has loaded). The host is quicker than a game, so it waits for the mod to say so.
    for (int i = 0; i < 300 && !ModLogContains("watch: swap chains are watched"); ++i) {
        Sleep(10);
    }
    host.chain = CreateChain(host, host.window, kGameLayout);
    if (!host.chain || !AcquireBackBuffer(host) || !CreateGameState(host)) {
        g_allPassed = false;
        return;
    }
    host.format = kGameLayout.format;
    g_clearColour = kPanelClearColour;
    // RACING_MASTER_MOD_TEST_CLEAR=<0..255>: the grey of the host's background, so that a skin can be rendered
    // over black and over white and laid over a real screenshot afterwards (a mock; never used by the suite).
    static FLOAT s_clear[4] = {0.45f, 0.45f, 0.45f, 1.0f};
    char clearText[16] = "";
    if (GetEnvironmentVariableA("RACING_MASTER_MOD_TEST_CLEAR", clearText, sizeof(clearText)) > 0) {
        s_clear[0] = s_clear[1] = s_clear[2] = static_cast<float>(atoi(clearText)) / 255.0f;
        g_clearColour = s_clear;
    }
    g_panelHost = &host;
    wchar_t folder[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, outputFolder, -1, folder, MAX_PATH);
    g_screensFolder = std::wstring(folder) + L"\\screens";
    CreateDirectoryW(g_screensFolder.c_str(), nullptr);
    if (!PanelReady(host, seconds)) {
        Check("the panel started (test-layout.txt appeared)", false);
    } else {
        const std::string what = script;
        if (what == "shots") ScriptShots(host, name ? name : "panel");
        else if (what == "shot1") ScriptShot1(host, name ? name : "panel");
        else if (what == "resize") ScriptResize(host);
        else if (what == "fault") ScriptFault(host);
        else if (what == "input") ScriptInput(host);
        else if (what == "integrated") ScriptIntegrated(host);
        else if (what == "extras") ScriptExtras(host);
        else if (what == "other-real") ScriptOtherReal(host);
        else if (what == "panel-off") ScriptPanelOff(host);
        else if (what == "concurrent") ScriptConcurrent(host);
        else if (what == "layer") ScriptLayer(host);
        else if (what == "meters") ScriptMeters(host);
        else Check("known panel script", false);
    }
    printf("  game pipeline state checked after %d presents, %d differed\n", g_stateChecks, g_stateFailures);
    if (strcmp(script, "fault") != 0) {
        Check("P1 the game's pipeline state is unchanged after every present with the panel", g_stateFailures == 0);
    }
    ReleaseBackBuffer(host);
}

DWORD WINAPI RenderThread(LPVOID param) {
    auto* job = static_cast<RenderJob*>(param);
    Host& host = *job->host;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // PNG writing (Windows Imaging Component)
    if (CreateDeviceAndFactory(host)) {
        if (strcmp(job->mode, "panel") == 0) {
            RunPanel(host, job->outputFolder, job->seconds, job->script, job->name);
        } else if (strcmp(job->mode, "game") == 0) {
            RunGameChecks(host, job->outputFolder, job->seconds);
        } else if (strcmp(job->mode, "legacy") == 0) {
            RunLegacyCheck(host, job->seconds);
        } else {
            RunQuick(host, job->seconds);
        }
    } else {
        g_allPassed = false;
    }
    if (host.chain) host.chain->Release();
    if (host.factory) host.factory->Release();
    if (host.context) host.context->Release();
    if (host.device) host.device->Release();
    InterlockedExchange(&job->done, 1);
    return 0;
}

HWND MakeHiddenWindow(const wchar_t* className, int width, int height) {
    // Created without WS_VISIBLE and never shown.
    return CreateWindowExW(0, className, L"Racing Master Mod test host", WS_OVERLAPPEDWINDOW, 0, 0, width, height,
                           nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}


// ---- media mode ------------------------------------------------------------------------------------

// True when the mod's log in this run's LOCALAPPDATA contains the text and, when `sameLine` is
// given, that text too later on the same line. The mod keeps the file open for writing and allows
// reading.
bool ModLogContains(const char* text, const char* sameLine) {
    wchar_t path[MAX_PATH] = L"";
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 40) return false;
    lstrcatW(path, L"\\RacingMasterMod\\mod.log");
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    std::vector<char> data(1 << 20);
    DWORD read = 0;
    const BOOL ok = ReadFile(file, data.data(), static_cast<DWORD>(data.size() - 1), &read, nullptr);
    CloseHandle(file);
    if (!ok) return false;
    data[read] = '\0';
    for (const char* at = strstr(data.data(), text); at; at = strstr(at + 1, text)) {
        if (!sameLine) return true;
        const char* also = strstr(at, sameLine);
        const char* lineEnd = strchr(at, '\n');
        if (also && (!lineEnd || also < lineEnd)) return true;
    }
    return false;
}

void PumpMessages() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        DispatchMessageW(&message);
    }
}

// The fake player lives on this (main) thread, which pumps its messages; nothing is rendered.
int RunMedia(const char* scenario, int seconds, bool forwardingOk, bool standInOk) {
    fake_player::Behaviour behaviour = fake_player::Behaviour::ApplyAll;
    bool late = false;
    if (strcmp(scenario, "ignore-pause") == 0) behaviour = fake_player::Behaviour::IgnorePause;
    else if (strcmp(scenario, "no-repeat") == 0) behaviour = fake_player::Behaviour::NoRepeatNoNext;
    else if (strcmp(scenario, "vanish") == 0) behaviour = fake_player::Behaviour::VanishOnPause;
    else if (strcmp(scenario, "late") == 0) late = true;
    else if (strcmp(scenario, "basic") != 0 && strcmp(scenario, "guard") != 0 && strcmp(scenario, "lifecycle") != 0) {
        printf("unknown media scenario %s\n", scenario);
        return 2;
    }

    // Before any window: the process app id and this thread's COM apartment.
    if (!fake_player::PrepareProcess()) return 1;

    // A window the size of the game's, so the mod's start-up finds "the game window" as usual.
    WNDCLASSEXW windowClass = {sizeof(windowClass)};
    windowClass.lpfnWndProc = DefWindowProcW;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"RacingMasterModTestHost";
    RegisterClassExW(&windowClass);
    const HWND window = MakeHiddenWindow(windowClass.lpszClassName, 2558, 1360);

    const ULONGLONG start = GetTickCount64();
    bool published = false;
    if (!late) {
        published = fake_player::Start(behaviour);
        printf("fake player published at start: %s\n", published ? "yes" : "no");
    }
    bool finished = false;
    ULONGLONG lastLook = 0;
    while (GetTickCount64() - start < static_cast<ULONGLONG>(seconds) * 1000) {
        PumpMessages();
        const ULONGLONG now = GetTickCount64();
        if (late && !published && now - start >= 2000) {
            published = fake_player::Start(behaviour);
            printf("fake player published after %llu ms: %s\n", now - start, published ? "yes" : "no");
        }
        if (now - lastLook >= 100) {
            lastLook = now;
            if (ModLogContains("music apps test: finished")) {
                finished = true;
                break;
            }
        }
        Sleep(5);
    }
    // Apply anything still queued before reporting.
    const ULONGLONG settle = GetTickCount64();
    while (GetTickCount64() - settle < 200) {
        PumpMessages();
        Sleep(5);
    }
    printf("fake player received: %s\n", fake_player::Received()[0] ? fake_player::Received() : "nothing");
    printf("fake player state at the end: %s\n", fake_player::StatusWord());
    printf("mod test script finished: %s (after %llu ms)\n", finished ? "yes" : "no", GetTickCount64() - start);
    fake_player::Stop();
    DestroyWindow(window);
    fake_player::FinishProcess();

    const bool ok = forwardingOk && standInOk && published && finished;
    printf("result: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    if (argc < 3) {
        printf("usage: testhost.exe <game|legacy|quick|panel> <output folder> [seconds] [panel script] [name]\n"
               "       testhost.exe media <output folder> <seconds> <scenario>\n");
        return 2;
    }
    const char* mode = argv[1];
    if (strcmp(mode, "game") != 0 && strcmp(mode, "legacy") != 0 && strcmp(mode, "quick") != 0 &&
        strcmp(mode, "media") != 0 && strcmp(mode, "panel") != 0) {
        printf("unknown mode %s\n", mode);
        return 2;
    }
    const int seconds = argc > 3 ? atoi(argv[3]) : 6;

    // Run 55: the stand-in for the game's memory, holding the car the demo drive has at RACING_MASTER_MOD_TEST_DEMO_TIME,
    // so the mod's reader (not the demo) must produce the numbers the skin shows.
    if (EnvText("RACING_MASTER_MOD_TEST_FAKE_GAME", "") == "1") {
        mtr::BuildFakeGame();
        const meters::Reading r = meters::DemoReading(atof(EnvText("RACING_MASTER_MOD_TEST_DEMO_TIME", "20").c_str()));
        mtr::FakeCar car;
        car.speedKph = r.speedKph;
        car.revLimitRpm = 8000.0f;
        car.rpm = r.rpmFraction * car.revLimitRpm;
        car.rawGear = r.gear;
        mtr::SetFakePlayerCar(car);
        // A moving car's numbers never stand perfectly still (the mod treats that as the game being paused), so the stand-in's change by a hair
        // every few milliseconds, too little to change the digits the skin shows. They step through 100 values (0.8 s) rather than flip between
        // two: the reader samples about every 8.3 ms, and with two values 8 ms apart it sometimes kept seeing the same one for 400 ms, took the
        // game for paused and hid the skin (runs 55 and 55b failed that way once each on 2026-12-13).
        static mtr::FakeCar s_driven;
        s_driven = car;
        CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            for (unsigned n = 0;; ++n) {
                mtr::FakeCar c = s_driven;
                c.speedKph += static_cast<float>(n % 100) * 0.001f;
                c.rpm += static_cast<float>(n % 100) * 0.05f;
                mtr::SetFakePlayerCar(c);
                Sleep(8);
            }
        }, nullptr, 0, nullptr);
    }

    const bool forwardingOk = CheckForwarding();
    const bool standInOk = CheckStandInInUse();

    if (strcmp(mode, "media") == 0) {
        return RunMedia(argc > 4 ? argv[4] : "basic", seconds, forwardingOk, standInOk);
    }

    WNDCLASSEXW windowClass = {sizeof(windowClass)};
    windowClass.lpfnWndProc = HostWndProc;   // counts what reaches "the game" past the mod's window procedure
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"RacingMasterModTestHost";
    RegisterClassExW(&windowClass);

    // Panel mode with the real "Other app": the silent fake player lives on this thread, which
    // pumps the windows' messages anyway. Prepared before any window, as in media mode.
    wchar_t fakeFlag[8] = L"";
    const bool withFakePlayer = strcmp(mode, "panel") == 0 &&
                                GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_FAKE_PLAYER", fakeFlag, 8) == 1 &&
                                fakeFlag[0] == L'1';
    if (withFakePlayer && !fake_player::PrepareProcess()) return 1;

    Host host;
    const Layout& layout = strcmp(mode, "legacy") == 0 ? kLegacyLayout : kGameLayout;
    host.window = MakeHiddenWindow(windowClass.lpszClassName, static_cast<int>(layout.width),
                                   static_cast<int>(layout.height));
    host.secondWindow = MakeHiddenWindow(windowClass.lpszClassName, 800, 600);

    // Run 47: a stand-in for a driver's layer (fake_layer.h) goes into DXGI's factory table before
    // the mod's own watch on it; the mod waits for the gate until then. Run 56f (RACING_MASTER_MOD_TEST_LAYER=hidden):
    // the stand-in goes on top of the mod's watch instead, as NVIDIA's does in the owner's game, so the mod never sees it made.
    wchar_t layerFlag[8] = L"";
    const DWORD layerLength = strcmp(mode, "panel") == 0 ? GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_LAYER", layerFlag, 8) : 0;
    if (layerLength == 1 && layerFlag[0] == L'1') {
        printf("stand-in layer in DXGI's factory table: %s\n", FakeLayerInstall(host.window, false) ? "yes" : "no");
    } else if (layerLength == 6 && wcscmp(layerFlag, L"hidden") == 0) {
        printf("stand-in layer on top of the mod's watch: %s\n", FakeLayerInstall(host.window, true) ? "yes" : "no");
    }
    wchar_t gate[128] = L"";
    const DWORD gateLength = GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_CREATION_GATE", gate, 128);
    if (gateLength > 0 && gateLength < 128) {
        const HANDLE open = CreateEventW(nullptr, TRUE, FALSE, gate);
        if (open) SetEvent(open);   // kept until the process ends: the mod may open it later
    }

    if (withFakePlayer) {
        printf("fake player published at start: %s\n", fake_player::Start(fake_player::Behaviour::ApplyAll) ? "yes" : "no");
    }

    // Direct3D runs on a worker thread, as the engine's render thread does; this thread owns the
    // windows and pumps their messages.
    RenderJob job = {&host, mode, argv[2], seconds, argc > 4 ? argv[4] : "", argc > 5 ? argv[5] : nullptr, 0};
    const HANDLE thread = CreateThread(nullptr, 0, RenderThread, &job, 0, nullptr);
    while (!job.done) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
        Sleep(2);
    }
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    DestroyWindow(host.secondWindow);
    if (strcmp(mode, "panel") != 0) {
        DestroyWindow(host.window);
    } else {
        // Closed the way a player closes a window: WM_CLOSE, which the host's procedure turns into
        // DestroyWindow. With the mod's window procedure (mode=on) the music is stopped and saved
        // before SendMessage returns; minimal mode (mode=keys) has none, and the worker's window watch notices
        // the window gone within about a second and a half.
        const ULONGLONG closing = GetTickCount64();
        SendMessageW(host.window, WM_CLOSE, 0, 0);
        const bool savedBeforeGone = ModLogContains("music: stopped and saved");
        printf("window closed after %llu ms; music stopped and saved before the window was gone: %s\n",
               GetTickCount64() - closing, savedBeforeGone ? "yes" : "no");
        wchar_t exitFlag[8] = L"";
        if (GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_EXIT_AFTER_CLOSE", exitFlag, 8) == 1 && exitFlag[0] == L'1') {
            // As a game that ends its process the moment its window is gone: nothing more runs.
            const bool ok = forwardingOk && standInOk && g_allPassed;
            printf("ending the process straight after the close\nresult: %s\n", ok ? "PASS" : "FAIL");
            TerminateProcess(GetCurrentProcess(), ok ? 0 : 1);
        }
        const ULONGLONG end = GetTickCount64() + 10000;
        while (!ModLogContains("music: stopped and saved") && GetTickCount64() < end) {
            PumpMessages();   // the fake player, when there is one, answers on this thread
            Sleep(50);
        }
        printf("music stopped and saved after the window closed: %s\n",
               ModLogContains("music: stopped and saved") ? "yes" : "no");
    }
    if (withFakePlayer) {
        PumpMessages();
        printf("fake player received: %s\n", fake_player::Received()[0] ? fake_player::Received() : "nothing");
        fake_player::Stop();
        fake_player::FinishProcess();
    }

    const bool ok = forwardingOk && standInOk && (strcmp(mode, "quick") == 0 || g_allPassed);
    printf("result: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
