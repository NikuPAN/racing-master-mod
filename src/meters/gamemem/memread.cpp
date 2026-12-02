#include "memread.h"

#include <windows.h>

#include <cstring>
#include <vector>

namespace meters {
namespace gamemem {

namespace {

// No C++ objects with destructors in a function that has __try (C2712): this one is plain.
bool GuardedCopy(void* out, const void* source, size_t size) {
    __try {
        std::memcpy(out, source, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadForReader(void*, uintptr_t address, void* out, size_t size) {
    return ReadMemory(address, out, size);
}

}  // namespace

bool ReadMemory(uintptr_t address, void* out, size_t size) {
    if (size == 0) return true;
    if (address < 0x10000 || address + size < address || address + size > 0x00007FFFFFFFFFFFull) return false;
    return GuardedCopy(out, reinterpret_cast<const void*>(address), size);
}

Reader ProcessReader() {
    Reader r;
    r.read = &ReadForReader;
    return r;
}

bool ParseImage(uintptr_t base, ImageInfo* out) {
    *out = ImageInfo();
    uint8_t dos[64];
    if (!ReadMemory(base, dos, sizeof(dos)) || dos[0] != 'M' || dos[1] != 'Z') return false;
    int32_t peOffset = 0;
    std::memcpy(&peOffset, dos + 0x3C, 4);
    if (peOffset <= 0 || peOffset > 0x1000) return false;
    uint8_t head[24];
    if (!ReadMemory(base + peOffset, head, sizeof(head)) || head[0] != 'P' || head[1] != 'E') return false;
    uint16_t sectionCount = 0, optionalSize = 0;
    std::memcpy(&sectionCount, head + 6, 2);
    std::memcpy(&optionalSize, head + 20, 2);
    if (sectionCount == 0 || sectionCount > 96 || optionalSize < 64) return false;
    uint32_t sizeOfImage = 0;
    if (!ReadMemory(base + peOffset + 24 + 56, &sizeOfImage, 4)) return false;
    out->base = base;
    out->size = sizeOfImage;
    const uintptr_t table = base + peOffset + 24 + optionalSize;
    for (uint16_t i = 0; i < sectionCount && out->count < ImageInfo::kMaxSections; ++i) {
        uint8_t entry[40];
        if (!ReadMemory(table + static_cast<uintptr_t>(i) * 40, entry, sizeof(entry))) return false;
        uint32_t virtualSize = 0, virtualAddress = 0, characteristics = 0;
        std::memcpy(&virtualSize, entry + 8, 4);
        std::memcpy(&virtualAddress, entry + 12, 4);
        std::memcpy(&characteristics, entry + 36, 4);
        if (virtualSize == 0 || virtualAddress >= sizeOfImage) continue;
        Section& s = out->sections[out->count++];
        s.range.begin = base + virtualAddress;
        s.range.end = base + virtualAddress + virtualSize;
        s.writable = (characteristics & 0x80000000u) != 0;
        s.executable = (characteristics & 0x20000000u) != 0;
    }
    return out->count > 0;
}

bool MainImage(ImageInfo* out) {
    return ParseImage(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), out);
}

bool ForEachReadable(const Range& range, size_t piece, size_t overlap, ChunkFn visit, void* context) {
    constexpr size_t kPage = 4096;
    if (piece < kPage * 2) piece = kPage * 2;
    std::vector<uint8_t> buffer(piece);
    uintptr_t at = range.begin;
    while (at < range.end) {
        size_t want = static_cast<size_t>(range.end - at);
        if (want > piece) want = piece;
        if (ReadMemory(at, buffer.data(), want)) {
            if (!visit(context, buffer.data(), want, at)) return false;
            at += (want > overlap ? want - overlap : want);
            if (want < piece) break;   // the tail
            continue;
        }
        // Part of the piece is unreadable: take it page by page and skip the bad pages.
        uintptr_t page = at;
        const uintptr_t stop = at + want;
        while (page < stop) {
            size_t n = kPage - (page % kPage);
            if (page + n > stop) n = static_cast<size_t>(stop - page);
            if (ReadMemory(page, buffer.data(), n)) {
                if (!visit(context, buffer.data(), n, page)) return false;
            }
            page += n;
        }
        at = stop;
    }
    return true;
}

}  // namespace gamemem
}  // namespace meters
