#include "ue_reader.h"

#include "../../core/log.h"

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
        if (currentBlock >= 8192 || cursor > 0x20000 || !LooksLikePointer(block0)) continue;
        // Block 0 begins with the first two names the engine registers: "None", then "ByteProperty". An
        // entry is a two-byte header (bit 0 wide, bits 6-15 length) and the characters, padded to 2 bytes.
        uint8_t head[24];
        if (!ReadMemory(static_cast<uintptr_t>(block0), head, sizeof(head))) continue;
        uint16_t h0, h1;
        std::memcpy(&h0, head, 2);
        std::memcpy(&h1, head + 6, 2);
        if ((h0 & 1) || ((h0 >> 6) & 0x3FF) != 4 || std::memcmp(head + 2, "None", 4) != 0) continue;
        if ((h1 & 1) || ((h1 >> 6) & 0x3FF) != 12 || std::memcmp(head + 8, "ByteProperty", 12) != 0) continue;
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
    const uint32_t offset = (comparisonIndex & 0xFFFF) * 2;
    if (block >= 8192) return false;
    uint64_t base = 0;
    if (!ReadMemory(namePool_ + layout_.poolBlocks + 8ull * block, &base, 8) || !LooksLikePointer(base)) return false;
    uint16_t header = 0;
    if (!ReadMemory(static_cast<uintptr_t>(base) + offset, &header, 2)) return false;
    const uint32_t length = (header >> 6) & 0x3FF;
    if ((header & 1) || length == 0) return false;
    const size_t n = length < capacity - 1 ? length : capacity - 1;
    if (!ReadMemory(static_cast<uintptr_t>(base) + offset + 2, out, n)) return false;
    out[n] = '\0';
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
