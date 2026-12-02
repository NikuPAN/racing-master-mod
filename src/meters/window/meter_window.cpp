#include "meter_window.h"

#include "../meters.h"
#include "../skin_draw.h"

#include "../../core/log.h"
#include "../../core/settings.h"
#include "../../core/worker.h"
#include "../../music/panel/imgui_errors.h"
#if !defined(RMM_HUD_ONLY)
#include "../../music/panel/overlay.h"
#endif

#include <windows.h>

#include <delayimp.h>

#include <d3d11.h>

#include "imgui.h"
#include "imgui_impl_dx11.h"

#include <cstdint>
#include <cstring>

namespace {

// gdi32 is not delay-loaded by the mod (the build allows kernel32 as the only static import, user32 and a few more delay-loaded): the
// five functions the layered window needs are looked up here.
struct Gdi {
    HDC(WINAPI* createCompatibleDC)(HDC);
    HBITMAP(WINAPI* createDIBSection)(HDC, const BITMAPINFO*, UINT, VOID**, HANDLE, DWORD);
    HGDIOBJ(WINAPI* selectObject)(HDC, HGDIOBJ);
    BOOL(WINAPI* deleteDC)(HDC);
    BOOL(WINAPI* deleteObject)(HGDIOBJ);
};

struct State {
    MeterSettings settings;
    bool testHost = false;
    HWND window = nullptr;
    HWND game = nullptr;
    Gdi gdi = {};
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    ID3D11Texture2D* target = nullptr;
    ID3D11RenderTargetView* targetView = nullptr;
    ID3D11Texture2D* staging = nullptr;
    HDC memoryDc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    uint8_t* bits = nullptr;
    int width = 0, height = 0;
    ImGuiContext* imgui = nullptr;
    bool shown = false;
    bool dead = false;
    bool announced = false;
    unsigned long long topCheckAt = 0;   // when the skin's place in the window order was last looked at
    int topLines = 0;
    LARGE_INTEGER lastFrame = {};
    LARGE_INTEGER frequency = {};
    unsigned frames = 0;
    // What the thread costs, logged every 30 s (and once after 5 s): frames drawn, the average and the largest time a frame's work took.
    unsigned long long reportAt = 0;
    unsigned long long reportSince = 0;
    unsigned reportFrames = 0;
    double reportWorkMs = 0.0, reportWorstMs = 0.0;
    unsigned long long reportWakes = 0;
    wchar_t shotPath[MAX_PATH] = L"";
    bool shotDone = false;
    bool keyWasDown[5] = {};   // the hotkeys' letters S, G, B, T, P: held at the last look, so a held key acts once
};

// The hotkeys: Ctrl+Shift and a letter, only while the game's window is in front. The keyboard is looked at, not hooked: GetAsyncKeyState is asked for six keys
// each time the window's thread wakes, and nothing is intercepted (the game still gets the keys). Not in the test host, which never receives real keys.
void PollHotkeys(State* s) {
    if (!s->settings.hotkeys || s->testHost) return;
    static const int letters[5] = {'S', 'G', 'B', 'T', 'P'};
    const bool front = s->game && GetForegroundWindow() == s->game;
    const bool modifiers = front && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000);
    for (int i = 0; i < 5; ++i) {
        const bool down = modifiers && (GetAsyncKeyState(letters[i]) & 0x8000);
        if (down && !s->keyWasDown[i]) {
            if (i == 0) MetersSwitchSkin();
            else MetersToggleGroup(static_cast<char>(letters[i]));
        }
        s->keyWasDown[i] = down;
    }
}

LRESULT CALLBACK MeterWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;   // every click goes to what is below
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        default:
            return DefWindowProcW(window, message, wParam, lParam);
    }
}

bool LoadGdi(Gdi* gdi) {
    HMODULE module = LoadLibraryW(L"gdi32.dll");
    if (!module) return false;
    gdi->createCompatibleDC = reinterpret_cast<decltype(gdi->createCompatibleDC)>(GetProcAddress(module, "CreateCompatibleDC"));
    gdi->createDIBSection = reinterpret_cast<decltype(gdi->createDIBSection)>(GetProcAddress(module, "CreateDIBSection"));
    gdi->selectObject = reinterpret_cast<decltype(gdi->selectObject)>(GetProcAddress(module, "SelectObject"));
    gdi->deleteDC = reinterpret_cast<decltype(gdi->deleteDC)>(GetProcAddress(module, "DeleteDC"));
    gdi->deleteObject = reinterpret_cast<decltype(gdi->deleteObject)>(GetProcAddress(module, "DeleteObject"));
    return gdi->createCompatibleDC && gdi->createDIBSection && gdi->selectObject && gdi->deleteDC && gdi->deleteObject;
}

bool CreateDevice(State* s) {
    HMODULE module = LoadLibraryW(L"d3d11.dll");
    if (!module) return false;
    PFN_D3D11_CREATE_DEVICE create = reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(module, "D3D11CreateDevice"));
    if (!create) return false;
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_SINGLETHREADED;
    HRESULT hr = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &s->device, &level, &s->context);
    if (FAILED(hr)) {
        Log("meters window: Direct3D 11 could not make a device of its own (error 0x%08lx), so there is no meter window", static_cast<unsigned long>(hr));
        return false;
    }
    return true;
}

void ReleaseSizeResources(State* s) {
    if (s->targetView) { s->targetView->Release(); s->targetView = nullptr; }
    if (s->target) { s->target->Release(); s->target = nullptr; }
    if (s->staging) { s->staging->Release(); s->staging = nullptr; }
    if (s->memoryDc) {
        if (s->oldBitmap) s->gdi.selectObject(s->memoryDc, s->oldBitmap);
        s->gdi.deleteDC(s->memoryDc);
        s->memoryDc = nullptr;
    }
    if (s->bitmap) { s->gdi.deleteObject(s->bitmap); s->bitmap = nullptr; }
    s->oldBitmap = nullptr;
    s->bits = nullptr;
    s->width = s->height = 0;
}

// The off-screen picture, the staging copy the CPU reads, and the bitmap Windows composes, all of the skin's size.
bool ResizeTo(State* s, int width, int height) {
    ReleaseSizeResources(s);
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(s->device->CreateTexture2D(&desc, nullptr, &s->target)) || FAILED(s->device->CreateRenderTargetView(s->target, nullptr, &s->targetView))) {
        return false;
    }
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(s->device->CreateTexture2D(&desc, nullptr, &s->staging))) return false;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;   // top-down, like the rows read back
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    s->memoryDc = s->gdi.createCompatibleDC(nullptr);
    if (!s->memoryDc) return false;
    void* bits = nullptr;
    s->bitmap = s->gdi.createDIBSection(s->memoryDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!s->bitmap || !bits) return false;
    s->oldBitmap = s->gdi.selectObject(s->memoryDc, s->bitmap);
    s->bits = static_cast<uint8_t*>(bits);
    s->width = width;
    s->height = height;
    return true;
}

bool CreateOurWindow(State* s) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &MeterWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"RacingMasterModMeters";
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    s->window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName,
                                L"Racing Master Mod meters", WS_POPUP, -32000, -32000, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    return s->window != nullptr;
}

bool StartImGui(State* s) {
    IMGUI_CHECKVERSION();
    s->imgui = ImGui::CreateContext();   // the context belongs to this thread (GImGui is thread-local, imconfig_mod.h)
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.BackendPlatformName = "racing-master-mod-meters";
    InstallImGuiErrorPolicy(s->testHost);
    io.Fonts->AddFontDefaultVector();   // the skins draw pictures only, but ImGui wants a font
    if (!ImGui_ImplDX11_Init(s->device, s->context) || !ImGui_ImplDX11_CreateDeviceObjects()) {
        Log("meters window: the drawing backend did not start, so there is no meter window");
        return false;
    }
    return true;
}

// Where the window goes: the skin's corner of the game window's client area, as the skin's [meters] corner and margin say.
bool PlaceWindow(const State* s, int width, int height, int* x, int* y) {
    RECT client = {};
    POINT origin = {0, 0};
    if (!GetClientRect(s->game, &client) || !ClientToScreen(s->game, &origin)) return false;
    const int margin = static_cast<int>(s->settings.margin);
    const unsigned corner = s->settings.corner;
    const bool right = corner == UiCornerTopRight || corner == UiCornerBottomRight;
    const bool centre = corner == UiCornerTopCentre || corner == UiCornerBottomCentre;
    const bool bottom = corner == UiCornerBottomLeft || corner == UiCornerBottomRight || corner == UiCornerBottomCentre;
    *x = origin.x + (centre ? (client.right - width) / 2 : (right ? client.right - margin - width : margin));
    *y = origin.y + (bottom ? client.bottom - margin - height : margin);
    return true;
}

void HideWindow(State* s) {
    if (s->shown && s->window) {
        ShowWindow(s->window, SW_HIDE);
        s->shown = false;
    }
}

// Test host only: the picture, on a grey like the other screenshots', as a bitmap file, and what it holds.
void SaveTestPicture(State* s) {
    s->shotDone = true;
    if (s->shotPath[0] == L'\0' || !s->bits) return;
    const int w = s->width, h = s->height;
    const size_t bytes = static_cast<size_t>(w) * h * 4;
    uint8_t* out = static_cast<uint8_t*>(HeapAlloc(GetProcessHeap(), 0, bytes));
    if (!out) return;
    long visible = 0;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = s->bits + (static_cast<size_t>(y) * w + x) * 4;
            uint8_t* q = out + (static_cast<size_t>(y) * w + x) * 4;
            const int a = p[3];
            // The picture is premultiplied: over a grey of 115 the result is colour + (1 - alpha) * 115.
            for (int c = 0; c < 3; ++c) {
                int v = p[c] + ((255 - a) * 115) / 255;
                q[c] = static_cast<uint8_t>(v > 255 ? 255 : v);
            }
            q[3] = 255;
            if (a > 0) {
                ++visible;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = static_cast<DWORD>(file.bfOffBits + bytes);
    info.biSize = sizeof(info);
    info.biWidth = w;
    info.biHeight = -h;
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    HANDLE handle = CreateFileW(s->shotPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, &file, sizeof(file), &written, nullptr);
        WriteFile(handle, &info, sizeof(info), &written, nullptr);
        WriteFile(handle, out, static_cast<DWORD>(bytes), &written, nullptr);
        CloseHandle(handle);
    }
    HeapFree(GetProcessHeap(), 0, out);
    Log("meters window: test picture %dx%d saved, %ld of its pixels are not clear, they lie in x %d to %d, y %d to %d", w, h, visible, x0, x1, y0, y1);
}

// One frame of the window's thread. 1 = drew, 0 = nothing to show (the window is hidden), -1 = a failure (the caller switches off).
// No object with a destructor lives here: the caller wraps it in a fault guard.
int RunFrame(State* s) {
    HWND game = s->game;
    bool gameOk = game && IsWindow(game) && IsWindowVisible(game) && !IsIconic(game);
    if (gameOk && !s->testHost) {
        const HWND front = GetForegroundWindow();
        gameOk = front == game || front == s->window;   // hidden while another program is in front
    }
    if (s->testHost) gameOk = true;
    int width = 0, height = 0;
    const bool haveSkin = meters::DrawWindowPrepare(&width, &height);
    if (!gameOk || !haveSkin || !meters::DrawWantsFrame(GetTickCount64())) {
        HideWindow(s);
        return 0;
    }
    if (width != s->width || height != s->height) {
        if (!ResizeTo(s, width, height)) return -1;
    }
    int x = 0, y = 0;
    if (!s->testHost && !PlaceWindow(s, width, height, &x, &y)) {
        HideWindow(s);
        return 0;
    }

    ImGui::SetCurrentContext(s->imgui);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float delta = static_cast<float>(static_cast<double>(now.QuadPart - s->lastFrame.QuadPart) / static_cast<double>(s->frequency.QuadPart));
    s->lastFrame = now;
    io.DeltaTime = delta < 0.001f ? 0.001f : (delta > 0.1f ? 0.1f : delta);
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    meters::DrawFrame(static_cast<float>(width), static_cast<float>(height));
    ImGui::Render();

    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    s->context->OMSetRenderTargets(1, &s->targetView, nullptr);
    s->context->ClearRenderTargetView(s->targetView, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    s->context->OMSetRenderTargets(0, nullptr, nullptr);
    s->context->CopyResource(s->staging, s->target);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (FAILED(s->context->Map(s->staging, 0, D3D11_MAP_READ, 0, &mapped))) return -1;
    for (int row = 0; row < height; ++row) {
        std::memcpy(s->bits + static_cast<size_t>(row) * width * 4, static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(row) * mapped.RowPitch,
                    static_cast<size_t>(width) * 4);
    }
    s->context->Unmap(s->staging, 0);
    ++s->frames;

    if (s->testHost) {
        if (!s->shotDone && s->frames >= 40) SaveTestPicture(s);
        return 1;
    }
    // The picture is premultiplied (ImGui blended onto clear), which is what the layered window composes.
    POINT position = {x, y};
    SIZE size = {width, height};
    POINT source = {0, 0};
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    if (!UpdateLayeredWindow(s->window, nullptr, &position, &size, s->memoryDc, &source, 0, &blend, ULW_ALPHA)) return -1;
    if (!s->shown) {
        SetWindowPos(s->window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        s->shown = true;
        if (!s->announced) {
            s->announced = true;
            Log("meters window: the skin is on screen in a window of its own (%dx%d, at %d,%d)", width, height, x, y);
        }
    }
    // The game can put its own window above the skin's after a scene change (a retried race: the owner, 2026-12-01, saw no skin for the whole second trial
    // while the mod was drawing it at 114 frames a second). Once a second: if the game's window is above ours in the window order, put ours back on top.
    const unsigned long long nowMs = GetTickCount64();
    if (nowMs >= s->topCheckAt) {
        s->topCheckAt = nowMs + 1000;
        bool gameAbove = false;
        int steps = 0;
        for (HWND above = GetWindow(s->window, GW_HWNDPREV); above && steps < 4000; above = GetWindow(above, GW_HWNDPREV), ++steps) {
            if (above == game) {
                gameAbove = true;
                break;
            }
        }
        if (gameAbove) {
            SetWindowPos(s->window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (s->topLines < 6) {
                ++s->topLines;
                Log("meters window: the game's window had come above the skin's (the game is %s); the skin was put back on top",
                    (GetWindowLongW(game, GWL_EXSTYLE) & WS_EX_TOPMOST) ? "itself always on top" : "not always on top");
            }
        }
    }
    return 1;
}

int GuardedFrame(State* s) {
    __try {
        return RunFrame(s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}

// The DLLs the mod delay-loads are prepared here, on this thread, before first use: the panel does it for itself in PanelStart, which does
// nothing when the panel is off, and the window must not depend on that. Calling it twice is harmless.
void PrepareDelayLoads() {
    wchar_t compiler[MAX_PATH];
    const UINT length = GetSystemDirectoryW(compiler, MAX_PATH);
    if (length > 0 && length < MAX_PATH - 24) {
        lstrcatW(compiler, L"\\d3dcompiler_47.dll");
        LoadLibraryExW(compiler, nullptr, 0);
    }
    static const char* const kCompilerNames[] = {"d3dcompiler_47.dll", "D3DCOMPILER_47.dll"};
    for (const char* name : kCompilerNames) {
        if (SUCCEEDED(__HrLoadAllImportsForDll(name))) break;
    }
    static const char* const kUser32Names[] = {"USER32.dll", "user32.dll"};
    for (const char* name : kUser32Names) {
        if (SUCCEEDED(__HrLoadAllImportsForDll(name))) break;
    }
}

DWORD WINAPI WindowThread(void* parameter) {
    State* s = static_cast<State*>(parameter);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    PrepareDelayLoads();
    // The game's window: the one the worker found among the process's own windows, else the one the panel's frame hook saw.
#if defined(RMM_HUD_ONLY)
    while ((s->game = ModGameWindow()) == nullptr) Sleep(250);
#else
    while ((s->game = ModGameWindow()) == nullptr && (s->game = PanelGameWindow()) == nullptr) Sleep(250);
#endif
    QueryPerformanceFrequency(&s->frequency);
    QueryPerformanceCounter(&s->lastFrame);
    if (!LoadGdi(&s->gdi) || !CreateOurWindow(s) || !CreateDevice(s) || !StartImGui(s)) {
        if (!s->window) Log("meters window: the window could not be made, so there is no meter window");
        return 0;
    }
    meters::DrawDeviceChanged(s->device);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    Log("meters window: started (own device, own drawing context%s)", s->testHost ? "; test host: never shown" : "");
    for (;;) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        PollHotkeys(s);
        LARGE_INTEGER workStart, workEnd;
        QueryPerformanceCounter(&workStart);
        int result = s->dead ? 0 : GuardedFrame(s);
        QueryPerformanceCounter(&workEnd);
        ++s->reportWakes;
        if (result > 0) {
            const double ms = static_cast<double>(workEnd.QuadPart - workStart.QuadPart) * 1000.0 / static_cast<double>(s->frequency.QuadPart);
            ++s->reportFrames;
            s->reportWorkMs += ms;
            if (ms > s->reportWorstMs) s->reportWorstMs = ms;
        }
        const unsigned long long tick = GetTickCount64();
        if (s->reportAt == 0) {
            s->reportAt = tick + 3000;
            s->reportSince = tick;
        }
        if (tick >= s->reportAt) {
            const double seconds = static_cast<double>(tick - s->reportSince) / 1000.0;
            if (s->reportFrames > 0 && seconds > 0.0) {
                Log("meters window cost: %u frames in %.0f s (%.0f a second), %.2f ms of work a frame on average, %.2f ms at worst; the thread woke %llu times",
                    s->reportFrames, seconds, s->reportFrames / seconds, s->reportWorkMs / s->reportFrames, s->reportWorstMs, s->reportWakes);
            }
            s->reportSince = tick;
            s->reportFrames = 0;
            s->reportWorkMs = s->reportWorstMs = 0.0;
            s->reportWakes = 0;
            s->reportAt = tick + 30000;
        }
        if (result < 0) {
            s->dead = true;
            HideWindow(s);
            Log("meters window: %s, so the meter window is off for this session; [meters] display=frame draws the skin through the game's frames instead",
                result == -2 ? "a fault in the drawing" : "the drawing failed");
            result = 0;
        }
        const LONGLONG wait = result > 0 ? -80000 : -400000;   // 8 ms while drawing, 40 ms while idle (100 ns units)
        if (timer) {
            LARGE_INTEGER due;
            due.QuadPart = wait;
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(timer, 100);
        } else {
            Sleep(result > 0 ? 8 : 40);
        }
    }
}

}  // namespace

bool MeterWindowStart(const MeterSettings& settings, bool testHost) {
    State* s = new State();
    s->settings = settings;
    s->testHost = testHost;
    if (testHost) {
        GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_METERS_WINDOW_SHOT", s->shotPath, MAX_PATH);
    }
    HANDLE thread = CreateThread(nullptr, 0, &WindowThread, s, 0, nullptr);
    if (!thread) {
        delete s;
        return false;
    }
    CloseHandle(thread);
    return true;
}
