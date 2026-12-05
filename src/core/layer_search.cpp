// Finding a driver's layer in memory, log only (layer_search.h).

#include "layer_search.h"

#include "log.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

namespace {

constexpr size_t kChunkBytes = 1u << 20;                  // read a region a megabyte at a time
constexpr ULONGLONG kTimeLimitMs = 20000;                  // stop after this long, and say so
constexpr unsigned long long kByteLimit = 24ull << 30;     // or after this much
constexpr uint32_t kLookBack = 0x400;                      // how far before a place the object's start is looked for
constexpr int kMaxSlots = 64;
constexpr unsigned kMaxPlaces = 256;

struct Image {
    uintptr_t base = 0;
    uintptr_t end = 0;
    int codeCount = 0;
    uintptr_t codeStart[16] = {};
    uintptr_t codeEnd[16] = {};

    bool Contains(uintptr_t a) const { return a >= base && a < end; }
    bool InCode(uintptr_t a) const {
        for (int i = 0; i < codeCount; ++i) {
            if (a >= codeStart[i] && a < codeEnd[i]) return true;
        }
        return false;
    }
    bool InData(uintptr_t a) const { return Contains(a) && !InCode(a); }
};

// The image of a module loaded in this process, from its own headers (always mapped and readable while it is loaded).
bool ReadImage(HMODULE module, Image* image) {
    if (!module) return false;
    const auto base = reinterpret_cast<uintptr_t>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    image->base = base;
    image->end = base + nt->OptionalHeader.SizeOfImage;
    image->codeCount = 0;
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections && image->codeCount < 16; ++i, ++section) {
        if (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            const uintptr_t start = base + section->VirtualAddress;
            const DWORD size = section->Misc.VirtualSize ? section->Misc.VirtualSize : section->SizeOfRawData;
            image->codeStart[image->codeCount] = start;
            image->codeEnd[image->codeCount] = start + size;
            ++image->codeCount;
        }
    }
    return image->codeCount > 0;
}

HMODULE ModuleOf(uintptr_t address) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &module)) {
        return nullptr;
    }
    return module;
}

// A read of this process's own memory that fails instead of faulting (a region may be freed while it is read).
bool ReadOwn(uintptr_t at, void* out, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(at), out, size, &got) && got == size;
}

bool ReadWord(uintptr_t at, uintptr_t* out) {
    return ReadOwn(at, out, sizeof(*out));
}

// The words to look for and what was found.
struct Scan {
    const uintptr_t* targets = nullptr;
    int targetCount = 0;
    unsigned counts[8] = {};
    uintptr_t places[kMaxPlaces] = {};   // places holding targets[0] (pass 1 only)
    unsigned placeCount = 0;
    bool keepPlaces = false;
};

// Reads every committed, private, read-write region of the process (skipping the search's own buffer and this thread's stack)
// and counts the words equal to a target.
void ScanPrivate(Scan* scan, uintptr_t* buffer, ULONGLONG deadline, LayerSearchResult* stats) {
    ULONG_PTR stackLow = 0, stackHigh = 0;
    GetCurrentThreadStackLimits(&stackLow, &stackHigh);
    const auto bufferStart = reinterpret_cast<uintptr_t>(buffer);
    uintptr_t at = 0x10000;
    MEMORY_BASIC_INFORMATION info;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<LPCVOID>(at), &info, sizeof(info)) == sizeof(info)) {
        const auto regionStart = reinterpret_cast<uintptr_t>(info.BaseAddress);
        const uintptr_t regionEnd = regionStart + info.RegionSize;
        at = regionEnd;
        if (info.State != MEM_COMMIT || info.Type != MEM_PRIVATE || (info.Protect & 0xFF) != PAGE_READWRITE) continue;
        if (info.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) {
            ++stats->regionsSkipped;
            continue;
        }
        if (regionStart == bufferStart || (regionStart < stackHigh && regionEnd > stackLow)) continue;
        if (GetTickCount64() > deadline || stats->bytesRead > kByteLimit) {
            stats->stoppedEarly = true;
            return;
        }
        ++stats->regionsRead;
        for (uintptr_t chunk = regionStart; chunk < regionEnd; chunk += kChunkBytes) {
            const size_t size = static_cast<size_t>(regionEnd - chunk < kChunkBytes ? regionEnd - chunk : kChunkBytes);
            if (!ReadOwn(chunk, buffer, size)) break;   // the region changed under the read: go on with the next one
            stats->bytesRead += size;
            const size_t words = size / sizeof(uintptr_t);
            for (size_t i = 0; i < words; ++i) {
                const uintptr_t word = buffer[i];
                for (int t = 0; t < scan->targetCount; ++t) {
                    if (word != scan->targets[t]) continue;
                    ++scan->counts[t];
                    if (scan->keepPlaces && t == 0 && scan->placeCount < kMaxPlaces) {
                        scan->places[scan->placeCount++] = chunk + i * sizeof(uintptr_t);
                    }
                }
            }
        }
    }
}

// The object around `place`: the nearest word at or before it (within kLookBack) that points into `image`'s data at a table whose
// first three entries are code of `image`. False when there is none.
bool ObjectAround(uintptr_t place, const Image& image, uintptr_t* object, uintptr_t* table) {
    for (uint32_t back = 0; back <= kLookBack; back += 8) {
        uintptr_t word = 0;
        if (!ReadWord(place - back, &word)) return false;
        if ((word & 7) != 0 || !image.InData(word)) continue;
        uintptr_t entries[3] = {};
        if (!ReadOwn(word, entries, sizeof(entries))) continue;
        if (image.InCode(entries[0]) && image.InCode(entries[1]) && image.InCode(entries[2])) {
            *object = place - back;
            *table = word;
            return true;
        }
    }
    return false;
}

// The same for any loaded module, for the places that are not in an object of the maker.
void NearestTable(uintptr_t place, uintptr_t* table, uint32_t* back) {
    *table = 0;
    *back = 0;
    for (uint32_t b = 8; b <= kLookBack; b += 8) {
        uintptr_t word = 0;
        if (!ReadWord(place - b, &word)) return;
        if ((word & 7) != 0) continue;
        Image image;
        if (!ReadImage(ModuleOf(word), &image) || !image.InData(word)) continue;
        uintptr_t first = 0;
        if (ReadWord(word, &first) && image.InCode(first)) {
            *table = word;
            *back = b;
            return;
        }
    }
}

// "NvPresent64.dll+0x1234" for an address, or the bare address outside every module.
void Describe(uintptr_t address, char* out, int size) {
    const HMODULE module = ModuleOf(address);
    wchar_t path[MAX_PATH] = L"";
    if (!module || !GetModuleFileNameW(module, path, MAX_PATH)) {
        snprintf(out, static_cast<size_t>(size), "%p (no module)", reinterpret_cast<void*>(address));
        return;
    }
    const wchar_t* name = wcsrchr(path, L'\\');
    char name8[MAX_PATH * 3];
    snprintf(out, static_cast<size_t>(size), "%s+0x%llX", LogUtf8(name ? name + 1 : path, name8, sizeof(name8)),
             static_cast<unsigned long long>(address - reinterpret_cast<uintptr_t>(module)));
}

}  // namespace

bool LayerSearch(const void* chain, HMODULE maker, LayerSearchResult* out) {
    *out = LayerSearchResult{};
    Image image;
    if (!chain || !ReadImage(maker, &image)) return false;
    auto* buffer = static_cast<uintptr_t*>(VirtualAlloc(nullptr, kChunkBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!buffer) return false;
    const HANDLE thread = GetCurrentThread();
    const int priority = GetThreadPriority(thread);
    SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
    const ULONGLONG start = GetTickCount64();
    const ULONGLONG deadline = start + kTimeLimitMs;

    // Pass 1: every place that holds the real swap chain's address.
    static Scan first;   // worker only; too large for the stack
    first = Scan{};
    const uintptr_t chainWord = reinterpret_cast<uintptr_t>(chain);
    first.targets = &chainWord;
    first.targetCount = 1;
    first.keepPlaces = true;
    ScanPrivate(&first, buffer, deadline, out);
    out->places = first.counts[0];

    for (unsigned i = 0; i < first.placeCount; ++i) {
        const uintptr_t place = first.places[i];
        uintptr_t object = 0, table = 0;
        if (!ObjectAround(place, image, &object, &table)) {
            if (out->others < 6) {
                auto& other = out->other[out->others++];
                other.place = place;
                NearestTable(place, &other.nearestTable, &other.back);
            }
            continue;
        }
        bool known = false;
        for (int c = 0; c < out->candidates; ++c) known = known || out->found[c].object == object;
        if (known || out->candidates >= 8) continue;
        LayerCandidate& found = out->found[out->candidates++];
        found.object = object;
        found.pointerAt = static_cast<uint32_t>(place - object);
        found.table = table;
        uintptr_t entries[kMaxSlots] = {};
        int readable = kMaxSlots;
        while (readable > 0 && !ReadOwn(table, entries, sizeof(uintptr_t) * static_cast<size_t>(readable))) readable /= 2;
        found.codeSlots = 0;
        while (found.codeSlots < readable && image.InCode(entries[found.codeSlots])) ++found.codeSlots;
        found.present = found.codeSlots > 8 ? entries[8] : 0;
        found.present1 = found.codeSlots > 22 ? entries[22] : 0;
    }

    // Pass 2: how many places hold each candidate's address (the one the game presents to is held by the game's renderer).
    if (out->candidates > 0 && !out->stoppedEarly) {
        static Scan second;
        second = Scan{};
        uintptr_t objects[8] = {};
        for (int c = 0; c < out->candidates; ++c) objects[c] = out->found[c].object;
        second.targets = objects;
        second.targetCount = out->candidates;
        ScanPrivate(&second, buffer, deadline, out);
        for (int c = 0; c < out->candidates; ++c) out->found[c].references = second.counts[c];
    }

    out->elapsedMs = static_cast<unsigned>(GetTickCount64() - start);
    SetThreadPriority(thread, priority);
    VirtualFree(buffer, 0, MEM_RELEASE);
    return true;
}

const LayerSearchResult* LayerSearchLog(const void* chain, HMODULE maker) {
    char makerName[MAX_PATH * 3] = "";
    Describe(reinterpret_cast<uintptr_t>(maker), makerName, sizeof(makerName));
    if (char* plus = strstr(makerName, "+0x")) *plus = '\0';
    Log("layer search (the owner's choice of 2026-12-05): looking in memory for the object the game presents to: one of "
        "%s's objects that holds the swap chain %p it presents",
        makerName, chain);
    static LayerSearchResult result;   // worker only
    if (!LayerSearch(chain, maker, &result)) {
        Log("layer search: could not start (the module that made the swap chain is not a loaded image, or no memory for the search)");
        return nullptr;
    }
    Log("layer search: read %llu MB of this process's private memory in %u ms (%u regions, %u skipped as write-combined or uncached%s); "
        "%u places hold the swap chain's address, %d of them inside an object whose function table is in %s",
        result.bytesRead >> 20, result.elapsedMs, result.regionsRead, result.regionsSkipped,
        result.stoppedEarly ? "; STOPPED at the time or size limit, so the search is incomplete" : "", result.places, result.candidates,
        makerName);
    for (int c = 0; c < result.candidates; ++c) {
        const LayerCandidate& found = result.found[c];
        char table[MAX_PATH * 3], present[MAX_PATH * 3], present1[MAX_PATH * 3];
        Describe(found.table, table, sizeof(table));
        Describe(found.present, present, sizeof(present));
        Describe(found.present1, present1, sizeof(present1));
        Log("layer search: candidate %d: object %p, the swap chain's address at +0x%X, function table %s with %d entries in a row in its "
            "code (a swap chain has 18, a swap chain 1 has 29); Present %s, Present1 %s; %u other places hold the object's address",
            c + 1, reinterpret_cast<void*>(found.object), found.pointerAt, table, found.codeSlots,
            found.present ? present : "(not reached)", found.present1 ? present1 : "(not reached)", found.references);
    }
    for (int o = 0; o < result.others; ++o) {
        const auto& other = result.other[o];
        if (other.nearestTable) {
            char table[MAX_PATH * 3];
            Describe(other.nearestTable, table, sizeof(table));
            Log("layer search: another place holding it: %p, inside an object of function table %s whose start is 0x%X bytes before it",
                reinterpret_cast<void*>(other.place), table, other.back);
        } else {
            Log("layer search: another place holding it: %p, with no function table within 0x400 bytes before it",
                reinterpret_cast<void*>(other.place));
        }
    }
    if (result.candidates == 0) {
        Log("layer search: no object of %s holds the swap chain within 0x400 bytes of its start; the places above are where to look next",
            makerName);
    }
    return &result;
}

int LayerSearchPick(const LayerSearchResult& result, const char** reason) {
    if (result.stoppedEarly) {
        *reason = "the search was cut short, so another object may have been missed";
        return -1;
    }
    int pick = -1;
    int count = 0;
    for (int c = 0; c < result.candidates; ++c) {
        const LayerCandidate& found = result.found[c];
        if (found.codeSlots >= 18 && found.present != 0 && found.references > 0) {
            pick = c;
            ++count;
        }
    }
    if (count == 0) {
        *reason = "no candidate has a swap chain's function table and is held by something else";
        return -1;
    }
    if (count > 1) {
        *reason = "more than one candidate looks like a swap chain, so the mod cannot tell which one the game presents to";
        return -1;
    }
    *reason = "";
    return pick;
}
