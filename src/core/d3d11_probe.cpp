#include "d3d11_probe.h"

#include <d3d11_4.h>
#include <intrin.h>
#include <stdio.h>
#include <wchar.h>

#include "log.h"
#include "vtable_patch.h"

volatile LONG g_d3dProbeOn = 0;

namespace {

// The hooked entries of ID3D11DeviceContext4's function table (counted from the SDK's C tables, d3d11.h to d3d11_4.h, IUnknown's
// three first).
enum Method : int {
    kDraw, kOMSetRenderTargets, kDispatch, kCopySubresourceRegion, kCopyResource, kResolveSubresource, kFlush,
    kCopySubresourceRegion1, kFlush1, kSignal, kWait, kPresent, kMethods,
};
constexpr int kSlots[kPresent] = {13, 33, 41, 46, 47, 57, 111, 115, 144, 147, 148};
const char* const kNames[kMethods] = {"Draw", "OMSetRenderTargets", "Dispatch", "CopySubresourceRegion", "CopyResource",
                                      "ResolveSubresource", "Flush", "CopySubresourceRegion1", "Flush1", "Signal", "Wait", "Present"};

// The context's function table is not one shared table in d3d11.dll: on Windows 11 it sits inside the context object, and d3d11 may
// rewrite its entries or point the object at another table (the test host saw that within seconds of the probe's start, around the
// mod switching on Direct3D's lock for Smooth Motion). So each table seen keeps its own originals, the hooks find theirs through the
// object's current table, and the worker looks at the table once a second (D3dProbeTick) and watches again whatever was put back.
constexpr int kTables = 4;
struct Table {
    void** volatile entries;
    void* volatile original[kPresent];
};
Table g_tables[kTables];
volatile LONG g_tableCount = 0;
ID3D11DeviceContext* g_context = nullptr;   // the immediate context of the swap chain's device (no reference held; worker reads only)
bool g_hasFences = false;

// Calls from inside [g_skipBase, g_skipEnd) are not recorded: the game's executable (its own rendering, thousands of calls a frame),
// unless the module that asked for the swap chain is the executable itself (the test host's stand-in layer).
ULONG_PTR g_skipBase = 0, g_skipEnd = 0;
ULONG_PTR g_makerBase = 0, g_makerEnd = 0;   // the module that asked for the swap chain the mod is bound to (NvPresent64.dll)
ULONG_PTR g_selfBase = 0, g_selfEnd = 0;     // this DLL (the meters' own drawing)
void* g_backBuffer = nullptr;                // identity only (no reference held): that swap chain's buffer 0 at install

constexpr int kThreads = 16, kContexts = 4, kTextures = 32, kFences = 8, kSites = 64, kEvents = 4096, kEventsShown = 64,
              kBlocksWithEvents = 12;
volatile LONG g_threadIds[kThreads];
void* volatile g_contexts[kContexts];
void* volatile g_fences[kFences];
volatile LONG64 g_counts[kMethods][kThreads + 1];   // the last column: a thread beyond the table
volatile LONG64 g_gameTargets[kThreads + 1];        // the game's own OMSetRenderTargets calls, by thread (counted, not recorded)
volatile LONG64 g_recorded = 0;
volatile LONG g_putBack = 0;     // entries found put back to d3d11's own and watched again by the worker (D3dProbeTick)
volatile LONG64 g_rewatched = 0;  // the same after the frame drawer's state swaps (D3dProbeRewatch)
volatile LONG64 g_putBackAtPresent[3];   // entries found put back when a present arrives, and after the frame work (counted only)
// Entries found put back and watched again inside the hooks that d3d11 leaves alone (the game run of 2026-12-13: Draw, Dispatch and
// the copies were put back between every two presents, so a copy there went unseen): [method][0] before the original call, [1] after.
volatile LONG64 g_putBackAround[kMethods][2];
UINT g_backWidth = 0, g_backHeight = 0;   // the swap chain's size: the game's own render targets of that size are noted
volatile LONG g_lastGameTarget = -1;      // the texture slot of the last such render target the game bound
volatile LONG g_presentThread = 0;        // the thread of the last present the frame hook saw (D3dProbeNotePresent)

// Round 3 (2026-12-13, the owner's choice "test the cover-up guess"): how far each fence has got at each present. The fences NVIDIA
// passes to Signal and Wait are kept with a reference (taken in the call, while the object is surely alive; a handful, held until the
// game closes), with the value d3d11 was last asked to signal or wait for. The probe's own fence is signalled on the context right
// after the meters are drawn, so the next present shows whether the graphics card had finished them.
constexpr int kOurs = kFences;                       // the probe's own fence, after NVIDIA's in the tables below
ID3D11Fence* volatile g_fenceObjects[kFences];       // a reference each
volatile UINT64 g_asked[kFences + 1];                // the value last signalled or waited for through the context
ID3D11DeviceContext4* g_context4 = nullptr;          // the immediate context's fence interface (no reference: the device holds it)
ID3D11Fence* g_ours = nullptr;                       // a reference, held until the game closes
volatile LONG g_waitSincePresent = 0;                // a Wait came since the last present: the next present is the first of a pair
LONG g_pairPosition = 0;                             // presenting thread: 0 the first present of a pair, 1 the second

// At each present, three points (0 before the frame work, 1 after it, 2 when the present came back) and two positions in the pair:
// how often each fence had completed less than asked ("behind") or more ("ahead": the other side signalled further).
constexpr int kPoints = 3;
volatile LONG64 g_samples[kPoints][2];
volatile LONG64 g_behind[kPoints][2][kFences + 1];
volatile LONG64 g_ahead[kPoints][2][kFences + 1];
// Each sample's pattern over fences 0-4 and the probe's own (equal, behind or ahead: one base-3 digit each), counted, so a rare
// pattern shows up in the block it happened in (the owner, 2026-12-13: the blink is worst at the start of a race).
constexpr int kPatternFences = 5, kPatterns = 729;   // 3 to the power of 6
volatile LONG64 g_patterns[kPoints][2][kPatterns];
// Worker only: the counts at the last block, so each block reports its own 30 s.
LONG64 g_lastSamples[kPoints][2], g_lastBehind[kPoints][2][kFences + 1], g_lastAhead[kPoints][2][kFences + 1];
LONG64 g_lastPatterns[kPoints][2][kPatterns];

struct Sample {
    LONG64 tick;
    signed char point, position, pad[6];
    LONG64 delta[kFences + 1];   // completed minus asked, per fence
};
constexpr int kSamples = 1024, kSamplesShown = 48;
Sample g_sampleRing[kSamples];
volatile LONG64 g_sampleCount = 0;
LONG64 g_reportedSamples = 0;   // worker only

struct Site {
    void* volatile address;   // the return address of the call
    volatile LONG method;
    volatile LONG threads;    // a bit per thread slot
    volatile LONG64 count;
};
Site g_sites[kSites];

struct Texture {
    void* volatile id;
    volatile LONG described;   // 0 not yet, 1 being written, 2 done
    UINT width, height, format, bind, misc, usage, mips, samples;
    int dimension;
    volatile LONG64 asSource, asDest, asTarget, asGameTarget;
};
Texture g_textures[kTextures];

// One call. A slot written by two threads at once may mix (a diagnostic; the counts above are exact).
struct Event {
    LONG64 tick;    // QueryPerformanceCounter
    UINT64 value;   // Signal and Wait: the fence value
    signed char method, thread, context, site, source, dest, target, fence, gameTarget, pad[7];
};
Event g_events[kEvents];
volatile LONG64 g_eventCount = 0;
LONG64 g_qpcPerMs = 1;
LONG64 g_reportedEvents = 0;   // worker only
int g_reports = 0;             // worker only

bool In(ULONG_PTR a, ULONG_PTR base, ULONG_PTR end) {
    return a >= base && a < end;
}

bool Watched(void* returnAddress) {
    return !In(reinterpret_cast<ULONG_PTR>(returnAddress), g_skipBase, g_skipEnd);
}

void ModuleRange(HMODULE module, ULONG_PTR* base, ULONG_PTR* end) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const BYTE*>(module) + dos->e_lfanew);
    *base = reinterpret_cast<ULONG_PTR>(module);
    *end = *base + nt->OptionalHeader.SizeOfImage;
}

int ThreadSlot() {
    const LONG id = static_cast<LONG>(GetCurrentThreadId());
    for (int i = 0; i < kThreads; ++i) {
        const LONG seen = g_threadIds[i];
        if (seen == id) return i;
        if (seen == 0) {
            const LONG before = InterlockedCompareExchange(&g_threadIds[i], id, 0);
            if (before == 0 || before == id) return i;
        }
    }
    return kThreads;
}

// The slot of `p` in a table of pointers filled first come, first served; `size` when the table is full, -1 for null.
int PointerSlot(void* volatile* table, int size, void* p) {
    if (!p) return -1;
    for (int i = 0; i < size; ++i) {
        void* seen = table[i];
        if (seen == p) return i;
        if (!seen) {
            void* before = InterlockedCompareExchangePointer(&table[i], p, nullptr);
            if (!before || before == p) return i;
        }
    }
    return size;
}

int SiteSlot(void* address, int method, int thread) {
    for (int i = 0; i < kSites; ++i) {
        void* seen = g_sites[i].address;
        if (seen != address) {
            if (seen) continue;
            void* before = InterlockedCompareExchangePointer(&g_sites[i].address, address, nullptr);
            if (before && before != address) continue;
            g_sites[i].method = method;
        }
        InterlockedIncrement64(&g_sites[i].count);
        if (thread < kThreads) InterlockedOr(&g_sites[i].threads, 1L << thread);
        return i;
    }
    return kSites;
}

// The texture's slot, its description read once (ID3D11Resource::GetType, then the 2D texture's GetDesc: both only read the object
// d3d11 was handed in the same call).
int TextureSlot(ID3D11Resource* resource) {
    if (!resource) return -1;
    int slot = kTextures;
    for (int i = 0; i < kTextures; ++i) {
        void* seen = g_textures[i].id;
        if (seen == resource) {
            slot = i;
            break;
        }
        if (!seen) {
            void* before = InterlockedCompareExchangePointer(&g_textures[i].id, resource, nullptr);
            if (!before || before == resource) {
                slot = i;
                break;
            }
        }
    }
    if (slot == kTextures) return kTextures;
    Texture& t = g_textures[slot];
    if (InterlockedCompareExchange(&t.described, 1, 0) == 0) {
        D3D11_RESOURCE_DIMENSION dimension = D3D11_RESOURCE_DIMENSION_UNKNOWN;
        resource->GetType(&dimension);
        t.dimension = static_cast<int>(dimension);
        if (dimension == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
            D3D11_TEXTURE2D_DESC desc = {};
            static_cast<ID3D11Texture2D*>(resource)->GetDesc(&desc);
            t.width = desc.Width;
            t.height = desc.Height;
            t.format = static_cast<UINT>(desc.Format);
            t.bind = desc.BindFlags;
            t.misc = desc.MiscFlags;
            t.usage = static_cast<UINT>(desc.Usage);
            t.mips = desc.MipLevels;
            t.samples = desc.SampleDesc.Count;
        }
        InterlockedExchange(&t.described, 2);
    }
    return slot;
}

int ViewTexture(ID3D11View* view) {
    if (!view) return -1;
    ID3D11Resource* resource = nullptr;
    view->GetResource(&resource);
    if (!resource) return -1;
    const int slot = TextureSlot(resource);
    resource->Release();
    return slot;
}

// The texture of the render target bound to slot 0 of `context`, or -1.
int BoundTarget(ID3D11DeviceContext* context) {
    ID3D11RenderTargetView* view = nullptr;
    context->OMGetRenderTargets(1, &view, nullptr);
    const int slot = ViewTexture(view);
    if (view) view->Release();
    return slot;
}

// The texture behind shader resource 0 of the pixel (`compute` false) or compute shader, or -1.
int ShaderInput(ID3D11DeviceContext* context, bool compute) {
    ID3D11ShaderResourceView* view = nullptr;
    if (compute) {
        context->CSGetShaderResources(0, 1, &view);
    } else {
        context->PSGetShaderResources(0, 1, &view);
    }
    const int slot = ViewTexture(view);
    if (view) view->Release();
    return slot;
}

signed char Small(int v) {
    return static_cast<signed char>(v);
}

void Push(const Event& e) {
    const LONG64 index = InterlockedIncrement64(&g_eventCount) - 1;
    g_events[index % kEvents] = e;
}

// The game's own OMSetRenderTargets (from the skipped range): counted by thread, and a first view whose texture has the swap chain's
// size is noted as the game's last full-size target (the candidate for the frame it hands to NVIDIA's layer). Only such textures get a
// slot; a texture seen before is found without asking d3d11 again.
void NoteGameTarget(ID3D11RenderTargetView* view) {
    if (!g_d3dProbeOn) return;
    __try {
        InterlockedIncrement64(&g_gameTargets[ThreadSlot()]);
        if (!view || !g_backWidth) return;
        ID3D11Resource* resource = nullptr;
        view->GetResource(&resource);
        if (!resource) return;
        int slot = -1;
        for (int i = 0; i < kTextures; ++i) {
            void* const seen = g_textures[i].id;
            if (!seen) break;
            if (seen == resource) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            D3D11_RESOURCE_DIMENSION dimension = D3D11_RESOURCE_DIMENSION_UNKNOWN;
            resource->GetType(&dimension);
            if (dimension == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
                D3D11_TEXTURE2D_DESC desc = {};
                static_cast<ID3D11Texture2D*>(resource)->GetDesc(&desc);
                if (desc.Width == g_backWidth && desc.Height == g_backHeight) slot = TextureSlot(resource);
            }
        }
        resource->Release();
        if (slot >= 0 && slot < kTextures) {
            InterlockedIncrement64(&g_textures[slot].asGameTarget);
            InterlockedExchange(&g_lastGameTarget, slot);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_d3dProbeOn, 0);
    }
}

// Every hook ends here for a call from outside the skipped range. `newTarget`: OMSetRenderTargets' first view; `fence` and `value`:
// Signal's and Wait's.
void Record(int method, void* returnAddress, ID3D11DeviceContext* context, ID3D11Resource* source, ID3D11Resource* dest,
            ID3D11RenderTargetView* newTarget, ID3D11Fence* fence = nullptr, UINT64 value = 0) {
    if (!g_d3dProbeOn) return;
    __try {
        const auto caller = reinterpret_cast<ULONG_PTR>(returnAddress);
        const int thread = ThreadSlot();
        InterlockedIncrement64(&g_counts[method][thread]);
        InterlockedIncrement64(&g_recorded);
        const int site = SiteSlot(returnAddress, method, thread);
        if (method == kDraw && In(caller, g_selfBase, g_selfEnd)) return;   // the meters' own draws: counted, kept out of the list
        Event e = {};
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        e.tick = now.QuadPart;
        e.method = Small(method);
        e.thread = Small(thread);
        e.context = Small(PointerSlot(g_contexts, kContexts, context));
        e.site = Small(site);
        int src = TextureSlot(source);
        int dst = TextureSlot(dest);
        if (method == kOMSetRenderTargets) dst = ViewTexture(newTarget);
        if (method == kDispatch && context) src = ShaderInput(context, true);
        if (method == kDraw && context && In(caller, g_makerBase, g_makerEnd)) src = ShaderInput(context, false);
        const int target = context && method != kOMSetRenderTargets ? BoundTarget(context) : -1;
        e.source = Small(src);
        e.dest = Small(dst);
        e.target = Small(target);
        e.fence = Small(PointerSlot(g_fences, kFences, fence));
        e.value = value;
        e.gameTarget = Small(g_lastGameTarget);
        if (src >= 0 && src < kTextures) InterlockedIncrement64(&g_textures[src].asSource);
        if (dst >= 0 && dst < kTextures) InterlockedIncrement64(&g_textures[dst].asDest);
        if (target >= 0 && target < kTextures) InterlockedIncrement64(&g_textures[target].asTarget);
        Push(e);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_d3dProbeOn, 0);   // the worker's next block says the probe stopped
    }
}

// The original of entry `m` for a call through `context`: the one kept for the table the object points at now; for a table the probe
// never patched (d3d11 copied a hook into a new table) the first one kept.
void* OriginalFor(const void* context, int m) {
    void** const current = *static_cast<void** const*>(context);
    void* first = nullptr;
    for (int i = 0; i < kTables; ++i) {
        void** const entries = g_tables[i].entries;
        if (!entries) break;
        void* const original = g_tables[i].original[m];
        if (entries == current && original) return original;
        if (!first) first = original;
    }
    return first;
}

template <int M, typename Fn>
Fn Original(const void* context) {
    return reinterpret_cast<Fn>(OriginalFor(context, M));
}

LONG64 RewatchNow();

// Inside the hooks d3d11 leaves in place: watches again what was put back, counted by the call and whether before (`after` 0) or after
// it. Only on the thread that presents (NVIDIA's in the game), the thread the meters' drawer runs on, so a re-watch never falls between
// the drawer's two state swaps: while its state is in, d3d11 has other functions in the table, and a hook of another thread already
// under way would call the wrong one.
void RewatchAround(int method, int after) {
    if (!g_d3dProbeOn || !g_context || static_cast<LONG>(GetCurrentThreadId()) != g_presentThread) return;
    __try {
        const LONG64 switched = RewatchNow();
        if (switched) InterlockedAdd64(&g_putBackAround[method][after], switched);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_d3dProbeOn, 0);
    }
}

void STDMETHODCALLTYPE HookDraw(ID3D11DeviceContext* c, UINT count, UINT start) {
    void* const from = _ReturnAddress();
    if (Watched(from)) Record(kDraw, from, c, nullptr, nullptr, nullptr);
    Original<kDraw, decltype(&HookDraw)>(c)(c, count, start);
}
void STDMETHODCALLTYPE HookOMSetRenderTargets(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* views,
                                              ID3D11DepthStencilView* depth) {
    void* const from = _ReturnAddress();
    RewatchAround(kOMSetRenderTargets, 0);
    if (Watched(from)) {
        Record(kOMSetRenderTargets, from, c, nullptr, nullptr, n > 0 && views ? views[0] : nullptr);
    } else {
        NoteGameTarget(n > 0 && views ? views[0] : nullptr);
    }
    Original<kOMSetRenderTargets, decltype(&HookOMSetRenderTargets)>(c)(c, n, views, depth);
    RewatchAround(kOMSetRenderTargets, 1);
}
void STDMETHODCALLTYPE HookDispatch(ID3D11DeviceContext* c, UINT x, UINT y, UINT z) {
    void* const from = _ReturnAddress();
    if (Watched(from)) Record(kDispatch, from, c, nullptr, nullptr, nullptr);
    Original<kDispatch, decltype(&HookDispatch)>(c)(c, x, y, z);
}
void STDMETHODCALLTYPE HookCopySubresourceRegion(ID3D11DeviceContext* c, ID3D11Resource* dst, UINT dstSub, UINT x, UINT y, UINT z,
                                                 ID3D11Resource* src, UINT srcSub, const D3D11_BOX* box) {
    void* const from = _ReturnAddress();
    if (Watched(from)) Record(kCopySubresourceRegion, from, c, src, dst, nullptr);
    Original<kCopySubresourceRegion, decltype(&HookCopySubresourceRegion)>(c)(c, dst, dstSub, x, y, z, src, srcSub, box);
}
void STDMETHODCALLTYPE HookCopyResource(ID3D11DeviceContext* c, ID3D11Resource* dst, ID3D11Resource* src) {
    void* const from = _ReturnAddress();
    if (Watched(from)) Record(kCopyResource, from, c, src, dst, nullptr);
    Original<kCopyResource, decltype(&HookCopyResource)>(c)(c, dst, src);
}
void STDMETHODCALLTYPE HookResolveSubresource(ID3D11DeviceContext* c, ID3D11Resource* dst, UINT dstSub, ID3D11Resource* src, UINT srcSub,
                                              DXGI_FORMAT format) {
    void* const from = _ReturnAddress();
    if (Watched(from)) Record(kResolveSubresource, from, c, src, dst, nullptr);
    Original<kResolveSubresource, decltype(&HookResolveSubresource)>(c)(c, dst, dstSub, src, srcSub, format);
}
void STDMETHODCALLTYPE HookFlush(ID3D11DeviceContext* c) {
    void* const from = _ReturnAddress();
    RewatchAround(kFlush, 0);
    if (Watched(from)) Record(kFlush, from, c, nullptr, nullptr, nullptr);
    Original<kFlush, decltype(&HookFlush)>(c)(c);
    RewatchAround(kFlush, 1);
}
void STDMETHODCALLTYPE HookCopySubresourceRegion1(ID3D11DeviceContext1* c, ID3D11Resource* dst, UINT dstSub, UINT x, UINT y, UINT z,
                                                  ID3D11Resource* src, UINT srcSub, const D3D11_BOX* box, UINT flags) {
    void* const from = _ReturnAddress();
    if (Watched(from)) Record(kCopySubresourceRegion1, from, c, src, dst, nullptr);
    Original<kCopySubresourceRegion1, decltype(&HookCopySubresourceRegion1)>(c)(c, dst, dstSub, x, y, z, src, srcSub, box, flags);
}
void STDMETHODCALLTYPE HookFlush1(ID3D11DeviceContext3* c, D3D11_CONTEXT_TYPE type, HANDLE event) {
    void* const from = _ReturnAddress();
    RewatchAround(kFlush1, 0);
    if (Watched(from)) Record(kFlush1, from, c, nullptr, nullptr, nullptr);
    Original<kFlush1, decltype(&HookFlush1)>(c)(c, type, event);
    RewatchAround(kFlush1, 1);
}
// A fence passed to Signal or Wait: its slot (a reference taken the first time) and the value asked. Any thread.
void NoteFence(ID3D11Fence* fence, UINT64 value, bool wait) {
    if (!g_d3dProbeOn || !fence) return;
    __try {
        const int slot = PointerSlot(g_fences, kFences, fence);
        if (slot < 0 || slot >= kFences) return;
        if (!g_fenceObjects[slot] &&
            InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(&g_fenceObjects[slot]), fence, nullptr) == nullptr) {
            fence->AddRef();
        }
        g_asked[slot] = value;
        if (wait) InterlockedExchange(&g_waitSincePresent, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_d3dProbeOn, 0);
    }
}

HRESULT STDMETHODCALLTYPE HookSignal(ID3D11DeviceContext4* c, ID3D11Fence* fence, UINT64 value) {
    void* const from = _ReturnAddress();
    if (fence && (fence == g_ours || In(reinterpret_cast<ULONG_PTR>(from), g_selfBase, g_selfEnd))) {
        return Original<kSignal, decltype(&HookSignal)>(c)(c, fence, value);   // the probe's own, or the frame drawer's (frame_draw.h)
    }
    RewatchAround(kSignal, 0);
    if (Watched(from)) NoteFence(fence, value, false);
    if (Watched(from)) Record(kSignal, from, c, nullptr, nullptr, nullptr, fence, value);
    const HRESULT hr = Original<kSignal, decltype(&HookSignal)>(c)(c, fence, value);
    RewatchAround(kSignal, 1);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookWait(ID3D11DeviceContext4* c, ID3D11Fence* fence, UINT64 value) {
    void* const from = _ReturnAddress();
    RewatchAround(kWait, 0);
    if (Watched(from)) NoteFence(fence, value, true);
    if (Watched(from)) Record(kWait, from, c, nullptr, nullptr, nullptr, fence, value);
    const HRESULT hr = Original<kWait, decltype(&HookWait)>(c)(c, fence, value);
    RewatchAround(kWait, 1);
    return hr;
}

void* const kHooks[kPresent] = {
    reinterpret_cast<void*>(&HookDraw), reinterpret_cast<void*>(&HookOMSetRenderTargets), reinterpret_cast<void*>(&HookDispatch),
    reinterpret_cast<void*>(&HookCopySubresourceRegion), reinterpret_cast<void*>(&HookCopyResource),
    reinterpret_cast<void*>(&HookResolveSubresource), reinterpret_cast<void*>(&HookFlush),
    reinterpret_cast<void*>(&HookCopySubresourceRegion1), reinterpret_cast<void*>(&HookFlush1), reinterpret_cast<void*>(&HookSignal),
    reinterpret_cast<void*>(&HookWait),
};

// "d3d11.dll+0x1234" for a code address (worker thread only).
void Where(const void* address, char* out, size_t size) {
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH] = L"";
    if (!address || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                        static_cast<LPCWSTR>(address), &module) ||
        !GetModuleFileNameW(module, path, MAX_PATH)) {
        snprintf(out, size, "%p (in no module)", address);
        return;
    }
    const wchar_t* name = wcsrchr(path, L'\\');
    char name8[MAX_PATH * 3];
    snprintf(out, size, "%s+0x%llX", LogUtf8(name ? name + 1 : path, name8, sizeof(name8)),
             static_cast<unsigned long long>(reinterpret_cast<const BYTE*>(address) - reinterpret_cast<const BYTE*>(module)));
}

// Watches every entry of `table` that is not already the hook: how many were switched, -1 when the list of tables is full. Worker thread.
int WatchTable(void** table, int* added) {
    int index = -1;
    for (int i = 0; i < kTables; ++i) {
        if (g_tables[i].entries == table) {
            index = i;
            break;
        }
    }
    *added = 0;
    if (index < 0) {
        if (g_tableCount >= kTables) return -1;
        index = g_tableCount;
        g_tables[index].entries = table;
        InterlockedIncrement(&g_tableCount);
        *added = 1;
    }
    int switched = 0;
    for (int m = 0; m < kPresent; ++m) {
        if (!g_hasFences && (m == kSignal || m == kWait)) continue;
        if (table[kSlots[m]] == kHooks[m]) continue;
        char was[MAX_PATH * 3 + 32];
        Where(table[kSlots[m]], was, sizeof(was));
        if (PatchSlot(table, kSlots[m], kHooks[m], &g_tables[index].original[m])) {
            ++switched;
            static int linesLeft = 24;   // entries put back: the first few named, then only counted
            if (*added || linesLeft-- > 0) {
                Log("d3d11 probe: %s (entry %d of table %d) was %s", kNames[m], kSlots[m], index, was);
            }
        } else if (table[kSlots[m]] != kHooks[m]) {   // (the frame thread may have watched it again meanwhile)
            Log("d3d11 probe: %s (entry %d of table %d) could not be watched (was %s)", kNames[m], kSlots[m], index, was);
        }
    }
    return switched;
}

// Watches again, at once and without a log line, every entry of the context's current table that was put back; how many. Any thread.
LONG64 RewatchNow() {
    LONG64 switched = 0;
    void** const table = *reinterpret_cast<void** const*>(g_context);
    for (int i = 0; i < kTables; ++i) {
        if (g_tables[i].entries != table) continue;
        for (int m = 0; m < kPresent; ++m) {
            if (!g_hasFences && (m == kSignal || m == kWait)) continue;
            if (table[kSlots[m]] != kHooks[m] && PatchSlot(table, kSlots[m], kHooks[m], &g_tables[i].original[m])) ++switched;
        }
        break;
    }
    return switched;
}

}  // namespace

bool D3dProbeInstall(IDXGISwapChain* real, HMODULE maker) {
    if (!real || !maker) {
        Log("d3d11 probe: not installed: %s", real ? "the module that asked for the swap chain is not known" : "no swap chain is bound");
        return false;
    }
    ID3D11Device* device = nullptr;
    if (FAILED(real->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&device))) || !device) {
        Log("d3d11 probe: not installed: the swap chain the mod is bound to is not a Direct3D 11 one");
        return false;
    }
    ID3D11DeviceContext* context = nullptr;
    device->GetImmediateContext(&context);
    if (!context) {
        device->Release();
        Log("d3d11 probe: not installed: the device has no immediate context");
        return false;
    }
    ID3D11DeviceContext4* context4 = nullptr;
    g_hasFences = SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext4), reinterpret_cast<void**>(&context4)));
    if (context4) {
        g_context4 = context4;   // the same object as the immediate context, which the device holds
        context4->Release();
        ID3D11Device5* device5 = nullptr;
        if (SUCCEEDED(device->QueryInterface(__uuidof(ID3D11Device5), reinterpret_cast<void**>(&device5))) && device5) {
            if (FAILED(device5->CreateFence(0, D3D11_FENCE_FLAG_NONE, __uuidof(ID3D11Fence), reinterpret_cast<void**>(&g_ours)))) {
                g_ours = nullptr;
            }
            device5->Release();
        }
    }
    ID3D11Texture2D* buffer = nullptr;
    if (SUCCEEDED(real->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer))) && buffer) {
        g_backBuffer = buffer;
        D3D11_TEXTURE2D_DESC desc = {};
        buffer->GetDesc(&desc);
        g_backWidth = desc.Width;
        g_backHeight = desc.Height;
        buffer->Release();
    }

    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&D3dProbeInstall), &self);
    const HMODULE exe = GetModuleHandleW(nullptr);
    ModuleRange(maker, &g_makerBase, &g_makerEnd);
    if (self) ModuleRange(self, &g_selfBase, &g_selfEnd);
    if (exe && exe != maker) ModuleRange(exe, &g_skipBase, &g_skipEnd);
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_qpcPerMs = frequency.QuadPart / 1000 > 0 ? frequency.QuadPart / 1000 : 1;

    void** table = *reinterpret_cast<void***>(context);
    char tableAt[MAX_PATH * 3 + 32], makerAt[MAX_PATH * 3 + 32];
    Where(table, tableAt, sizeof(tableAt));
    Where(maker, makerAt, sizeof(makerAt));
    Log("d3d11 probe: on ([debug] d3d11_probe=1, log only): the immediate context's function table is at %s; calls from %s are recorded; "
        "the swap chain the mod is bound to was asked for by %s; device %p, context %p (context 0 below), the swap chain's buffer 0 %p",
        tableAt, g_skipEnd ? "everywhere but the game's program" : "everywhere (the program itself asked for the swap chain)", makerAt,
        static_cast<void*>(device), static_cast<void*>(context), g_backBuffer);
    PointerSlot(g_contexts, kContexts, context);
    InterlockedExchange(&g_d3dProbeOn, 1);
    int added = 0;
    const int patched = WatchTable(table, &added);
    // The game's device holds its immediate context for the whole session; the probe keeps the address only (D3dProbeTick reads the
    // object's table pointer, guarded).
    g_context = context;
    context->Release();
    device->Release();
    Log("d3d11 probe: %d of %d entries watched%s; %s", patched, g_hasFences ? kPresent : kPresent - 2,
        g_hasFences ? "" : " (the device has no fences, so Signal and Wait are not)",
        g_ours ? "the probe's own fence is signalled after the meters' drawing at each present (round 3)"
               : "no fence of the probe's own could be made, so whether the meters' drawing had finished is not measured");
    return patched > 0;
}

void D3dProbeRewatch() {
    if (!g_d3dProbeOn || !g_context) return;
    __try {
        const LONG64 switched = RewatchNow();
        if (switched) InterlockedAdd64(&g_rewatched, switched);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_d3dProbeOn, 0);
    }
}

void D3dProbeTick() {
    if (!g_context) return;
    void** table = nullptr;
    __try {
        table = *reinterpret_cast<void** const*>(g_context);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        table = nullptr;
    }
    if (!table) return;
    int added = 0;
    const int switched = WatchTable(table, &added);
    if (switched < 0) {
        static bool told = false;
        if (!told) {
            told = true;
            Log("d3d11 probe: the context moved to a fifth function table; it is not watched");
        }
    } else if (added) {
        char at[MAX_PATH * 3 + 32];
        Where(table, at, sizeof(at));
        Log("d3d11 probe: the context now uses another function table (table %ld, at %s); %d entries watched there", g_tableCount - 1, at,
            switched);
    } else if (switched > 0) {
        InterlockedExchangeAdd(&g_putBack, switched);
    }
}

namespace {

// How far every fence has got, at `point` of a present (presenting thread).
void SampleFences(int point) {
    if (point == 0) g_pairPosition = InterlockedExchange(&g_waitSincePresent, 0) ? 0 : 1;
    const int position = g_pairPosition;
    Sample sample = {};
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    sample.tick = now.QuadPart;
    sample.point = static_cast<signed char>(point);
    sample.position = static_cast<signed char>(position);
    int pattern = 0;
    for (int i = 0; i <= kFences; ++i) {
        ID3D11Fence* const fence = i == kOurs ? g_ours : g_fenceObjects[i];
        if (!fence || (i == kOurs && !g_asked[kOurs])) continue;
        const LONG64 delta = static_cast<LONG64>(fence->GetCompletedValue() - g_asked[i]);
        sample.delta[i] = delta;
        if (delta < 0) InterlockedIncrement64(&g_behind[point][position][i]);
        if (delta > 0) InterlockedIncrement64(&g_ahead[point][position][i]);
        const int digit = delta < 0 ? 1 : delta > 0 ? 2 : 0;
        if (i < kPatternFences) {
            int weight = 1;
            for (int k = 0; k < i; ++k) weight *= 3;
            pattern += digit * weight;
        } else if (i == kOurs) {
            pattern += digit * 243;
        }
    }
    InterlockedIncrement64(&g_patterns[point][position][pattern]);
    InterlockedIncrement64(&g_samples[point][position]);
    const LONG64 index = InterlockedIncrement64(&g_sampleCount) - 1;
    g_sampleRing[index % kSamples] = sample;
    // After the meters were drawn: the probe's own fence goes into the context's queue behind them.
    if (point == 1 && g_ours && g_context4) {
        const UINT64 value = g_asked[kOurs] + 1;
        g_asked[kOurs] = value;
        g_context4->Signal(g_ours, value);
    }
}

}  // namespace

void D3dProbeNotePresent(int after) {
    if (!g_d3dProbeOn) return;
    __try {
        if (g_hasFences && static_cast<LONG>(GetCurrentThreadId()) == g_presentThread) SampleFences(after);
        if (g_context && after == 2) {
            // Presenting rewrites the context's table (seen in the test host, 2026-12-13): watched again on the way back.
            const LONG64 switched = RewatchNow();
            if (switched) InterlockedAdd64(&g_putBackAtPresent[2], switched);
        } else if (g_context) {
            void** const table = *reinterpret_cast<void** const*>(g_context);
            LONG64 putBack = 0;
            for (int i = 0; i < kTables; ++i) {
                if (g_tables[i].entries != table) continue;
                for (int m = 0; m < kPresent; ++m) {
                    if (!g_hasFences && (m == kSignal || m == kWait)) continue;
                    if (table[kSlots[m]] != kHooks[m]) ++putBack;
                }
                break;
            }
            if (putBack) InterlockedAdd64(&g_putBackAtPresent[after ? 1 : 0], putBack);
        }
        if (after != 1) return;
        InterlockedExchange(&g_presentThread, static_cast<LONG>(GetCurrentThreadId()));
        const int thread = ThreadSlot();
        InterlockedIncrement64(&g_counts[kPresent][thread]);
        Event e = {};
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        e.tick = now.QuadPart;
        e.method = Small(kPresent);
        e.thread = Small(thread);
        e.context = e.site = e.source = e.dest = e.target = e.fence = -1;
        e.gameTarget = Small(g_lastGameTarget);
        Push(e);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_d3dProbeOn, 0);
    }
}

void D3dProbeReport() {
    Log("d3d11 probe: %llu calls recorded so far%s; %ld function table(s) seen; entries found put back and watched again: %lld after the "
        "meters' state swaps, %ld at the once-a-second look; found put back when a present arrived %lld and after the frame work %lld "
        "(counted only), and watched again when the present came back %lld",
        static_cast<unsigned long long>(g_recorded), g_d3dProbeOn ? "" : " (STOPPED after a fault while recording; the game was not affected)",
        g_tableCount, static_cast<LONG64>(g_rewatched), g_putBack, static_cast<LONG64>(g_putBackAtPresent[0]),
        static_cast<LONG64>(g_putBackAtPresent[1]), static_cast<LONG64>(g_putBackAtPresent[2]));
    char line[900];
    int put = snprintf(line, sizeof(line), "d3d11 probe: entries found put back and watched again inside the calls d3d11 leaves watched "
                                         "(before / after the call):");
    for (int m = 0; m < kPresent && put > 0 && put < 800; ++m) {
        const LONG64 before = g_putBackAround[m][0], after = g_putBackAround[m][1];
        if (before || after) put += snprintf(line + put, sizeof(line) - static_cast<size_t>(put), " %s %lld / %lld", kNames[m], before, after);
    }
    Log("%s", line);
    for (int t = 0; t <= kThreads; ++t) {
        const LONG id = t < kThreads ? g_threadIds[t] : 0;
        if (t < kThreads && id == 0) continue;
        int n = snprintf(line, sizeof(line), "d3d11 probe: thread %d (%s %lu):", t, t < kThreads ? "id" : "beyond the table",
                         static_cast<unsigned long>(id));
        bool any = false;
        for (int m = 0; m < kMethods && n > 0 && n < 800; ++m) {
            const LONG64 c = g_counts[m][t];
            if (c) {
                n += snprintf(line + n, sizeof(line) - static_cast<size_t>(n), " %s %lld", kNames[m], c);
                any = true;
            }
        }
        if (g_gameTargets[t] && n > 0 && n < 800) {
            n += snprintf(line + n, sizeof(line) - static_cast<size_t>(n), "; the game's own OMSetRenderTargets %lld",
                          static_cast<LONG64>(g_gameTargets[t]));
            any = true;
        }
        if (any) Log("%s", line);
    }
    char where[MAX_PATH * 3 + 32];
    for (int i = 0; i < kSites; ++i) {
        const Site& s = g_sites[i];
        if (!s.address) continue;
        Where(s.address, where, sizeof(where));
        Log("d3d11 probe: call site %d at %s: %s %lld times, thread bits 0x%lX", i, where,
            s.method >= 0 && s.method < kMethods ? kNames[s.method] : "?", static_cast<LONG64>(s.count), static_cast<unsigned long>(s.threads));
    }
    for (int i = 0; i < kFences; ++i) {
        if (g_fences[i]) Log("d3d11 probe: fence %d %p", i, g_fences[i]);
    }
    static const char* const kPointNames[kPoints] = {"before the meters", "after the meters", "after the present"};
    for (int point = 0; point < kPoints; ++point) {
        for (int position = 0; position < 2; ++position) {
            const LONG64 total = g_samples[point][position];
            const LONG64 samples = total - g_lastSamples[point][position];
            g_lastSamples[point][position] = total;
            if (!samples) continue;
            int at = snprintf(line, sizeof(line), "d3d11 probe: %s present of a pair, %s, %lld samples in this block; per fence behind / "
                                                  "ahead of what was asked:", position ? "second" : "first", kPointNames[point], samples);
            for (int i = 0; i <= kFences && at > 0 && at < 800; ++i) {
                if (i < kFences && !g_fenceObjects[i]) continue;
                if (i == kOurs && !g_ours) continue;
                const LONG64 behind = g_behind[point][position][i] - g_lastBehind[point][position][i];
                const LONG64 ahead = g_ahead[point][position][i] - g_lastAhead[point][position][i];
                g_lastBehind[point][position][i] += behind;
                g_lastAhead[point][position][i] += ahead;
                if (i == kOurs) {
                    at += snprintf(line + at, sizeof(line) - static_cast<size_t>(at), " ours %lld / %lld", behind, ahead);
                } else {
                    at += snprintf(line + at, sizeof(line) - static_cast<size_t>(at), " fence %d %lld / %lld", i, behind, ahead);
                }
            }
            Log("%s", line);
            // The patterns of this block, most frequent first (at most eight), as "=" equal, "-" behind, "+" ahead per fence.
            LONG64 counts[kPatterns];
            for (int k = 0; k < kPatterns; ++k) {
                const LONG64 now = g_patterns[point][position][k];
                counts[k] = now - g_lastPatterns[point][position][k];
                g_lastPatterns[point][position][k] = now;
            }
            at = snprintf(line, sizeof(line), "d3d11 probe:   patterns (fences 0-4 and ours; = equal, - behind, + ahead):");
            for (int shown = 0; shown < 8 && at > 0 && at < 800; ++shown) {
                int best = -1;
                for (int k = 0; k < kPatterns; ++k) {
                    if (counts[k] > 0 && (best < 0 || counts[k] > counts[best])) best = k;
                }
                if (best < 0) break;
                char signs[7];
                int code = best;
                for (int d = 0; d < 6; ++d) {
                    signs[d] = "=-+"[code % 3];
                    code /= 3;
                }
                signs[6] = 0;
                at += snprintf(line + at, sizeof(line) - static_cast<size_t>(at), " %s %lld", signs, counts[best]);
                counts[best] = 0;
            }
            Log("%s", line);
        }
    }
    for (int i = 0; i < kTextures; ++i) {
        const Texture& t = g_textures[i];
        if (!t.id || t.described != 2) continue;
        Log("d3d11 probe: texture %d %p%s: dimension %d, %ux%u, format %u, bind 0x%X, misc 0x%X, usage %u, mips %u, samples %u; "
            "read %lld, written %lld, the render target at %lld calls, the game's own render target %lld times",
            i, t.id, t.id == g_backBuffer ? " (the swap chain's buffer 0)" : "", t.dimension, t.width, t.height, t.format, t.bind, t.misc,
            t.usage, t.mips, t.samples, static_cast<LONG64>(t.asSource), static_cast<LONG64>(t.asDest), static_cast<LONG64>(t.asTarget),
            static_cast<LONG64>(t.asGameTarget));
    }
    // The last calls, oldest first: at most kEventsShown, only those since the last block, in the first blocks only.
    const LONG64 total = g_eventCount;
    if (g_reports++ < kBlocksWithEvents && total > g_reportedEvents) {
        LONG64 from = total - kEventsShown;
        if (from < g_reportedEvents) from = g_reportedEvents;
        if (from < total - kEvents) from = total - kEvents;
        const LONG64 base = g_events[from % kEvents].tick;
        Log("d3d11 probe: the last %lld calls (milliseconds from the first; thread, context, call site, textures and fences by the numbers "
            "above; read: copied from, or the shader's first input; written: copied into, or the new render target; target: bound at the "
            "call; game: the full-size texture the game itself bound last; fence and value: Signal's and Wait's):",
            total - from);
        for (LONG64 i = from; i < total; ++i) {
            const Event& e = g_events[i % kEvents];
            const LONG64 us = (e.tick - base) * 1000 / g_qpcPerMs;
            Log("d3d11 probe:   %5lld.%03lld %-22s thread %d context %d site %d read %d written %d target %d game %d fence %d value %llu",
                us / 1000, us % 1000, e.method >= 0 && e.method < kMethods ? kNames[e.method] : "?", e.thread, e.context, e.site, e.source,
                e.dest, e.target, e.gameTarget, e.fence, static_cast<unsigned long long>(e.value));
        }
    }
    g_reportedEvents = total;
    // The latest fence samples, in the same blocks as the list of calls.
    const LONG64 samples = g_sampleCount;
    if (g_reports <= kBlocksWithEvents && samples > g_reportedSamples) {
        LONG64 from = samples - kSamplesShown;
        if (from < g_reportedSamples) from = g_reportedSamples;
        if (from < samples - kSamples) from = samples - kSamples;
        const LONG64 base = g_sampleRing[from % kSamples].tick;
        Log("d3d11 probe: the last %lld fence samples (milliseconds from the first; for each fence what it had completed minus what was "
            "asked of it; ours: the probe's own, signalled after the meters):", samples - from);
        for (LONG64 i = from; i < samples; ++i) {
            const Sample& x = g_sampleRing[i % kSamples];
            const LONG64 us = (x.tick - base) * 1000 / g_qpcPerMs;
            Log("d3d11 probe:   %5lld.%03lld %s, %-17s f0 %lld f1 %lld f2 %lld f3 %lld f4 %lld f5 %lld ours %lld", us / 1000, us % 1000,
                x.position ? "second" : "first ", x.point >= 0 && x.point < kPoints ? kPointNames[x.point] : "?", x.delta[0], x.delta[1],
                x.delta[2], x.delta[3], x.delta[4], x.delta[5], x.delta[kOurs]);
        }
    }
    g_reportedSamples = samples;
}
