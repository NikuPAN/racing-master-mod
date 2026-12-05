#pragma once

// Looking for a driver's layer that the creation watch did not see (the owner's decision of 2026-12-05,
// docs/agent-notes/present-probe.md, "Finding the stand-in in memory").
//
// With NVIDIA Smooth Motion on in the owner's game, NvPresent64.dll makes the real swap chain itself (the creation watch sees
// that, at NvPresent64.dll's request) and hands the game a stand-in of its own, which the watch never sees. The game presents
// to the stand-in; NVIDIA's thread presents the real swap chain with the game's frames and frames it generates. The mod can
// only draw on what NVIDIA presents, and its generated frames are made from game frames without the meters: the blink.
//
// To draw before NVIDIA, the mod needs the stand-in. The stand-in must know the real swap chain, so it holds its address: this
// search reads the process's own private read-write memory for that address and reports every place that holds it inside an
// object whose function table is in the module that asked for the real swap chain (NvPresent64.dll in the game). The search
// itself writes nothing and calls no code of the layer. Step 1 (2026-12-05) only logged; the owner's game run found one clear
// candidate, and the owner then agreed to attach (step 2, the same day): LayerSearchPick names the one candidate that can be
// the stand-in, and the hud worker confirms it and hands it to PresentHookAdoptLayer, the path the creation watch uses for a
// layer it sees being made.
//
// Worker thread only: it reads every private read-write region of the process once or twice (a few hundred MB to a few GB),
// at below-normal priority, and takes a second or more. Write-combined and uncached memory is skipped (slow to read and never
// an object's home).

#include <windows.h>

#include <stdint.h>

struct LayerCandidate {
    uintptr_t object;        // the address of the object's first word (its function table)
    uint32_t pointerAt;      // where in the object the real swap chain's address sits
    uintptr_t table;         // the object's function table
    int codeSlots;           // how many entries in a row, from the first, point into the module's code
    uintptr_t present;       // entry 8 (IDXGISwapChain::Present) when codeSlots reaches it, else 0
    uintptr_t present1;      // entry 22 (IDXGISwapChain1::Present1) when codeSlots reaches it, else 0
    unsigned references;     // places elsewhere in private memory that hold the object's address
};

struct LayerSearchResult {
    unsigned long long bytesRead;
    unsigned regionsRead;
    unsigned regionsSkipped;   // write-combined or uncached
    unsigned places;           // places holding the real swap chain's address
    bool stoppedEarly;         // the time or size limit was reached
    unsigned elapsedMs;
    int candidates;            // filled entries of found (at most 8)
    LayerCandidate found[8];
    int others;                // places not inside such an object, described in other (at most 6)
    struct Other {
        uintptr_t place;
        uintptr_t nearestTable;   // the nearest word before it (within 0x400 bytes) that points into a loaded module's data and
        uint32_t back;            // whose target's first entry is code of that module; 0 when none. back = place - that word's address.
    } other[6];
};

// Searches for objects of `maker` (the module that asked for the real swap chain) that hold `chain`. False when `maker` is not
// a loaded module's image or the search could not start.
bool LayerSearch(const void* chain, HMODULE maker, LayerSearchResult* out);

// Runs LayerSearch and writes what it found to mod.log (one line per candidate). Worker thread. The result (kept until the
// next call), or null when the search could not start.
const LayerSearchResult* LayerSearchLog(const void* chain, HMODULE maker);

// The one candidate that can be the object the game presents to: a function table with at least a swap chain's 18 entries in
// the module's code (Present, entry 8, among them), an object held somewhere else (the game's renderer holds it), and a
// search that was not cut short. -1 when none or more than one qualify; `reason` then says which, in plain words.
int LayerSearchPick(const LayerSearchResult& result, const char** reason);
