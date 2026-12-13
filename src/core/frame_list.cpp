#include "frame_list.h"

#include <stdio.h>

#include "log.h"

volatile LONG g_frameListOn = 0;

namespace {

// A ring of the latest presents. The worker drains it about once a second; at 240 presents a second it holds about 4.5 minutes.
constexpr LONG64 kSlots = 1 << 16;
constexpr unsigned long long kMaxFileBytes = 200ull * 1024 * 1024;
constexpr DWORD kTextBytes = 1 << 20;   // one drain's text; flushed to the file whenever it fills

struct Slot {
    volatile LONG64 seq;   // the record's number + 1 once its fields are written; 0 while empty
    FrameListEntry entry;
};

Slot* g_ring = nullptr;
volatile LONG64 g_next = 0;   // the next record's number (presenting threads)
LONG64 g_read = 0;            // the next record the worker writes
unsigned long long g_lost = 0;
unsigned long long g_written = 0;
HANDLE g_file = INVALID_HANDLE_VALUE;
char* g_text = nullptr;
DWORD g_textUsed = 0;
bool g_full = false;

const char* OutcomeName(int outcome) {
    // ProbeOutcome (present_probe.h), in its order.
    static const char* const kNames[] = {"drawn", "not drawn", "other swap chain", "another thread inside", "off", "other thread", "under the layer"};
    return outcome >= 0 && outcome < 7 ? kNames[outcome] : "?";
}

bool Flush() {
    if (g_textUsed == 0) return true;
    DWORD done = 0;
    const bool ok = WriteFile(g_file, g_text, g_textUsed, &done, nullptr) && done == g_textUsed;
    g_written += g_textUsed;
    g_textUsed = 0;
    return ok;
}

bool Append(const char* line, int length) {
    if (length <= 0) return true;
    if (g_textUsed + static_cast<DWORD>(length) > kTextBytes && !Flush()) return false;
    CopyMemory(g_text + g_textUsed, line, static_cast<SIZE_T>(length));
    g_textUsed += static_cast<DWORD>(length);
    return true;
}

}  // namespace

bool FrameListStart() {
    const wchar_t* dir = LogDirectory();
    if (!dir || !dir[0] || lstrlenW(dir) + 40 >= MAX_PATH) {
        Log("frame list: asked for ([debug] frame_list=1) but there is no folder to write to; it stays off");
        return false;
    }
    g_ring = static_cast<Slot*>(VirtualAlloc(nullptr, sizeof(Slot) * kSlots, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    g_text = static_cast<char*>(VirtualAlloc(nullptr, kTextBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!g_ring || !g_text) {
        Log("frame list: asked for ([debug] frame_list=1) but its %u MB could not be reserved; it stays off",
            static_cast<unsigned>((sizeof(Slot) * kSlots + kTextBytes) >> 20));
        return false;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%s\\frames-%04u%02u%02u-%02u%02u%02u.csv", dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    g_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    char path8[MAX_PATH * 3] = "";
    LogUtf8(path, path8, sizeof(path8));
    if (g_file == INVALID_HANDLE_VALUE) {
        Log("frame list: asked for ([debug] frame_list=1) but %s could not be made (error %lu); it stays off", path8, GetLastError());
        return false;
    }
    LARGE_INTEGER frequency = {};
    QueryPerformanceFrequency(&frequency);
    char line[512];
    const int n = snprintf(line, sizeof(line),
                           "# Racing Master Mod frame list; QueryPerformanceFrequency %lld; started %04u-%02u-%02u %02u:%02u:%02u\r\n"
                           "number,enter_qpc,call_qpc,back_qpc,swap_chain,thread,entry,sync_interval,flags,via_layer,outcome,result\r\n",
                           frequency.QuadPart, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    Append(line, n);
    Flush();
    InterlockedExchange(&g_frameListOn, 1);
    Log("frame list: on ([debug] frame_list=1): every present the frame hook sees is written to %s (log only; at most 200 MB)", path8);
    return true;
}

void FrameListRecord(const FrameListEntry& e) {
    const LONG64 number = InterlockedIncrement64(&g_next) - 1;
    Slot& slot = g_ring[number & (kSlots - 1)];
    InterlockedExchange64(&slot.seq, 0);   // being written: the worker skips it until the number below is in
    slot.entry = e;
    InterlockedExchange64(&slot.seq, number + 1);
}

void FrameListDrain() {
    if (!g_frameListOn || g_full) return;
    const LONG64 end = InterlockedCompareExchange64(&g_next, 0, 0);
    if (end - g_read > kSlots) {
        g_lost += static_cast<unsigned long long>(end - kSlots - g_read);
        g_read = end - kSlots;
    }
    char line[256];
    while (g_read < end) {
        Slot& slot = g_ring[g_read & (kSlots - 1)];
        if (InterlockedCompareExchange64(&slot.seq, 0, 0) != g_read + 1) break;   // still being written: next time
        const FrameListEntry e = slot.entry;
        if (InterlockedCompareExchange64(&slot.seq, 0, 0) != g_read + 1) {   // overwritten while copied: lost
            ++g_lost;
            ++g_read;
            continue;
        }
        const int n = snprintf(line, sizeof(line), "%lld,%lld,%lld,%lld,%p,%lu,%s,%u,0x%X,%d,%s,0x%08lX\r\n", g_read, e.enter, e.call, e.back,
                               e.swapChain, e.thread, e.entry ? "Present1" : "Present", e.syncInterval, e.flags, e.viaLayer,
                               OutcomeName(e.outcome), static_cast<unsigned long>(e.result));
        if (!Append(line, n)) break;
        ++g_read;
    }
    const bool ok = Flush();
    static bool lostLogged = false;
    if (g_lost != 0 && !lostLogged) {
        lostLogged = true;
        Log("frame list: %llu presents were overwritten before they could be written (the worker fell behind); the file has a gap", g_lost);
    }
    if (!ok || g_written >= kMaxFileBytes) {
        g_full = true;
        InterlockedExchange(&g_frameListOn, 0);
        Log(ok ? "frame list: the file reached 200 MB, so nothing more is written this session (%llu presents were lost before that)"
               : "frame list: the file could not be written to, so nothing more is written this session (%llu presents were lost before that)",
            g_lost);
    }
}
