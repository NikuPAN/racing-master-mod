#pragma once

// Reading this process's own memory, safely: the meters read the game's car state, and the game frees,
// moves and rewrites memory without telling anybody. Every read here is guarded (structured exception
// handling), so a pointer gone stale is a `false`, never a crash of the game.
//
// Read only. Nothing in src/meters/gamemem ever writes to the game's memory, calls game code or hooks it.

#include "car_decode.h"

#include <cstddef>
#include <cstdint>

namespace meters {
namespace gamemem {

struct Range {
    uintptr_t begin = 0;
    uintptr_t end = 0;   // one past the last byte
    bool Contains(uintptr_t a) const { return a >= begin && a < end; }
    size_t Size() const { return end > begin ? static_cast<size_t>(end - begin) : 0; }
};

// Copies `size` bytes from `address`. False when any part is unreadable (no exception escapes).
bool ReadMemory(uintptr_t address, void* out, size_t size);

// ReadMemory as a car_decode Reader.
Reader ProcessReader();

template <class T>
bool Get(uintptr_t address, T* value) {
    return ReadMemory(address, value, sizeof(T));
}

// A pointer a Unreal object or table can plausibly hold: user-space, 8-aligned, not tiny.
inline bool LooksLikePointer(uint64_t p) {
    return p >= 0x10000 && p < 0x00007FFFFFFFFFFFull && (p & 7) == 0;
}

// One section of a loaded image.
struct Section {
    Range range;
    bool writable = false;
    bool executable = false;
};

struct ImageInfo {
    uintptr_t base = 0;
    size_t size = 0;
    static constexpr int kMaxSections = 32;
    Section sections[kMaxSections];
    int count = 0;

    bool Contains(uintptr_t a) const { return a >= base && a < base + size; }
};

// The sections of the loaded image at `base` (read from its headers in memory).
bool ParseImage(uintptr_t base, ImageInfo* out);
// The executable the process started from (the game itself, or the test program).
bool MainImage(ImageInfo* out);

// Calls `visit(bytes, size, address)` for every readable piece of `range`, in pieces of at most `piece`
// bytes (pieces overlap by `overlap` bytes so a structure straddling two pieces is still seen whole).
// Unreadable pieces are skipped page by page. `visit` returns false to stop. Returns false if stopped.
using ChunkFn = bool (*)(void* context, const uint8_t* bytes, size_t size, uintptr_t address);
bool ForEachReadable(const Range& range, size_t piece, size_t overlap, ChunkFn visit, void* context);

}  // namespace gamemem
}  // namespace meters
