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
    char kind;           // 'S' state block, 'C' car object, 'T' the car object's tyre array
    uint32_t base;
    uint32_t size;
    const char* what;
};

// Where the game's own getters read (offline, 2026-11-30; build 43bf8d49b58). Kinds S and C are displacements; T is the TArray at C+0xD0
// (Data, Num at +8, Max at +12) of 64-byte entries, written as the 16-byte array header and then up to 8 entries.
const Block kBlocks[] = {
    {1, 'S', 0xF200, 0x600, "engine region of the state: GetEngineChargeMaxBoost +0xF2F8, its rpm +0xF2FC, GetTurboMisfiring +0xF578, rpm +0xF618, rev limit +0xF50C, fuel engine +0xF60C, gear +0xF7B0"},
    {2, 'S', 0xD900, 0x140, "velocity region of the state: GetLateralSpeed reads +0xD980 and +0xD9A0"},
    {3, 'S', 0x480, 0x60, "axis vectors of the state: GetLateralG dots +0xD9A0 with +0x4B0"},
    {4, 'S', 0x453C0, 0x20, "GetLateralG's flag +0x453D0 and divisor +0x453D4"},
    {5, 'S', 0xE800, 0x200, "downforce region: GetDownforcePressurePointOnRoad +0xE904"},
    {6, 'C', 0x0, 0x100, "head of the car object (+0x38 is the state pointer)"},
    {7, 'C', 0xF00, 0x200, "physics part of the car object: GetPhysicsAcceleration reads +0xFE4..+0xFEC"},
    {20, 'T', 0xD0, 16 + 8 * 64, "tyre array of the car object: FCarTyreStateInfo, 64 bytes each"},
};
constexpr uint64_t kMaxFileBytes = 48ull * 1024 * 1024;

HANDLE g_file = INVALID_HANDLE_VALUE;
uint64_t g_written = 0;
bool g_full = false;
bool g_tried = false;

bool WriteAll(const void* data, size_t size) {
    DWORD done = 0;
    if (!WriteFile(g_file, data, static_cast<DWORD>(size), &done, nullptr) || done != size) return false;
    g_written += size;
    return true;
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
    // The header: the magic, then the length of a text that lists the blocks, then the text.
    std::string text = "build: see mod.log\nrecord: u32 'REC1', u32 length, u64 ms, f32 speed km/h, f32 rpm, i32 gear, f32 rev limit, u32 block count, then per block "
                       "u16 id, u16 ok, u32 length, bytes\n";
    for (const Block& b : kBlocks) {
        char line[400];
        snprintf(line, sizeof(line), "block %u kind %c base 0x%X size 0x%X: %s\n", static_cast<unsigned>(b.id), b.kind, static_cast<unsigned>(b.base),
                 static_cast<unsigned>(b.size), b.what);
        text += line;
    }
    const uint32_t length = static_cast<uint32_t>(text.size());
    WriteAll("RMMCAP01", 8);
    WriteAll(&length, 4);
    WriteAll(text.data(), text.size());
    char path8[MAX_PATH * 3] = "";
    LogUtf8(path, path8, sizeof(path8));
    Log("meters: capture is on: four times a second while a car is driven the raw car memory the game's boost, tyre, suspension and G-force getters read "
        "is written to %s (read only; at most 48 MB)", path8);
    return true;
}

void RecorderWrite(uint64_t nowMs, uintptr_t car, uintptr_t core, const CarSample& s) {
    if (g_file == INVALID_HANDLE_VALUE || g_full || !car || !core) return;
    if (g_written >= kMaxFileBytes) {
        g_full = true;
        Log("meters: the capture file reached 48 MB, so nothing more is recorded this run");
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
    const uint32_t count = static_cast<uint32_t>(sizeof(kBlocks) / sizeof(kBlocks[0]));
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
            ok = ReadMemory(core + b.base, data.data(), b.size);
        } else if (b.kind == 'C') {
            ok = ReadMemory(car + b.base, data.data(), b.size);
        } else {
            // The tyre array: the header, then as many entries as it says (at most 8).
            uint64_t pointer = 0;
            int32_t num = 0;
            if (ReadMemory(car + b.base, data.data(), 16)) {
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
    const uint32_t magic = 0x31434552u, length = static_cast<uint32_t>(body.size());   // 'REC1'
    if (!WriteAll(&magic, 4) || !WriteAll(&length, 4) || !WriteAll(body.data(), body.size())) {
        g_full = true;
        Log("meters: the capture file could not be written to (error %lu), so nothing more is recorded this run", GetLastError());
    }
}

}  // namespace gamemem
}  // namespace meters
