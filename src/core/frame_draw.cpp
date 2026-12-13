#include "frame_draw.h"

#include "d3d11_probe.h"
#include "frame.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"

#include <d3d11_4.h>
#include <dxgi.h>

namespace frame_draw {

namespace {

// Frame thread only.
ID3D11Device* g_device = nullptr;          // AddRef'd; compared with the swap chain's device every frame
ID3DDeviceContextState* g_state = nullptr; // our pipeline state; holds no bindings between frames
volatile int* volatile g_faultTarget = nullptr;   // written through for the test host's deliberate fault (it stays null)
ID3D11Fence* g_fence = nullptr;            // ours, on g_device, signalled after drawing under Smooth Motion; null without fences
UINT64 g_fenceValue = 0;
volatile LONG g_signalAfterDraw = 1;       // SetSignalAfterDraw (worker); read on the frame thread

}  // namespace

DeviceResult CreateDeviceObjects(ID3D11Device* device, HRESULT* hr) {
    *hr = S_OK;
    ID3D11DeviceContext* context = nullptr;
    device->GetImmediateContext(&context);
    const bool initOk = ImGui_ImplDX11_Init(device, context);
    context->Release();   // the backend keeps its own reference
    if (!initOk) {
        return DeviceResult::BackendFailed;
    }
    // Compiles the two small shaders now (at start-up, on the login screen) rather than in a race.
    if (!ImGui_ImplDX11_CreateDeviceObjects()) {
        ImGui_ImplDX11_Shutdown();
        return DeviceResult::ShadersFailed;
    }
    ID3D11Device1* device1 = nullptr;
    HRESULT result = device->QueryInterface(__uuidof(ID3D11Device1), reinterpret_cast<void**>(&device1));
    if (SUCCEEDED(result)) {
        D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
        const UINT flags = (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED)
                               ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED
                               : 0;
        result = device1->CreateDeviceContextState(flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device1), nullptr,
                                                   &g_state);
        device1->Release();
    }
    if (FAILED(result) || !g_state) {
        *hr = result;
        ImGui_ImplDX11_Shutdown();
        return DeviceResult::NoStateSwitching;
    }
    device->AddRef();
    g_device = device;
    // A fence of our own for SetSignalAfterDraw; a device without fences (before Windows 10's 1703 runtime) just goes without.
    ID3D11Device5* device5 = nullptr;
    if (SUCCEEDED(device->QueryInterface(__uuidof(ID3D11Device5), reinterpret_cast<void**>(&device5))) && device5) {
        if (FAILED(device5->CreateFence(0, D3D11_FENCE_FLAG_NONE, __uuidof(ID3D11Fence), reinterpret_cast<void**>(&g_fence)))) {
            g_fence = nullptr;
        }
        device5->Release();
    }
    g_fenceValue = 0;
    return DeviceResult::Ok;
}

void SetSignalAfterDraw(bool on) {
    InterlockedExchange(&g_signalAfterDraw, on ? 1 : 0);
}

bool SignalsAfterDraw() {
    return g_fence && g_signalAfterDraw;
}

void ReleaseDeviceObjects() {
    ImGui_ImplDX11_Shutdown();
    if (g_fence) {
        g_fence->Release();
        g_fence = nullptr;
    }
    if (g_state) {
        g_state->Release();
        g_state = nullptr;
    }
    if (g_device) {
        g_device->Release();
        g_device = nullptr;
    }
}

ID3D11Device* CurrentDevice() {
    return g_device;
}

DeviceStep AcquireDevice(IDXGISwapChain* swapChain, FrameRefs& refs, HRESULT* hr) {
    *hr = swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&refs.device));
    if (FAILED(*hr)) {
        return DeviceStep::NoDevice;
    }
    if (refs.device->GetDeviceRemovedReason() != S_OK) {
        return DeviceStep::Removed;
    }
    return refs.device != g_device ? DeviceStep::Changed : DeviceStep::Ok;
}

bool AcquireBackBuffer(IDXGISwapChain* swapChain, FrameRefs& refs, D3D11_TEXTURE2D_DESC* desc, HRESULT* hr) {
    *hr = swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&refs.backBuffer));
    if (FAILED(*hr)) {
        return false;
    }
    refs.backBuffer->GetDesc(desc);
    return true;
}

TargetStep AcquireTarget(FrameRefs& refs, const D3D11_TEXTURE2D_DESC& desc, HRESULT* hr) {
    *hr = S_OK;
    D3D11_RENDER_TARGET_VIEW_DESC viewDesc = {};
    const D3D11_RENDER_TARGET_VIEW_DESC* viewDescPointer = nullptr;
    switch (desc.Format) {
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
            return TargetStep::Hdr;
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            // ImGui's colours are already display-encoded; write them through a plain view.
            viewDesc.Format = desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM;
            viewDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            viewDescPointer = &viewDesc;
            break;
        default:
            break;
    }
    *hr = refs.device->CreateRenderTargetView(refs.backBuffer, viewDescPointer, &refs.target);
    if (FAILED(*hr)) {
        return TargetStep::NoTarget;
    }
    refs.device->GetImmediateContext(&refs.context);
    *hr = refs.context->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(&refs.context1));
    if (FAILED(*hr)) {
        return TargetStep::NoContext;
    }
    return TargetStep::Ok;
}

// With NVIDIA Smooth Motion the drawing runs on the driver's thread while the game keeps drawing on its own, both on the
// device's immediate context, which is not safe from two threads at once: the game's calls would land in our state and our
// draws in the game's (the owner's blinking panel; the test host's K6 caught 9,379 such readings in 2 s before this).
// Direct3D's own lock is switched on for the device (it makes each of the game's calls wait while another thread holds it)
// and held from our first state swap until the game's state is back. The same way Dalamud handles Smooth Motion
// (goatcorp/Dalamud#2849).
TurnStep TakeTurnsWithGame(FrameRefs& refs, bool* wasOn) {
    ID3D11Multithread* lock = nullptr;
    if (FAILED(refs.context->QueryInterface(__uuidof(ID3D11Multithread), reinterpret_cast<void**>(&lock)))) {
        return TurnStep::NoLock;
    }
    *wasOn = lock->GetMultithreadProtected() != FALSE;
    if (!*wasOn) {
        lock->SetMultithreadProtected(TRUE);
    }
    lock->Enter();
    refs.lock = lock;   // only now: ReleaseFrameRefs leaves it after a fault
    return TurnStep::Taken;
}

void RenderSwapped(FrameRefs& refs, bool testFault) {
    refs.context1->SwapDeviceContextState(g_state, &refs.gameState);   // the game's whole pipeline state is parked
    if (testFault) {
        *g_faultTarget = 1;   // test host only: an access violation while our state is swapped in
    }
    refs.context->OMSetRenderTargets(1, &refs.target, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());   // also uploads new glyphs
    refs.context->ClearState();                             // our state lets go of the back buffer
    refs.context1->SwapDeviceContextState(refs.gameState, nullptr);   // the game's state back, bit for bit
    if (g_d3dProbeOn) {
        D3dProbeRewatch();   // the swaps rewrote the context's function table (d3d11_probe.h); off, one load
    }
    refs.gameState->Release();
    refs.gameState = nullptr;
    if (refs.lock) {
        // NVIDIA Smooth Motion: our fence right behind the drawing (SetSignalAfterDraw says why). Never waited on.
        if (g_fence && g_signalAfterDraw) {
            ID3D11DeviceContext4* context4 = nullptr;
            if (SUCCEEDED(refs.context->QueryInterface(__uuidof(ID3D11DeviceContext4), reinterpret_cast<void**>(&context4))) &&
                context4) {
                context4->Signal(g_fence, ++g_fenceValue);
                context4->Release();
            }
        }
        refs.lock->Leave();   // the game's turn again
        refs.lock->Release();
        refs.lock = nullptr;
    }
}

}  // namespace frame_draw
