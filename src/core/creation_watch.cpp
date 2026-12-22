#include "creation_watch.h"

#include "log.h"
#include "present_hook.h"
#include "vtable_patch.h"

#include <windows.h>

#include <intrin.h>
#include <stdio.h>

#include <dxgi1_2.h>

namespace {

using CreateFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using CreateForHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*,
                                                    IDXGISwapChain1**);

// Positions in the IDXGIFactory2 function table.
constexpr int kSlotCreateSwapChain = 10;
constexpr int kSlotCreateSwapChainForHwnd = 15;

// Written by the worker before the table entries are switched, read by whichever thread makes a
// swap chain.
void* volatile g_originalCreate = nullptr;
void* volatile g_originalCreateForHwnd = nullptr;
HMODULE g_dxgi = nullptr;   // set before the entries are switched, read-only afterwards
UINT g_buffers = 0;         // CreationWatchSetBuffers (worker, before the entries are switched); 0: requests pass as they are

// What one call handed back. Written once by the thread that made the swap chain (`ready` last),
// read by the worker. Pointers are kept as numbers: nothing here is dereferenced later and no
// reference is held.
struct Made {
    void* chain;
    void* table;      // the object's own function table
    void* device;     // the device the caller passed
    HWND window;
    void* caller;     // return address of the call
    DWORD thread;
    LONG entry;       // 0 CreateSwapChain, 1 CreateSwapChainForHwnd
    LONG windowsOwn;  // 1 when the function table is in dxgi.dll
    LONG attached;    // a layer (windowsOwn 0): 1 when the frame hook attached to it, 0 when it could not
    LONG buffersAsked;   // CreationWatchSetBuffers changed the request: the count asked for (0: unchanged)
    LONG buffersMade;
    volatile LONG ready;
};
constexpr LONG kMade = 16;
Made g_made[kMade];
volatile LONG g_madeCount = 0;   // calls recorded or dropped; slots past kMade are only counted
LONG g_logged = 0;               // worker only
bool g_moreLogged = false;       // worker only

HMODULE ModuleOf(const void* address) {
    HMODULE module = nullptr;
    if (!address ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module)) {
        return nullptr;
    }
    return module;
}

// `swapChain1`: the object was handed out as an IDXGISwapChain1 (it has Present1 for certain).
void Record(IDXGISwapChain* chain, bool swapChain1, IUnknown* device, HWND window, void* caller, LONG entry, UINT buffersAsked,
            UINT buffersMade) {
    void* const table = *reinterpret_cast<void**>(chain);
    const bool windowsOwn = ModuleOf(table) == g_dxgi;
    bool attached = false;
    if (!windowsOwn) {
        // Another program's layer: what the game is being handed, and will present to. The frame
        // hook attaches to it now, before the game has shown a frame through it.
        bool hasPresent1 = swapChain1;
        if (!hasPresent1) {
            IDXGISwapChain1* chain1 = nullptr;
            if (SUCCEEDED(chain->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&chain1)))) {
                hasPresent1 = *reinterpret_cast<void**>(chain1) == table;
                chain1->Release();
            }
        }
        attached = PresentHookAdoptLayer(chain, hasPresent1);
    }
    const LONG index = InterlockedIncrement(&g_madeCount) - 1;
    if (index < kMade) {
        Made& made = g_made[index];
        made.chain = chain;
        made.table = table;
        made.device = device;
        made.window = window;
        made.caller = caller;
        made.thread = GetCurrentThreadId();
        made.entry = entry;
        made.windowsOwn = windowsOwn ? 1 : 0;
        made.attached = attached ? 1 : 0;
        made.buffersAsked = static_cast<LONG>(buffersAsked);
        made.buffersMade = static_cast<LONG>(buffersMade);
        InterlockedExchange(&made.ready, 1);
    }
}

// [debug] swap_chain_buffers (CreationWatchSetBuffers): whether a request for `asked` buffers is made with g_buffers instead: a
// flip-model swap chain for a window of at least 320x200 (a size of 0 means the window's own) asked for with fewer.
bool WantsMoreBuffers(UINT asked, DXGI_SWAP_EFFECT effect, UINT width, UINT height, HWND window) {
    if (g_buffers == 0 || asked >= g_buffers ||
        (effect != DXGI_SWAP_EFFECT_FLIP_DISCARD && effect != DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL)) {
        return false;
    }
    RECT client = {};
    if ((width == 0 || height == 0) && window && GetClientRect(window, &client)) {   // resolved by the worker beforehand
        width = static_cast<UINT>(client.right);
        height = static_cast<UINT>(client.bottom);
    }
    return width >= 320 && height >= 200;
}

// Both entries pass the caller's request on as it is, or a copy with more buffers; the caller's own description is never touched.
HRESULT STDMETHODCALLTYPE HookedCreate(IDXGIFactory* factory, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                       IDXGISwapChain** swapChain) {
    const auto original = reinterpret_cast<CreateFn>(g_originalCreate);
    const HWND window = desc ? desc->OutputWindow : nullptr;
    DXGI_SWAP_CHAIN_DESC more;
    UINT asked = 0;
    if (desc && WantsMoreBuffers(desc->BufferCount, desc->SwapEffect, desc->BufferDesc.Width, desc->BufferDesc.Height, window)) {
        more = *desc;
        more.BufferCount = g_buffers;
        asked = desc->BufferCount;
        desc = &more;
    }
    const HRESULT result = original(factory, device, desc, swapChain);
    if (SUCCEEDED(result) && swapChain && *swapChain) {
        Record(*swapChain, false, device, window, _ReturnAddress(), 0, asked, asked ? g_buffers : 0);
    }
    return result;
}

HRESULT STDMETHODCALLTYPE HookedCreateForHwnd(IDXGIFactory2* factory, IUnknown* device, HWND window,
                                              const DXGI_SWAP_CHAIN_DESC1* desc,
                                              const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, IDXGIOutput* output,
                                              IDXGISwapChain1** swapChain) {
    const auto original = reinterpret_cast<CreateForHwndFn>(g_originalCreateForHwnd);
    DXGI_SWAP_CHAIN_DESC1 more;
    UINT asked = 0;
    if (desc && WantsMoreBuffers(desc->BufferCount, desc->SwapEffect, desc->Width, desc->Height, window)) {
        more = *desc;
        more.BufferCount = g_buffers;
        asked = desc->BufferCount;
        desc = &more;
    }
    const HRESULT result = original(factory, device, window, desc, fullscreen, output, swapChain);
    if (SUCCEEDED(result) && swapChain && *swapChain) {
        Record(*swapChain, true, device, window, _ReturnAddress(), 1, asked, asked ? g_buffers : 0);
    }
    return result;
}

// The base name of the module holding `address` ("dxgi.dll"), or a description.
void ModuleName(const void* address, char* out, int size) {
    const HMODULE module = ModuleOf(address);
    wchar_t path[MAX_PATH] = L"";
    if (!module) {
        snprintf(out, static_cast<size_t>(size), "no module (generated code)");
    } else if (!GetModuleFileNameW(module, path, MAX_PATH)) {
        snprintf(out, static_cast<size_t>(size), "an unnamed module");
    } else {
        const wchar_t* name = wcsrchr(path, L'\\');
        LogUtf8(name ? name + 1 : path, out, size);
    }
}

}  // namespace

HMODULE CreationWatchMakerOf(const void* chain) {
    HMODULE maker = nullptr;
    const LONG count = g_madeCount < kMade ? g_madeCount : kMade;
    for (LONG i = 0; i < count; ++i) {
        if (g_made[i].ready && g_made[i].chain == chain) maker = ModuleOf(g_made[i].caller);   // the latest, if made twice
    }
    return maker;
}

void CreationWatchSetBuffers(unsigned count) {
    if (count != 0) {
        RECT unused = {};
        GetClientRect(nullptr, &unused);   // user32 is delay-loaded: resolved here, not on the thread that makes a swap chain
    }
    g_buffers = count;
}

bool InstallCreationWatch() {
    // The game imports dxgi.dll itself, so this is the module it already has loaded.
    const HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    if (!dxgi) {
        Log("watch: dxgi.dll could not be loaded (error %lu); swap chains are not watched as they are made",
            GetLastError());
        return false;
    }
    using FactoryFn = HRESULT(WINAPI*)(REFIID, void**);
    const auto createFactory = reinterpret_cast<FactoryFn>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    IDXGIFactory1* factory = nullptr;
    const HRESULT hr = createFactory ? createFactory(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)) : E_FAIL;
    if (FAILED(hr) || !factory) {
        Log("watch: DXGI's factory could not be reached (error 0x%08lx); swap chains are not watched as they are "
            "made",
            static_cast<unsigned long>(hr));
        return false;
    }
    void** const table = *reinterpret_cast<void***>(factory);
    // CreateSwapChainForHwnd only when the same table carries it (it does since Windows 8).
    IDXGIFactory2* factory2 = nullptr;
    const bool hasForHwnd =
        SUCCEEDED(factory->QueryInterface(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory2))) &&
        *reinterpret_cast<void***>(factory2) == table;
    if (factory2) factory2->Release();

    g_dxgi = dxgi;
    bool ok = ModuleOf(table) == dxgi;   // a table that is not DXGI's own is left alone
    if (ok) {
        ok = PatchSlot(table, kSlotCreateSwapChain, reinterpret_cast<void*>(&HookedCreate), &g_originalCreate);
    }
    if (ok && hasForHwnd) {
        PatchSlot(table, kSlotCreateSwapChainForHwnd, reinterpret_cast<void*>(&HookedCreateForHwnd),
                  &g_originalCreateForHwnd);
    }
    factory->Release();
    if (!ok) {
        Log("watch: DXGI's factory table could not be changed; swap chains are not watched as they are made");
        return false;
    }
    Log("watch: swap chains are watched as they are made (to find a driver's layer between the game and its "
        "frames, such as NVIDIA Smooth Motion's)");
    return true;
}

void CreationWatchLogNew() {
    const LONG count = g_madeCount;
    for (; g_logged < count && g_logged < kMade; ++g_logged) {
        const Made& made = g_made[g_logged];
        if (!made.ready) {
            return;   // still being written; next time
        }
        char caller[MAX_PATH * 3], owner[MAX_PATH * 3], className8[256 * 3] = "?";
        ModuleName(made.caller, caller, sizeof(caller));
        ModuleName(made.table, owner, sizeof(owner));
        wchar_t className[256] = L"";
        RECT client = {};
        const bool alive = made.window && IsWindow(made.window);
        if (alive) {
            GetClassNameW(made.window, className, 256);
            LogUtf8(className, className8, sizeof(className8));
            GetClientRect(made.window, &client);
        }
        Log("watch: swap chain %p made for window %p (class \"%s\", %s, %ldx%ld) at the request of %s (thread %lu, "
            "%s, device %p): the object handed back is %s (its function table is in %s)",
            made.chain, static_cast<void*>(made.window), className8,
            !alive ? "gone" : (IsWindowVisible(made.window) ? "visible" : "not visible"), client.right, client.bottom,
            caller, made.thread, made.entry ? "CreateSwapChainForHwnd" : "CreateSwapChain", made.device,
            made.windowsOwn ? "Windows' own" : "another program's layer", owner);
        if (made.buffersAsked != 0) {
            Log("watch: that swap chain was asked for with %ld buffers and made with %ld ([debug] swap_chain_buffers)", made.buffersAsked,
                made.buffersMade);
        }
        if (!made.windowsOwn) {
            if (made.attached) {
                Log("watch: the mod attached to that layer (%s): the game's own frames pass through it first, so the "
                    "music panel is drawn there, in the game's frame, and what the layer shows afterwards is left alone",
                    owner);
            } else {
                Log("watch: the mod could not attach to that layer (%s); the panel is drawn on the frames the layer "
                    "shows instead, as before",
                    owner);
            }
        }
    }
    if (count > kMade && !g_moreLogged) {
        g_moreLogged = true;
        Log("watch: more than %ld swap chains were made; later ones are not listed", kMade);
    }
}
