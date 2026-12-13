#pragma once

// The frame list ([debug] frame_list=1; the owner's choice of 2026-12-13, docs/agent-notes/present-probe.md, "The frame list"): one
// line per present the frame hook sees, for the whole session, written to %LOCALAPPDATA%\RacingMasterMod\frames-<date>-<time>.csv.
// Log only: it changes nothing the hook does. Its times are QueryPerformanceCounter values, the clock PresentMon writes with
// --qpc_time, so the two lists of one race can be matched present by present: which presents Windows showed that the hook never
// saw, and which it saw and did not draw on.
//
// Threads: FrameListStart and FrameListDrain on the worker only (file I/O); FrameListRecord on any presenting thread (an
// interlocked increment and plain stores into a ring made at start: no lock, no allocation, no system call).

#include <windows.h>

extern volatile LONG g_frameListOn;   // set by FrameListStart once the ring and the file exist; read by the hook per present

struct FrameListEntry {
    LONGLONG enter = 0;   // QPC: the hook was entered
    LONGLONG call = 0;    // QPC: the mod's frame work is done and the real Present is called
    LONGLONG back = 0;    // QPC: the real Present returned
    void* swapChain = nullptr;
    DWORD thread = 0;
    UINT syncInterval = 0;
    UINT flags = 0;
    HRESULT result = S_OK;
    int entry = 0;        // 0 Present, 1 Present1
    int viaLayer = 0;     // 1: through a layer's own table (present_hook.h)
    int outcome = 0;      // ProbeOutcome (present_probe.h)
};

// Worker, before the hook is installed. Makes the ring and the file and logs the file's full path. False (with a log line) when
// either cannot be made; the list then stays off.
bool FrameListStart();
// Any presenting thread, only while g_frameListOn.
void FrameListRecord(const FrameListEntry& e);
// Worker, about once a second: writes what was recorded since the last call. Stops (with a log line) at 200 MB.
void FrameListDrain();
