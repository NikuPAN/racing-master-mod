#pragma once

// Reading Unreal Engine 4.26's two global tables from inside the game, read only:
//
//   * the name pool (FNamePool): every name the engine knows ("Object", "GetEngineRPM", "BP_10022_C");
//   * the object array (GUObjectArray): every UObject, as 24-byte items in chunks of 65536.
//
// Neither is exported, so both are found by looking at the executable's own writable data for a block
// that has the shape of the table and holds what only the real table holds (the names "None" and
// "ByteProperty" first in the pool; objects whose names resolve through the pool in the array). The
// shapes are UE 4.26's; what the scan cannot confirm (an object's name, class and outer fields; the
// UStruct super-class field) is calibrated against objects every Unreal game has ("Object", "Class",
// "Struct", "Field", "Function"), so a game that deviates is reported, not guessed at.
//
// All reading goes through ReadMemory (guarded). Worker thread only: a sweep over the object array is
// tens of milliseconds.

#include "memread.h"

#include <cstdint>

namespace meters {
namespace gamemem {

struct UeLayout {
    // UObject.
    uint32_t objIndex = 0x0C;    // InternalIndex
    uint32_t objClass = 0x10;    // ClassPrivate
    uint32_t objName = 0x18;     // NamePrivate: FName { ComparisonIndex, Number }
    uint32_t objOuter = 0x20;    // OuterPrivate
    // UStruct: UObject, UField::Next, FStructBaseChain (two words), then SuperStruct. Calibrated.
    uint32_t structSuper = 0x40;
    // FNamePool.Entries (FNameEntryAllocator): SRWLOCK, CurrentBlock, CurrentByteCursor, Blocks[].
    uint32_t poolCurrentBlock = 0x08;
    uint32_t poolCursor = 0x0C;
    uint32_t poolBlocks = 0x10;
    // One name in a block, as this game builds it (read from its memory, 2026-11-29): a 4-byte id (the entry's own
    // index), a 2-byte header (bit 0 wide, the length in the bits above it), the characters; the next entry starts
    // on a 4-byte boundary, so an index counts 4 bytes. (Standard UE 4.26 has no id and the length in bits 6-15.)
    uint32_t entryHeaderAt = 4;
    uint32_t entryCharsAt = 6;
    uint32_t entryLenShift = 1;
    uint32_t entryLenMask = 0x3FF;
    uint32_t entryStride = 4;
    // FUObjectArray.ObjObjects (FChunkedFixedUObjectArray).
    uint32_t arrayObjects = 0x10;       // FUObjectItem** Objects
    uint32_t arrayMaxElements = 0x20;
    uint32_t arrayNumElements = 0x24;
    uint32_t arrayMaxChunks = 0x28;
    uint32_t arrayNumChunks = 0x2C;
    uint32_t itemSize = 24;             // FUObjectItem
    uint32_t chunkItems = 65536;
};

class UeReader {
public:
    // Looks in `ranges` (the executable's writable sections) for the name pool and the object array and
    // calibrates the object layout. Logs what it found or why not. True when both tables are usable.
    bool Find(const Range* ranges, int count);

    bool Ready() const { return namePool_ != 0 && objectArray_ != 0 && calibrated_; }
    uintptr_t NamePoolAddress() const { return namePool_; }
    uintptr_t ObjectArrayAddress() const { return objectArray_; }
    const UeLayout& Layout() const { return layout_; }

    // The name for a comparison index, narrow names only. False when unreadable or wide.
    bool NameString(uint32_t comparisonIndex, char* out, size_t capacity) const;
    // The name of a UObject / its class / its outer. False when unreadable.
    bool ObjectName(uintptr_t object, char* out, size_t capacity) const;
    uintptr_t ClassOf(uintptr_t object) const;
    uintptr_t OuterOf(uintptr_t object) const;
    uintptr_t SuperOf(uintptr_t structObject) const;
    // `cls` is `base` or derives from it (up to a sane depth).
    bool IsSubclass(uintptr_t cls, uintptr_t base) const;

    uint32_t NumObjects() const;
    // The object at `index` of the array (0 when the slot is empty or unreadable).
    uintptr_t ObjectAt(uint32_t index) const;

    // Calls visit(context, object, index) for every live object. Fast: reads the array a chunk at a time.
    // visit returns false to stop. Returns false if stopped.
    using VisitFn = bool (*)(void* context, uintptr_t object, uint32_t index);
    bool ForEachObject(VisitFn visit, void* context) const;

    // Calls visit(context, comparisonIndex, name) for every narrow name in the name pool, block by block, oldest first (wide names are
    // stepped over). In a block the walk ends at the first entry of length 0 (the unused rest of a block) or at the end of what is readable.
    // Reads the whole pool (a few MB): worker thread, once in a while. visit returns false to stop. Returns false if stopped.
    using NameVisitFn = bool (*)(void* context, uint32_t comparisonIndex, const char* name);
    bool ForEachName(NameVisitFn visit, void* context) const;

    // Is `object` still the live object of its slot (the array's item for its index points back to it)?
    bool StillAlive(uintptr_t object) const;

    // Writes the first `size` bytes of an object to the log, in hex, under `what` (for builds whose layout differs).
    void LogObjectBytes(const char* what, uintptr_t object, size_t size) const;

    // The first object whose name is `name` and whose class is named `className` (a sweep). 0 if none.
    uintptr_t FindObject(const char* name, const char* className) const;

    // For a build whose pool is not laid out as UE 4.26's: looks everywhere in writable memory for the first two
    // names side by side, then for pointers to them, and logs what surrounds both. Returns how many pointers to
    // those names it logged. Run once per game run by Find when the pool is not found; public for the tests.
    int DiagnoseNamePool(const Range* ranges, int count);

private:
    bool FindNamePool(const Range* ranges, int count);
    bool FindObjectArray(const Range* ranges, int count);
    bool Calibrate();

    UeLayout layout_;
    uintptr_t namePool_ = 0;
    uintptr_t objectArray_ = 0;
    bool calibrated_ = false;
    bool diagnosed_ = false;
};

}  // namespace gamemem
}  // namespace meters
