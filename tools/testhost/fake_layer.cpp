// The stand-in for a driver's layer (fake_layer.h). Test host only.

#include "fake_layer.h"

#include <windows.h>

#include <stdio.h>

#pragma comment(lib, "dxgi.lib")

namespace {

using CreateFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);

// Position of CreateSwapChain in the IDXGIFactory function table.
constexpr int kSlotCreateSwapChain = 10;

CreateFn g_original = nullptr;
HWND g_gameWindow = nullptr;
volatile LONG g_gamePresents = 0;
volatile LONG g_realPresents = 0;
volatile LONG g_made = 0;
IDXGISwapChain* volatile g_real = nullptr;
IDXGISwapChain* volatile g_layer = nullptr;   // the object the host was handed (no reference kept)

// What the game is handed instead of its swap chain. Everything goes on to the real one except
// the back buffer (a hidden texture of the layer's own) and Present (the layer's thread).
class LayerChain final : public IDXGISwapChain {
public:
    explicit LayerChain(IDXGISwapChain* real) : real_(real) {}

    bool Init() {
        if (FAILED(real_->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&device_)))) return false;
        device_->GetImmediateContext(&context_);
        if (!MakeHidden()) return false;
        go_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        done_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        thread_ = go_ && done_ ? CreateThread(nullptr, 0, ThreadEntry, this, 0, nullptr) : nullptr;
        return thread_ != nullptr;
    }

    // Init failed: the caller keeps the real swap chain.
    void Forget() { real_ = nullptr; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (!out) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDXGIObject) || riid == __uuidof(IDXGIDeviceSubObject) ||
            riid == __uuidof(IDXGISwapChain)) {
            *out = static_cast<IDXGISwapChain*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;   // no IDXGISwapChain1: the mod must cope with a layer that offers only the first
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&references_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG left = InterlockedDecrement(&references_);
        if (left == 0) delete this;
        return static_cast<ULONG>(left);
    }

    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID name, UINT size, const void* data) override {
        return real_->SetPrivateData(name, size, data);
    }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID name, const IUnknown* unknown) override {
        return real_->SetPrivateDataInterface(name, unknown);
    }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID name, UINT* size, void* data) override {
        return real_->GetPrivateData(name, size, data);
    }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID riid, void** parent) override { return real_->GetParent(riid, parent); }
    HRESULT STDMETHODCALLTYPE GetDevice(REFIID riid, void** device) override { return real_->GetDevice(riid, device); }

    // The game's present: the layer's thread shows the frame twice while the game's thread waits.
    HRESULT STDMETHODCALLTYPE Present(UINT syncInterval, UINT flags) override {
        if (flags & DXGI_PRESENT_TEST) return real_->Present(syncInterval, flags);
        InterlockedIncrement(&g_gamePresents);
        flags_ = flags;
        SetEvent(go_);
        WaitForSingleObject(done_, INFINITE);
        return result_;
    }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT buffer, REFIID riid, void** surface) override {
        if (buffer != 0 || !hidden_) return DXGI_ERROR_INVALID_CALL;
        return hidden_->QueryInterface(riid, surface);
    }
    HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL fullscreen, IDXGIOutput* target) override {
        return real_->SetFullscreenState(fullscreen, target);
    }
    HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL* fullscreen, IDXGIOutput** target) override {
        return real_->GetFullscreenState(fullscreen, target);
    }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC* desc) override { return real_->GetDesc(desc); }
    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags) override {
        if (hidden_) {
            hidden_->Release();
            hidden_ = nullptr;
        }
        const HRESULT hr = real_->ResizeBuffers(count, width, height, format, flags);
        MakeHidden();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC* mode) override { return real_->ResizeTarget(mode); }
    HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput** output) override {
        return real_->GetContainingOutput(output);
    }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS* stats) override {
        return real_->GetFrameStatistics(stats);
    }
    HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT* count) override { return real_->GetLastPresentCount(count); }

private:
    ~LayerChain() {
        if (thread_) {
            InterlockedExchange(&stop_, 1);
            SetEvent(go_);
            WaitForSingleObject(thread_, INFINITE);
            CloseHandle(thread_);
        }
        if (go_) CloseHandle(go_);
        if (done_) CloseHandle(done_);
        if (hidden_) hidden_->Release();
        if (context_) context_->Release();
        if (device_) device_->Release();
        if (real_) {
            g_real = nullptr;
            real_->Release();
        }
    }

    // The hidden back buffer: what the real swap chain's buffers are, as a texture the game can
    // render into and the layer can copy from.
    bool MakeHidden() {
        ID3D11Texture2D* buffer = nullptr;
        if (FAILED(real_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer)))) return false;
        D3D11_TEXTURE2D_DESC desc = {};
        buffer->GetDesc(&desc);
        buffer->Release();
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = 0;
        desc.MiscFlags = 0;
        return SUCCEEDED(device_->CreateTexture2D(&desc, nullptr, &hidden_));
    }

    static DWORD WINAPI ThreadEntry(LPVOID param) {
        static_cast<LayerChain*>(param)->Run();
        return 0;
    }

    void Run() {
        for (;;) {
            WaitForSingleObject(go_, INFINITE);
            if (stop_) return;
            HRESULT hr = S_OK;
            for (int shown = 0; shown < 2 && SUCCEEDED(hr); ++shown) {
                ID3D11Texture2D* buffer = nullptr;
                hr = real_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer));
                if (SUCCEEDED(hr)) {
                    context_->CopyResource(buffer, hidden_);
                    buffer->Release();
                    hr = real_->Present(0, flags_);
                    InterlockedIncrement(&g_realPresents);
                }
            }
            result_ = hr;
            SetEvent(done_);
        }
    }

    volatile LONG references_ = 1;
    IDXGISwapChain* real_;
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    ID3D11Texture2D* hidden_ = nullptr;
    HANDLE go_ = nullptr;
    HANDLE done_ = nullptr;
    HANDLE thread_ = nullptr;
    volatile LONG stop_ = 0;
    UINT flags_ = 0;
    HRESULT result_ = S_OK;
};

HRESULT STDMETHODCALLTYPE LayerCreate(IDXGIFactory* factory, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                      IDXGISwapChain** swapChain) {
    const HWND window = desc ? desc->OutputWindow : nullptr;
    const HRESULT hr = g_original(factory, device, desc, swapChain);
    if (FAILED(hr) || !swapChain || !*swapChain || window != g_gameWindow) {
        return hr;   // not the game's: passed through untouched
    }
    auto* layer = new LayerChain(*swapChain);
    if (!layer->Init()) {
        printf("the stand-in layer could not be set up; the host keeps the real swap chain\n");
        layer->Forget();
        layer->Release();
        return hr;
    }
    g_real = *swapChain;
    g_layer = layer;
    *swapChain = layer;
    InterlockedExchange(&g_made, 1);
    return hr;
}

}  // namespace

bool FakeLayerInstall(HWND gameWindow, bool afterTheMod) {
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) return false;
    void** const table = *reinterpret_cast<void***>(factory);
    if (afterTheMod) {
        // As NVIDIA's layer sits in the owner's game: on top of the mod's watch, so the watch sees only the real swap chain
        // being made (at the layer's request), never the object the host is handed. Wait until the mod has replaced the entry.
        HMODULE dxgi = GetModuleHandleW(L"dxgi.dll");
        bool patched = false;
        for (int i = 0; i < 1000 && !patched; ++i) {
            HMODULE owner = nullptr;
            patched = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                         static_cast<LPCWSTR>(table[kSlotCreateSwapChain]), &owner) &&
                      owner != dxgi;
            if (!patched) Sleep(10);
        }
        if (!patched) {
            printf("the mod's watch did not appear in DXGI's factory table within 10 s\n");
            factory->Release();
            return false;
        }
    }
    g_gameWindow = gameWindow;
    g_original = reinterpret_cast<CreateFn>(table[kSlotCreateSwapChain]);
    DWORD old = 0;
    bool ok = false;
    if (VirtualProtect(&table[kSlotCreateSwapChain], sizeof(void*), PAGE_READWRITE, &old)) {
        table[kSlotCreateSwapChain] = reinterpret_cast<void*>(&LayerCreate);
        DWORD ignored = 0;
        VirtualProtect(&table[kSlotCreateSwapChain], sizeof(void*), old, &ignored);
        ok = true;
    }
    factory->Release();
    return ok;
}

FakeLayerCounts FakeLayerGetCounts() {
    FakeLayerCounts counts;
    counts.gamePresents = g_gamePresents;
    counts.realPresents = g_realPresents;
    counts.made = g_made != 0;
    return counts;
}

IDXGISwapChain* FakeLayerRealChain() {
    return g_real;
}

void* FakeLayerObject() {
    return g_layer;
}
