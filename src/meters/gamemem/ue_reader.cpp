#include "ue_reader.h"

#include "../../core/log.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace meters {
namespace gamemem {

namespace {

constexpr size_t kScanPiece = 1u << 20;   // 1 MiB reads while scanning data sections
constexpr size_t kScanOverlap = 0x100;    // a table straddling two pieces is still seen whole

uint32_t U32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
uint64_t U64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}

// ---- finding the name pool ----------------------------------------------------------------------------------

// The entry at `offset` in `bytes` has the narrow name `text`, in this game's entry format (see UeLayout).
bool EntryIs(const UeLayout& l, const uint8_t* bytes, size_t offset, const char* text) {
    const size_t length = std::strlen(text);
    uint16_t header;
    std::memcpy(&header, bytes + offset + l.entryHeaderAt, 2);
    if ((header & 1) || ((header >> l.entryLenShift) & l.entryLenMask) != length) return false;
    return std::memcmp(bytes + offset + l.entryCharsAt, text, length) == 0;
}

// Where the entry after one that starts at `offset` and has a name of `length` characters begins.
size_t AlignedEnd(const UeLayout& l, size_t offset, size_t length) {
    return (offset + l.entryCharsAt + length + l.entryStride - 1) / l.entryStride * l.entryStride;
}

struct PoolScan {
    const UeLayout* layout;
    uintptr_t found;
};

bool PoolVisit(void* context, const uint8_t* bytes, size_t size, uintptr_t address) {
    PoolScan* scan = static_cast<PoolScan*>(context);
    const UeLayout& l = *scan->layout;
    for (size_t off = 0; off + l.poolBlocks + 8 <= size; off += 8) {
        const uint32_t currentBlock = U32(bytes + off + l.poolCurrentBlock);
        const uint32_t cursor = U32(bytes + off + l.poolCursor);
        const uint64_t block0 = U64(bytes + off + l.poolBlocks);
        if (currentBlock >= 8192 || cursor > 0x100000 || !LooksLikePointer(block0)) continue;
        // Block 0 begins with the first two names the engine registers: "None", then "ByteProperty".
        uint8_t head[48];
        if (!ReadMemory(static_cast<uintptr_t>(block0), head, sizeof(head))) continue;
        if (!EntryIs(l, head, 0, "None") || !EntryIs(l, head, AlignedEnd(l, 0, 4), "ByteProperty")) continue;
        uint64_t current = 0;
        if (!ReadMemory(address + off + l.poolBlocks + 8ull * currentBlock, &current, 8) || !LooksLikePointer(current)) continue;
        scan->found = address + off;
        return false;
    }
    return true;
}

// ---- finding the object array ---------------------------------------------------------------------------------

struct ArrayScan {
    const UeLayout* layout;
    uintptr_t found;
};

bool ArrayShapeOk(const UeLayout& l, const uint8_t* b) {
    const uint64_t objects = U64(b + l.arrayObjects);
    const uint32_t maxElements = U32(b + l.arrayMaxElements);
    const uint32_t numElements = U32(b + l.arrayNumElements);
    const uint32_t maxChunks = U32(b + l.arrayMaxChunks);
    const uint32_t numChunks = U32(b + l.arrayNumChunks);
    if (!LooksLikePointer(objects)) return false;
    if (maxElements < l.chunkItems || maxElements > (64u << 20) || (maxElements % l.chunkItems) != 0) return false;
    if (maxChunks != maxElements / l.chunkItems) return false;
    if (numElements < 5000 || numElements > maxElements) return false;
    if (numChunks != (numElements + l.chunkItems - 1) / l.chunkItems) return false;
    return true;
}

bool ArrayVisit(void* context, const uint8_t* bytes, size_t size, uintptr_t address) {
    ArrayScan* scan = static_cast<ArrayScan*>(context);
    const UeLayout& l = *scan->layout;
    for (size_t off = 0; off + l.arrayNumChunks + 4 <= size; off += 8) {
        if (!ArrayShapeOk(l, bytes + off)) continue;
        // The shape alone turns up in random data now and then: the first chunk must be readable too, and
        // the caller then checks that the objects in it have names the name pool can read.
        uint64_t chunk0 = 0;
        if (!ReadMemory(static_cast<uintptr_t>(U64(bytes + off + l.arrayObjects)), &chunk0, 8) || !LooksLikePointer(chunk0)) continue;
        uint8_t item0[24];
        if (!ReadMemory(static_cast<uintptr_t>(chunk0), item0, sizeof(item0))) continue;
        scan->found = address + off;
        return false;
    }
    return true;
}

// ---- when the name pool is not where UE 4.26 puts it: a report of what is there instead -----------------------
//
// The scan above insists on UE 4.26's exact shape. When it finds nothing, this looks for the one thing every
// pool has, the first two names ("None", then "ByteProperty") next to each other, anywhere in writable memory,
// and then for whatever holds a pointer to them, and writes down what surrounds both. Read only, one time per
// run of the game, and the log then says how this build lays its pool out.

constexpr int kMaxClues = 6;
constexpr int kMaxSlotLines = 12;

struct ClueScan {
    uintptr_t none[kMaxClues];   // the address of the "None" of each hit
    int hits;
    uintptr_t slots[kMaxSlotLines];
    int slotCount;
    uintptr_t exeBegin, exeEnd;
};

void Hex(const uint8_t* bytes, size_t n, char* out, size_t capacity) {
    size_t at = 0;
    for (size_t i = 0; i < n && at + 4 < capacity; ++i) {
        at += static_cast<size_t>(std::snprintf(out + at, capacity - at, "%02X%s", bytes[i], (i + 1) % 8 == 0 && i + 1 < n ? " " : ""));
    }
    out[at < capacity ? at : capacity - 1] = '\0';
}

// Where an address is, in words a person can use: inside the program (as an offset from its start) or elsewhere
// (the region it is in).
void Where(const ClueScan& scan, uintptr_t address, char* out, size_t capacity) {
    if (address >= scan.exeBegin && address < scan.exeEnd) {
        std::snprintf(out, capacity, "the program's data +0x%llX", static_cast<unsigned long long>(address - scan.exeBegin));
        return;
    }
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == sizeof(info)) {
        std::snprintf(out, capacity, "memory outside the program (region of 0x%llX bytes, %s, +0x%llX into it)",
                      static_cast<unsigned long long>(info.RegionSize), info.Type == MEM_PRIVATE ? "private" : "mapped",
                      static_cast<unsigned long long>(address - reinterpret_cast<uintptr_t>(info.BaseAddress)));
        return;
    }
    std::snprintf(out, capacity, "an address that cannot be described");
}

bool ClueFind(void* context, const uint8_t* bytes, size_t size, uintptr_t address) {
    ClueScan* scan = static_cast<ClueScan*>(context);
    for (size_t i = 16; i + 12 <= size; ++i) {
        const void* b = std::memchr(bytes + i, 'B', size - 12 - i + 1);
        if (b == nullptr) break;
        i = static_cast<size_t>(static_cast<const uint8_t*>(b) - bytes);
        if (std::memcmp(bytes + i, "ByteProperty", 12) != 0) continue;
        for (size_t gap = 0; gap <= 12; ++gap) {   // "None", then the next entry's header (2 bytes in 4.26), then the "B"
            if (i < gap + 4 || std::memcmp(bytes + i - gap - 4, "None", 4) != 0) continue;
            const uintptr_t none = address + (i - gap - 4);
            bool known = false;
            for (int k = 0; k < scan->hits; ++k) known = known || scan->none[k] == none;
            if (!known && scan->hits < kMaxClues) scan->none[scan->hits++] = none;
            break;
        }
    }
    return scan->hits < kMaxClues;
}

bool ClueSlots(void* context, const uint8_t* bytes, size_t size, uintptr_t address) {
    ClueScan* scan = static_cast<ClueScan*>(context);
    for (size_t off = 0; off + 8 <= size; off += 8) {
        const uint64_t v = U64(bytes + off);
        if (v < 0x10000) continue;
        for (int k = 0; k < scan->hits; ++k) {
            // The block begins a header's width (2 or 4 bytes) before the "None", or at the "None".
            if (v + 8 < scan->none[k] || v > scan->none[k]) continue;
            const uintptr_t slot = address + off;
            bool known = false;
            for (int j = 0; j < scan->slotCount; ++j) known = known || scan->slots[j] == slot;
            if (known || scan->slotCount >= kMaxSlotLines) continue;
            scan->slots[scan->slotCount++] = slot;
            char where[160], words[200];
            Where(*scan, slot, where, sizeof(where));
            uint8_t around[56] = {};
            const uintptr_t from = slot >= 0x20 ? slot - 0x20 : slot;
            ReadMemory(from, around, sizeof(around));
            Hex(around, sizeof(around), words, sizeof(words));
            Log("meters: name table clue: the first names are pointed to from %s (the pointer is %llu bytes before the \"None\"); "
                "the 56 bytes from 0x20 before it: %s",
                where, static_cast<unsigned long long>(scan->none[k] - v), words);
        }
    }
    return true;
}

// Every committed, writable piece of memory in this process (the program's data and the heap).
template <class Fn>
void ForEachWritableRegion(Fn&& visitRegion) {
    uintptr_t at = 0x10000;
    MEMORY_BASIC_INFORMATION info;
    uint64_t seen = 0;
    while (at < 0x00007FFFFFFE0000ull && seen < (24ull << 30) &&
           VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info)) == sizeof(info)) {
        const uintptr_t begin = reinterpret_cast<uintptr_t>(info.BaseAddress);
        const uintptr_t next = begin + info.RegionSize;
        const DWORD p = info.Protect;
        const bool writable = (p & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
        if (info.State == MEM_COMMIT && writable && (p & (PAGE_GUARD | PAGE_NOACCESS | PAGE_WRITECOMBINE)) == 0 &&
            (info.Type == MEM_PRIVATE || info.Type == MEM_IMAGE)) {
            seen += info.RegionSize;
            Range r = {begin, next};
            if (!visitRegion(r)) return;
        }
        if (next <= at) break;
        at = next;
    }
}

bool PrintableName(const char* s) {
    if (!s[0]) return false;
    for (const char* p = s; *p; ++p) {
        if (static_cast<unsigned char>(*p) < 0x20 || static_cast<unsigned char>(*p) > 0x7E) return false;
    }
    return true;
}

}  // namespace

bool UeReader::FindNamePool(const Range* ranges, int count) {
    PoolScan scan = {&layout_, 0};
    for (int i = 0; i < count && scan.found == 0; ++i) {
        ForEachReadable(ranges[i], kScanPiece, kScanOverlap, &PoolVisit, &scan);
    }
    namePool_ = scan.found;
    return namePool_ != 0;
}

int UeReader::DiagnoseNamePool(const Range* ranges, int count) {
    ClueScan scan = {};
    ImageInfo image;
    if (MainImage(&image)) {
        scan.exeBegin = image.base;
        scan.exeEnd = image.base + image.size;
    }
    uint64_t searchedBytes = 0;
    ForEachWritableRegion([&](const Range& r) {
        searchedBytes += r.Size();
        ForEachReadable(r, kScanPiece, kScanOverlap, &ClueFind, &scan);
        return scan.hits < kMaxClues;
    });
    uint64_t exeBytes = 0;
    for (int i = 0; i < count; ++i) exeBytes += ranges[i].Size();
    Log("meters: name table clue: searched %llu MB of writable memory (%llu MB of it the program's own data sections) for the names "
        "\"None\" and \"ByteProperty\" side by side: %d place(s) found",
        static_cast<unsigned long long>(searchedBytes >> 20), static_cast<unsigned long long>(exeBytes >> 20), scan.hits);
    for (int k = 0; k < scan.hits; ++k) {
        char where[160], words[200];
        uint8_t around[40] = {};
        Where(scan, scan.none[k], where, sizeof(where));
        ReadMemory(scan.none[k] - 4, around, sizeof(around));
        Hex(around, sizeof(around), words, sizeof(words));
        Log("meters: name table clue: place %d is in %s; the 40 bytes from 4 before the \"None\": %s", k + 1, where, words);
    }
    if (scan.hits == 0) return 0;
    ForEachWritableRegion([&](const Range& r) {
        ForEachReadable(r, kScanPiece, kScanOverlap, &ClueSlots, &scan);
        return scan.slotCount < kMaxSlotLines;
    });
    if (scan.slotCount == 0) Log("meters: name table clue: nothing in writable memory holds a pointer to the start of those names");
    return scan.slotCount;
}

bool UeReader::FindObjectArray(const Range* ranges, int count) {
    // Candidates are tried in order; one counts only when objects in it have names that resolve.
    uintptr_t skipBelow = 0;
    for (int attempt = 0; attempt < 64; ++attempt) {
        ArrayScan scan = {&layout_, 0};
        for (int i = 0; i < count && scan.found == 0; ++i) {
            Range r = ranges[i];
            if (r.end <= skipBelow) continue;
            if (r.begin < skipBelow) r.begin = skipBelow;
            ForEachReadable(r, kScanPiece, kScanOverlap, &ArrayVisit, &scan);
        }
        if (scan.found == 0) return false;
        objectArray_ = scan.found;
        int named = 0, tried = 0;
        for (uint32_t index = 0; index < 400 && tried < 64; ++index) {
            const uintptr_t object = ObjectAt(index);
            if (object == 0) continue;
            ++tried;
            char name[96];
            if (ObjectName(object, name, sizeof(name)) && PrintableName(name) && LooksLikePointer(ClassOf(object))) ++named;
        }
        if (tried >= 20 && named * 10 >= tried * 9) return true;
        skipBelow = scan.found + 8;
        objectArray_ = 0;
    }
    return false;
}

bool UeReader::Find(const Range* ranges, int count) {
    namePool_ = 0;
    objectArray_ = 0;
    calibrated_ = false;
    layout_ = UeLayout();
    if (!FindNamePool(ranges, count)) {
        Log("meters: the game's memory: the name table was not found in the executable's data");
        if (!diagnosed_) {
            diagnosed_ = true;   // once per run of the game: it reads all of the writable memory
            DiagnoseNamePool(ranges, count);
        }
        return false;
    }
    Log("meters: the game's memory: name table found");
    if (!FindObjectArray(ranges, count)) {
        Log("meters: the game's memory: the object table was not found in the executable's data");
        return false;
    }
    Log("meters: the game's memory: object table found (%u objects)", NumObjects());
    if (!Calibrate()) {
        return false;
    }
    calibrated_ = true;
    return true;
}

bool UeReader::NameString(uint32_t comparisonIndex, char* out, size_t capacity) const {
    if (namePool_ == 0 || capacity < 2) return false;
    const uint32_t block = comparisonIndex >> 16;
    const uint32_t offset = (comparisonIndex & 0xFFFF) * layout_.entryStride;
    if (block >= 8192) return false;
    uint64_t base = 0;
    if (!ReadMemory(namePool_ + layout_.poolBlocks + 8ull * block, &base, 8) || !LooksLikePointer(base)) return false;
    uint16_t header = 0;
    if (!ReadMemory(static_cast<uintptr_t>(base) + offset + layout_.entryHeaderAt, &header, 2)) return false;
    const uint32_t length = (header >> layout_.entryLenShift) & layout_.entryLenMask;
    if ((header & 1) || length == 0) return false;
    const size_t n = length < capacity - 1 ? length : capacity - 1;
    if (!ReadMemory(static_cast<uintptr_t>(base) + offset + layout_.entryCharsAt, out, n)) return false;
    out[n] = '\0';
    return true;
}

bool UeReader::ForEachName(NameVisitFn visit, void* context) const {
    if (namePool_ == 0) return true;
    uint32_t currentBlock = 0, cursor = 0;
    if (!ReadMemory(namePool_ + layout_.poolCurrentBlock, &currentBlock, 4) || !ReadMemory(namePool_ + layout_.poolCursor, &cursor, 4) || currentBlock >= 8192) {
        return true;
    }
    // A comparison index is (block << 16) | (offset / entryStride), so a block spans 65536 strides.
    const size_t blockBytes = static_cast<size_t>(layout_.entryStride) << 16;
    constexpr size_t kPieceBytes = 0x10000;
    std::vector<uint8_t> block(blockBytes);
    char name[0x400 + 1];
    for (uint32_t b = 0; b <= currentBlock; ++b) {
        uint64_t base = 0;
        if (!ReadMemory(namePool_ + layout_.poolBlocks + 8ull * b, &base, 8) || !LooksLikePointer(base)) continue;
        size_t want = b == currentBlock ? (cursor < blockBytes ? cursor : blockBytes) : blockBytes;
        // Read the block in pieces and stop at the first one that cannot be read: what came before it is still walked.
        size_t got = 0;
        while (got < want) {
            const size_t piece = want - got < kPieceBytes ? want - got : kPieceBytes;
            if (!ReadMemory(static_cast<uintptr_t>(base) + got, block.data() + got, piece)) break;
            got += piece;
        }
        size_t offset = 0;
        while (offset + layout_.entryCharsAt <= got) {
            uint16_t header = 0;
            std::memcpy(&header, block.data() + offset + layout_.entryHeaderAt, 2);
            const uint32_t length = (header >> layout_.entryLenShift) & layout_.entryLenMask;
            if (length == 0) break;
            const bool wide = (header & 1) != 0;
            const size_t bytes = static_cast<size_t>(length) * (wide ? 2 : 1);
            if (offset + layout_.entryCharsAt + bytes > got) break;
            if (!wide) {
                std::memcpy(name, block.data() + offset + layout_.entryCharsAt, length);
                name[length] = '\0';
                const uint32_t index = (b << 16) | static_cast<uint32_t>(offset / layout_.entryStride);
                if (!visit(context, index, name)) return false;
            }
            offset = (offset + layout_.entryCharsAt + bytes + layout_.entryStride - 1) / layout_.entryStride * layout_.entryStride;
        }
    }
    return true;
}

bool UeReader::ObjectName(uintptr_t object, char* out, size_t capacity) const {
    uint32_t comparison = 0;
    if (!ReadMemory(object + layout_.objName, &comparison, 4)) return false;
    return NameString(comparison, out, capacity);
}

uintptr_t UeReader::ClassOf(uintptr_t object) const {
    uint64_t p = 0;
    return ReadMemory(object + layout_.objClass, &p, 8) && LooksLikePointer(p) ? static_cast<uintptr_t>(p) : 0;
}

uintptr_t UeReader::OuterOf(uintptr_t object) const {
    uint64_t p = 0;
    return ReadMemory(object + layout_.objOuter, &p, 8) && LooksLikePointer(p) ? static_cast<uintptr_t>(p) : 0;
}

uintptr_t UeReader::SuperOf(uintptr_t structObject) const {
    uint64_t p = 0;
    return ReadMemory(structObject + layout_.structSuper, &p, 8) && LooksLikePointer(p) ? static_cast<uintptr_t>(p) : 0;
}

bool UeReader::IsSubclass(uintptr_t cls, uintptr_t base) const {
    for (int depth = 0; cls != 0 && depth < 24; ++depth) {
        if (cls == base) return true;
        cls = SuperOf(cls);
    }
    return false;
}

uint32_t UeReader::NumObjects() const {
    uint32_t n = 0;
    return objectArray_ != 0 && ReadMemory(objectArray_ + layout_.arrayNumElements, &n, 4) ? n : 0;
}

uintptr_t UeReader::ObjectAt(uint32_t index) const {
    uint64_t objects = 0;
    uint32_t numElements = 0;
    if (objectArray_ == 0 || !ReadMemory(objectArray_ + layout_.arrayObjects, &objects, 8) ||
        !ReadMemory(objectArray_ + layout_.arrayNumElements, &numElements, 4) || index >= numElements) {
        return 0;
    }
    uint64_t chunk = 0;
    if (!ReadMemory(static_cast<uintptr_t>(objects) + 8ull * (index / layout_.chunkItems), &chunk, 8) || !LooksLikePointer(chunk)) return 0;
    uint64_t object = 0;
    if (!ReadMemory(static_cast<uintptr_t>(chunk) + static_cast<uintptr_t>(index % layout_.chunkItems) * layout_.itemSize, &object, 8)) return 0;
    return LooksLikePointer(object) ? static_cast<uintptr_t>(object) : 0;
}

bool UeReader::StillAlive(uintptr_t object) const {
    uint32_t index = 0;
    if (!ReadMemory(object + layout_.objIndex, &index, 4)) return false;
    return ObjectAt(index) == object;
}

bool UeReader::ForEachObject(VisitFn visit, void* context) const {
    uint64_t objects = 0;
    const uint32_t total = NumObjects();
    if (total == 0 || !ReadMemory(objectArray_ + layout_.arrayObjects, &objects, 8)) return true;
    std::vector<uint8_t> buffer(static_cast<size_t>(layout_.chunkItems) * layout_.itemSize);
    for (uint32_t first = 0; first < total; first += layout_.chunkItems) {
        uint64_t chunk = 0;
        if (!ReadMemory(static_cast<uintptr_t>(objects) + 8ull * (first / layout_.chunkItems), &chunk, 8) || !LooksLikePointer(chunk)) continue;
        uint32_t items = total - first;
        if (items > layout_.chunkItems) items = layout_.chunkItems;
        if (!ReadMemory(static_cast<uintptr_t>(chunk), buffer.data(), static_cast<size_t>(items) * layout_.itemSize)) continue;
        for (uint32_t i = 0; i < items; ++i) {
            const uint64_t object = U64(buffer.data() + static_cast<size_t>(i) * layout_.itemSize);
            if (LooksLikePointer(object) && !visit(context, static_cast<uintptr_t>(object), first + i)) return false;
        }
    }
    return true;
}

namespace {

struct FindByName {
    const UeReader* reader;
    const char* name;
    const char* className;
    uintptr_t found;
};

bool FindVisit(void* context, uintptr_t object, uint32_t) {
    FindByName* f = static_cast<FindByName*>(context);
    char name[96];
    if (!f->reader->ObjectName(object, name, sizeof(name)) || std::strcmp(name, f->name) != 0) return true;
    char className[96];
    const uintptr_t cls = f->reader->ClassOf(object);
    if (cls == 0 || !f->reader->ObjectName(cls, className, sizeof(className)) || std::strcmp(className, f->className) != 0) return true;
    f->found = object;
    return false;
}

}  // namespace

uintptr_t UeReader::FindObject(const char* name, const char* className) const {
    FindByName f = {this, name, className, 0};
    ForEachObject(&FindVisit, &f);
    return f.found;
}

void UeReader::LogObjectBytes(const char* what, uintptr_t object, size_t size) const {
    uint8_t bytes[0x80] = {};
    if (size > sizeof(bytes)) size = sizeof(bytes);
    char text[400];
    if (!ReadMemory(object, bytes, size)) {
        Log("meters: the game's memory: %s: the object at 0x%llX could not be read", what, static_cast<unsigned long long>(object));
        return;
    }
    Hex(bytes, size, text, sizeof(text));
    Log("meters: the game's memory: %s: the first %u bytes of the object: %s", what, static_cast<unsigned>(size), text);
}

bool UeReader::Calibrate() {
    // Every Unreal game has these: the class "Class" is an instance of itself, and its chain of super classes
    // is Class -> Struct -> Field -> Object. The object "Object" (the root class) is an instance of "Class".
    const uintptr_t objectClass = FindObject("Object", "Class");
    if (objectClass == 0) {
        Log("meters: the game's memory: the root class \"Object\" was not found through the object table, so its layout is "
            "not what this build expects");
        return false;
    }
    const uintptr_t classClass = ClassOf(objectClass);
    char name[96];
    if (classClass == 0 || !ObjectName(classClass, name, sizeof(name)) || std::strcmp(name, "Class") != 0) {
        Log("meters: the game's memory: the class of \"Object\" is not \"Class\", so the object layout is not what this build expects");
        return false;
    }
    // The outer field: the root class "Object" lives in the package "/Script/CoreUObject" in every Unreal game.
    static const uint32_t outerCandidates[] = {0x20, 0x28, 0x30, 0x38, 0x40, 0x48};
    bool outerFound = false;
    for (uint32_t offset : outerCandidates) {
        layout_.objOuter = offset;
        const uintptr_t package = OuterOf(objectClass);
        if (package != 0 && ObjectName(package, name, sizeof(name)) && std::strcmp(name, "/Script/CoreUObject") == 0) {
            outerFound = true;
            break;
        }
    }
    if (!outerFound) {
        layout_.objOuter = 0x20;
        Log("meters: the game's memory: the package \"/Script/CoreUObject\" was not found as the outer object of \"Object\", so the object layout is not what this build expects");
        LogObjectBytes("the root class", objectClass, 0x60);
        return false;
    }
    Log("meters: the game's memory: the outer-object field of an object is at 0x%X", layout_.objOuter);
    static const uint32_t candidates[] = {0x40, 0x30, 0x38, 0x48, 0x50, 0x58};
    for (uint32_t offset : candidates) {
        layout_.structSuper = offset;
        const uintptr_t structClass = SuperOf(classClass);
        if (structClass == 0 || !ObjectName(structClass, name, sizeof(name)) || std::strcmp(name, "Struct") != 0) continue;
        const uintptr_t fieldClass = SuperOf(structClass);
        if (fieldClass == 0 || !ObjectName(fieldClass, name, sizeof(name)) || std::strcmp(name, "Field") != 0) continue;
        if (SuperOf(fieldClass) != objectClass) continue;
        Log("meters: the game's memory: object layout confirmed (the super-class field of a class is at 0x%X)", offset);
        return true;
    }
    Log("meters: the game's memory: the chain Class > Struct > Field > Object was not found, so the class layout is not what "
        "this build expects");
    return false;
}

}  // namespace gamemem
}  // namespace meters
