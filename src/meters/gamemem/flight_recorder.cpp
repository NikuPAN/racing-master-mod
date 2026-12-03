#include "flight_recorder.h"

#include "car_source.h"
#include "memread.h"

#include "../../core/log.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace meters {
namespace gamemem {

namespace {

// One window of memory: `base` is the displacement from the state block (kind 'S') or the car object (kind 'C'), `size` bytes.
struct Block {
    uint16_t id;
    char kind;           // 'S' state block, 'C' car object, 'T' the car object's tyre array, 'A' the car object's outer object (its actor), 'U' a tyre array on the actor
    bool moves;          // in the part of the state a game update moved: read at base + the layout shift
    uint32_t base;       // in the build the windows were studied in (43bf8d49b58)
    uint32_t size;
    const char* what;
};

// Where the game's own getters read (offline, 2026-11-30; build 43bf8d49b58). Kinds S and C are displacements; T is the TArray at C+0xD0
// (Data, Num at +8, Max at +12) of 64-byte entries, written as the 16-byte array header and then up to 8 entries.
// The game update of 2026-12-02 moved the state's engine region and everything after it by 0x4050 bytes and left the parts before it where they were
// (on the new build GetLateralSpeed still reads +0xD980, GetDownforcePressurePointOnRoad +0xE904, GetLateralG's vectors +0x4B0 and +0xD9A0). The windows
// marked as moving follow the engine speed's place (CarFinder::LayoutShift); window 8, just before the engine region, is assumed to move with it.
const Block kBlocks[] = {
    {1, 'S', true, 0xF200, 0x600, "engine region of the state: GetEngineChargeMaxBoost +0xF2F8, its rpm +0xF2FC, GetTurboMisfiring +0xF578, rpm +0xF618, rev limit +0xF50C, fuel engine +0xF60C, gear +0xF7B0"},
    {2, 'S', false, 0xD900, 0x140, "velocity region of the state: GetLateralSpeed reads +0xD980 and +0xD9A0"},
    {3, 'S', false, 0x480, 0x60, "axis vectors of the state: GetLateralG dots +0xD9A0 with +0x4B0"},
    {4, 'S', true, 0x453C0, 0x20, "GetLateralG's flag +0x453D0 and divisor +0x453D4"},
    {5, 'S', false, 0xE800, 0x200, "downforce region: GetDownforcePressurePointOnRoad +0xE904"},
    {6, 'C', false, 0x0, 0x100, "head of the car object (+0x38 is the state pointer)"},
    {7, 'C', false, 0xF00, 0x200, "physics part of the car object: GetPhysicsAcceleration reads +0xFE4..+0xFEC"},
    {20, 'T', false, 0xD0, 16 + 8 * 64, "tyre array of the car object: FCarTyreStateInfo, 64 bytes each (the first capture found no array here: +0xD0 of the car object holds pointers)"},
    {8, 'S', true, 0xF000, 0x200, "state, the region before the engine region"},
    {9, 'S', true, 0xF800, 0x800, "state, after the gear: more of the engine and drivetrain"},
    {10, 'S', true, 0x10800, 0x100, "state around the speed at +0x10888"},
    {11, 'A', false, 0x0, 0x400, "head of the car object's outer object (its actor): the GetTyreStateInfos array is expected at +0xD0 of whichever object its code was called on"},
    {21, 'U', false, 0xD0, 16 + 8 * 64, "tyre array read at +0xD0 of the actor (header, then up to 8 entries of 64 bytes)"},
};
// Every 16th record (every 4 seconds) also holds the whole state block, page by page (an unreadable page is zeros), for finding slow numbers such as
// tyre temperatures by how they move over a drive. Block id 40, kind F, from the state's start: 0x46000 bytes in the studied build, grown by the layout
// shift (rounded up to a page) so the moved tail is still in it; ok is 1 when any page was readable.
constexpr uint16_t kFullStateId = 40;
constexpr uint32_t kFullStateStudied = 0x46000;
constexpr unsigned kFullStateEvery = 16;
unsigned g_recordCount = 0;
constexpr uint64_t kMaxFileBytes = 96ull * 1024 * 1024;

HANDLE g_file = INVALID_HANDLE_VALUE;
uint64_t g_written = 0;
bool g_full = false;
bool g_tried = false;
bool g_headerDone = false;

uint32_t FullStateSize(int32_t shift) {
    if (shift <= 0) return kFullStateStudied;
    const uint64_t size = (static_cast<uint64_t>(kFullStateStudied) + static_cast<uint64_t>(shift) + 0xFFF) & ~0xFFFull;
    return size > 0x100000 ? 0x100000 : static_cast<uint32_t>(size);   // a shift past 1 MB would be a misread, not a layout
}

// Where a window is read in this run, or -1 when the shift would put it before the block's start.
int64_t PlaceOf(const Block& b, int32_t shift) {
    const int64_t at = static_cast<int64_t>(b.base) + (b.moves ? shift : 0);
    return at < 0 ? -1 : at;
}

void Hex(char* out, size_t size, int64_t value) {
    if (value < 0) {
        snprintf(out, size, "-0x%llX", static_cast<unsigned long long>(-value));
    } else {
        snprintf(out, size, "0x%llX", static_cast<unsigned long long>(value));
    }
}

bool WriteAll(const void* data, size_t size) {
    DWORD done = 0;
    if (!WriteFile(g_file, data, static_cast<DWORD>(size), &done, nullptr) || done != size) return false;
    g_written += size;
    return true;
}

// The header: the magic, then the length of a text that lists the blocks where this run reads them, then the text.
bool WriteHeader(int32_t shift) {
    char shiftText[32];
    Hex(shiftText, sizeof(shiftText), shift);
    std::string text = "build: see mod.log\nrecord: u32 'REC1', u32 length, u64 ms, f32 speed km/h, f32 rpm, i32 gear, f32 rev limit, u32 block count, then per block "
                       "u16 id, u16 ok, u32 length, bytes\n";
    char line[600];
    snprintf(line, sizeof(line), "layout shift: %s (the engine speed is at state +0x%X; the bases below are where this run reads, the studied build's place plus "
             "this for the windows in the moved part)\n", shiftText, static_cast<unsigned>(kStudiedRpmField + shift));
    text += line;
    for (const Block& b : kBlocks) {
        char base[32];
        Hex(base, sizeof(base), PlaceOf(b, shift));
        snprintf(line, sizeof(line), "block %u kind %c base %s size 0x%X: %s%s\n", static_cast<unsigned>(b.id), b.kind, base, static_cast<unsigned>(b.size), b.what,
                 b.moves && shift != 0 ? " (offsets in this text are the studied build's)" : "");
        text += line;
    }
    snprintf(line, sizeof(line), "block 40 kind F base 0x0 size 0x%X: the whole state block, page by page, in every 16th record (unreadable pages are zeros)\n",
             static_cast<unsigned>(FullStateSize(shift)));
    text += line;
    const uint32_t length = static_cast<uint32_t>(text.size());
    return WriteAll("RMMCAP01", 8) && WriteAll(&length, 4) && WriteAll(text.data(), text.size());
}

}  // namespace

bool RecorderOpen() {
    if (g_file != INVALID_HANDLE_VALUE) return true;
    if (g_tried) return false;
    g_tried = true;
    const wchar_t* dir = LogDirectory();
    if (!dir || !dir[0]) {
        Log("meters: capture is on, but there is no folder to write to (LOCALAPPDATA is not set)");
        return false;
    }
    wchar_t folder[MAX_PATH];
    if (lstrlenW(dir) + 40 >= MAX_PATH) return false;
    lstrcpyW(folder, dir);
    lstrcatW(folder, L"\\capture");
    CreateDirectoryW(folder, nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%s\\capture-%04u%02u%02u-%02u%02u%02u.bin", folder, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    g_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file == INVALID_HANDLE_VALUE) {
        Log("meters: capture is on, but the file could not be made in %s (error %lu)", "the capture folder", GetLastError());
        return false;
    }
    // The header is written with the first record, when the layout shift is known (writeHeader below).
    char path8[MAX_PATH * 3] = "";
    LogUtf8(path, path8, sizeof(path8));
    Log("meters: capture is on: four times a second while a car is driven the raw car memory the game's boost, tyre, suspension and G-force getters read "
        "is written to %s (read only; at most 96 MB)", path8);
    return true;
}

void RecorderWrite(uint64_t nowMs, uintptr_t car, uintptr_t core, int32_t shift, const CarSample& s) {
    if (g_file == INVALID_HANDLE_VALUE || g_full || !car || !core) return;
    if (!g_headerDone) {
        g_headerDone = true;
        if (!WriteHeader(shift)) {
            g_full = true;
            Log("meters: the capture file could not be written to (error %lu), so nothing is recorded this run", GetLastError());
            return;
        }
    }
    if (g_written >= kMaxFileBytes) {
        g_full = true;
        Log("meters: the capture file reached 96 MB, so nothing more is recorded this run");
        return;
    }
    std::vector<uint8_t> body;
    body.reserve(4096);
    auto put = [&](const void* data, size_t size) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        body.insert(body.end(), p, p + size);
    };
    const uint64_t ms = nowMs;
    const float speed = s.hasSpeed ? s.speedKph : -1.0f, rpm = s.hasRpm ? s.rpm : -1.0f, limit = s.hasRevLimit ? s.revLimitRpm : -1.0f;
    const int32_t gear = s.hasGear ? s.rawGear : -99;
    const bool fullState = (g_recordCount++ % kFullStateEvery) == 0;
    const uint32_t count = static_cast<uint32_t>(sizeof(kBlocks) / sizeof(kBlocks[0])) + (fullState ? 1u : 0u);
    uint64_t actor = 0;
    ReadMemory(car + 0x28, &actor, 8);   // the car object's OuterPrivate in this game's layout
    put(&ms, 8);
    put(&speed, 4);
    put(&rpm, 4);
    put(&gear, 4);
    put(&limit, 4);
    put(&count, 4);
    for (const Block& b : kBlocks) {
        std::vector<uint8_t> data(b.size, 0);
        bool ok = false;
        if (b.kind == 'S') {
            const int64_t at = PlaceOf(b, shift);
            ok = at >= 0 && ReadMemory(core + static_cast<uintptr_t>(at), data.data(), b.size);
        } else if (b.kind == 'C') {
            ok = ReadMemory(car + b.base, data.data(), b.size);
        } else if (b.kind == 'A') {
            ok = LooksLikePointer(actor) && ReadMemory(static_cast<uintptr_t>(actor) + b.base, data.data(), b.size);
        } else {
            // The tyre array (on the car object for 'T', on its actor for 'U'): the header, then as many entries as it says (at most 8).
            uint64_t pointer = 0;
            int32_t num = 0;
            const uintptr_t holder = b.kind == 'U' ? static_cast<uintptr_t>(actor) : car;
            if (holder != 0 && ReadMemory(holder + b.base, data.data(), 16)) {
                std::memcpy(&pointer, data.data(), 8);
                std::memcpy(&num, data.data() + 8, 4);
                if (num > 0 && num <= 8 && LooksLikePointer(pointer)) ok = ReadMemory(pointer, data.data() + 16, static_cast<size_t>(num) * 64);
            }
        }
        const uint16_t id = b.id, flag = ok ? 1 : 0;
        const uint32_t size = b.size;
        put(&id, 2);
        put(&flag, 2);
        put(&size, 4);
        put(data.data(), data.size());
    }
    if (fullState) {
        const uint32_t fullSize = FullStateSize(shift);
        std::vector<uint8_t> data(fullSize, 0);
        bool any = false;
        for (uint32_t page = 0; page < fullSize; page += 0x1000) {
            if (ReadMemory(core + page, data.data() + page, 0x1000)) any = true;
        }
        const uint16_t id = kFullStateId, flag = any ? 1 : 0;
        const uint32_t size = fullSize;
        put(&id, 2);
        put(&flag, 2);
        put(&size, 4);
        put(data.data(), data.size());
    }
    const uint32_t magic = 0x31434552u, length = static_cast<uint32_t>(body.size());   // 'REC1'
    if (!WriteAll(&magic, 4) || !WriteAll(&length, 4) || !WriteAll(body.data(), body.size())) {
        g_full = true;
        Log("meters: the capture file could not be written to (error %lu), so nothing more is recorded this run", GetLastError());
    }
}

}  // namespace gamemem
}  // namespace meters
