// gamecheck.exe: does the meters' car reader still recognise the installed game? Runs WITHOUT starting the game.
//
// Usage:  gamecheck.exe [path to g112-Win64-Shipping.exe]
//
// Maps the executable's file into this program's memory the way Windows would load it (sections at their
// addresses, relocations applied) and runs the very search the mod runs inside the game: find the game's table
// of native functions, find GetEngineRPM, GetEngineRevLimitRate, GetSpeedKPH, GetCurrentGear and IsPlayer, and
// decode from their code where each number lives in the car. It prints what it found. Exit 0 when all five are
// recognised; 1 when one is not (the game was updated in a way that changed the code's shape: read
// docs/agent-notes/meters-memory.md); 2 when the file could not be mapped.
//
// What it cannot check is everything that exists only while the game runs (the name and object tables, the
// cars): that is what the mod's own log shows in a real run.
//
// Run it after every game update, before blaming the mod. Developer tool; it is never shipped.
#include "meters/gamemem/car_source.h"
#include "meters/gamemem/memread.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

bool ReadFileBytes(const wchar_t* path, std::vector<unsigned char>* out) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(f, &size) || size.QuadPart <= 0 || size.QuadPart > (1ll << 31)) {
        CloseHandle(f);
        return false;
    }
    out->resize(static_cast<size_t>(size.QuadPart));
    size_t done = 0;
    while (done < out->size()) {
        DWORD got = 0;
        const DWORD want = static_cast<DWORD>(out->size() - done < (64u << 20) ? out->size() - done : (64u << 20));
        if (!ReadFile(f, out->data() + done, want, &got, nullptr) || got == 0) break;
        done += got;
    }
    CloseHandle(f);
    return done == out->size();
}

template <class T>
T At(const std::vector<unsigned char>& b, size_t offset) {
    T v = {};
    if (offset + sizeof(T) <= b.size()) std::memcpy(&v, b.data() + offset, sizeof(T));
    return v;
}

// Lays the file out as Windows would at a new address and applies the relocations. Returns the base or 0.
uintptr_t MapImage(const std::vector<unsigned char>& file) {
    if (file.size() < 0x200 || file[0] != 'M' || file[1] != 'Z') return 0;
    const uint32_t pe = At<uint32_t>(file, 0x3C);
    if (At<uint32_t>(file, pe) != 0x00004550) return 0;
    const uint16_t sections = At<uint16_t>(file, pe + 6);
    const uint16_t optionalSize = At<uint16_t>(file, pe + 20);
    const size_t optional = pe + 24;
    if (At<uint16_t>(file, optional) != 0x20B) return 0;   // PE32+
    const uint64_t preferred = At<uint64_t>(file, optional + 24);
    const uint32_t imageSize = At<uint32_t>(file, optional + 56);
    const uint32_t headerSize = At<uint32_t>(file, optional + 60);
    unsigned char* base = static_cast<unsigned char*>(VirtualAlloc(nullptr, imageSize, MEM_RESERVE, PAGE_READWRITE));
    if (!base) return 0;
    auto commit = [&](uint32_t rva, size_t size) {
        const uintptr_t from = (reinterpret_cast<uintptr_t>(base) + rva) & ~uintptr_t(0xFFF);
        const uintptr_t to = (reinterpret_cast<uintptr_t>(base) + rva + size + 0xFFF) & ~uintptr_t(0xFFF);
        return VirtualAlloc(reinterpret_cast<void*>(from), to - from, MEM_COMMIT, PAGE_READWRITE) != nullptr;
    };
    if (!commit(0, headerSize)) return 0;
    std::memcpy(base, file.data(), headerSize);
    const size_t table = optional + optionalSize;
    for (uint16_t i = 0; i < sections; ++i) {
        const size_t e = table + static_cast<size_t>(i) * 40;
        const uint32_t virtualSize = At<uint32_t>(file, e + 8);
        const uint32_t rva = At<uint32_t>(file, e + 12);
        const uint32_t rawSize = At<uint32_t>(file, e + 16);
        const uint32_t rawOffset = At<uint32_t>(file, e + 20);
        const size_t copy = rawSize < virtualSize ? rawSize : virtualSize;
        if (copy == 0 || rawOffset + copy > file.size() || rva + copy > imageSize) continue;
        if (!commit(rva, copy)) return 0;
        std::memcpy(base + rva, file.data() + rawOffset, copy);
    }
    // Relocations: directory 5. Only DIR64 (type 10) entries matter in a 64-bit image.
    const int64_t delta = static_cast<int64_t>(reinterpret_cast<uintptr_t>(base)) - static_cast<int64_t>(preferred);
    const uint32_t relocRva = At<uint32_t>(file, optional + 112 + 5 * 8);
    const uint32_t relocSize = At<uint32_t>(file, optional + 112 + 5 * 8 + 4);
    size_t applied = 0;
    for (uint32_t at = 0; relocRva != 0 && at + 8 <= relocSize;) {
        uint32_t page = 0, block = 0;
        std::memcpy(&page, base + relocRva + at, 4);
        std::memcpy(&block, base + relocRva + at + 4, 4);
        if (block < 8) break;
        for (uint32_t i = 8; i + 2 <= block; i += 2) {
            uint16_t entry = 0;
            std::memcpy(&entry, base + relocRva + at + i, 2);
            if ((entry >> 12) != 10) continue;
            const uint32_t target = page + (entry & 0xFFF);
            if (target + 8 > imageSize) continue;
            uint64_t value = 0;
            if (!meters::gamemem::ReadMemory(reinterpret_cast<uintptr_t>(base) + target, &value, 8)) continue;   // an uncommitted page
            value += static_cast<uint64_t>(delta);
            std::memcpy(base + target, &value, 8);
            ++applied;
        }
        at += block;
    }
    printf("mapped %u bytes at %p (preferred %llx), %zu relocations applied\n", imageSize, static_cast<void*>(base),
           static_cast<unsigned long long>(preferred), applied);
    return reinterpret_cast<uintptr_t>(base);
}

}  // namespace

int main(int argc, char** argv) {
    using namespace meters::gamemem;
    wchar_t path[MAX_PATH] = L"C:\\Program Files (x86)\\g112\\Binaries\\Win64\\g112-Win64-Shipping.exe";
    if (argc > 1) MultiByteToWideChar(CP_ACP, 0, argv[1], -1, path, MAX_PATH);
    std::vector<unsigned char> file;
    if (!ReadFileBytes(path, &file)) {
        printf("cannot read the executable\n");
        return 2;
    }
    const uintptr_t base = MapImage(file);
    file.clear();
    file.shrink_to_fit();
    ImageInfo image;
    if (!base || !ParseImage(base, &image)) {
        printf("cannot map the executable\n");
        return 2;
    }
    Getters g;
    ScanGetters(image, &g);
    static const char* const names[5] = {"GetEngineRPM", "GetEngineRevLimitRate", "GetSpeedKPH", "GetCurrentGear", "IsPlayer"};
    int recognised = 0;
    auto line = [&](int n, bool ok, const char* what) {
        printf("%-24s name in file: %d time(s); %s\n", names[n], g.stringHits[n], ok ? what : "NOT RECOGNISED");
        if (ok) ++recognised;
    };
    char text[160];
    snprintf(text, sizeof(text), "float at +0x%X of the state (state pointer at +0x%X), x%.6f", static_cast<unsigned>(g.rpm.fieldDisp),
             static_cast<unsigned>(g.rpm.coreDisp), static_cast<double>(g.rpm.scale));
    line(0, g.rpm.ok, text);
    snprintf(text, sizeof(text), "float at +0x%X of the state (state pointer at +0x%X), x%.6f", static_cast<unsigned>(g.limit.fieldDisp),
             static_cast<unsigned>(g.limit.coreDisp), static_cast<double>(g.limit.scale));
    line(1, g.limit.ok, text);
    snprintf(text, sizeof(text), "float at +0x%X of the state (state pointer at +0x%X), x%.6f", static_cast<unsigned>(g.speed.fieldDisp),
             static_cast<unsigned>(g.speed.coreDisp), static_cast<double>(g.speed.scale));
    line(2, g.speed.ok, text);
    snprintf(text, sizeof(text), "int at +0x%X of the state (state pointer at +0x%X)", static_cast<unsigned>(g.gear.fieldDisp),
             static_cast<unsigned>(g.gear.coreDisp));
    line(3, g.gear.ok, text);
    snprintf(text, sizeof(text), "chain +0x%X, +0x%X, +0x%X, then the int at +0x%X is 0 for the player", static_cast<unsigned>(g.player.d0),
             static_cast<unsigned>(g.player.d1), static_cast<unsigned>(g.player.d2), static_cast<unsigned>(g.player.d3));
    line(4, g.player.ok, text);
    printf("gamecheck: %d of 5 getters recognised\n", recognised);
    printf("%-24s name in file: %d time(s); %s\n", "GetIsFinished", g.stringHits[12],
           g.finished.ok ? "the exec thunk reads the race-finished byte inside its object" : "not decoded (optional)");
    printf("%-24s name in file: %d time(s); %s\n", "GetPlayerVehicle", g.stringHits[11],
           g.playerVehicle.ok ? "returns the pointer at the manager object's own offset (the local player's vehicle)" : "not decoded (optional)");
    // The optional ones (what kind of car it is): reported, never required.
    static const char* const extras[6] = {"GetTopGear", "GetMaxSpeed", "GetEstimatedTopSpeed", "GetCarClass", "GetElectricalEngineRotationRate", "GetElectricalEngineMaxRotationRate"};
    const bool extraOk[6] = {g.topGear.ok, g.maxSpeed.ok, g.estTopSpeed.ok, g.carClass.ok, g.elecRpm.ok, g.elecMax.ok};
    const int extraHits[6] = {g.stringHits[5], g.stringHits[6], g.stringHits[7], g.stringHits[8], g.stringHits[9], g.stringHits[10]};
    for (int i = 0; i < 6; ++i) {
        const meters::gamemem::FloatField* f = i == 1 ? &g.maxSpeed : (i == 2 ? &g.estTopSpeed : (i == 4 ? &g.elecRpm : (i == 5 ? &g.elecMax : nullptr)));
        const meters::gamemem::IntField* n = i == 0 ? &g.topGear : (i == 3 ? &g.carClass : nullptr);
        if (extraOk[i] && f) {
            printf("%-24s name in file: %d time(s); float at +0x%X of the state (state pointer at +0x%X), x%.6f\n", extras[i], extraHits[i],
                   static_cast<unsigned>(f->fieldDisp), static_cast<unsigned>(f->coreDisp), static_cast<double>(f->scale));
        } else if (extraOk[i] && n) {
            printf("%-24s name in file: %d time(s); int at +0x%X of the state (state pointer at +0x%X)\n", extras[i], extraHits[i],
                   static_cast<unsigned>(n->fieldDisp), static_cast<unsigned>(n->coreDisp));
        } else {
            printf("%-24s name in file: %d time(s); not decoded (optional)\n", extras[i], extraHits[i]);
        }
    }
    if (g.lateralG.ok) {
        printf("%-24s name in file: %d time(s); G-force: acceleration at +0x%X, axes from +0x%X, flag +0x%X, divisor +0x%X of the state\n", "GetLateralG", g.stringHits[18],
               static_cast<unsigned>(g.lateralG.accel), static_cast<unsigned>(g.lateralG.axis), static_cast<unsigned>(g.lateralG.flag), static_cast<unsigned>(g.lateralG.divisor));
    } else {
        printf("%-24s name in file: %d time(s); not decoded (the G meter would use the studied build's places)\n", "GetLateralG", g.stringHits[18]);
    }
    if (g.mass.ok) {
        printf("%-24s name in file: %d time(s); float at +0x%X of the state (state pointer at +0x%X), kg\n", "GetCarMass", g.stringHits[19],
               static_cast<unsigned>(g.mass.fieldDisp), static_cast<unsigned>(g.mass.coreDisp));
    } else {
        printf("%-24s name in file: %d time(s); not decoded (the power stays the engine's number in the rally event)\n", "GetCarMass", g.stringHits[19]);
    }
    // The pro skin's extras: the four getters whose places the fixed layout is checked against (src/meters/gamemem/pro_data.h).
    printf("%-24s name in file: %d time(s); %s\n", "GetEngineChargeType", g.stringHits[13], g.chargeType.ok ? "int in the state" : "not decoded");
    printf("%-24s name in file: %d time(s); %s\n", "GetEngineChargeMaxBoost", g.stringHits[14], g.maxBoost.ok ? "float in the state" : "not decoded");
    printf("%-24s name in file: %d time(s); %s\n", "GetEnginePower", g.stringHits[15], g.power.ok ? "float in the state" : "not decoded");
    printf("%-24s name in file: %d time(s); %s\n", "GetEngineTorque", g.stringHits[16], g.torque.ok ? "float in the state" : "not decoded");
    if (g.rpm.ok && g.chargeType.ok && g.maxBoost.ok && g.power.ok && g.torque.ok) {
        const int32_t shift = g.rpm.fieldDisp - 0xF618;
        const meters::gamemem::ProLayout layout = meters::gamemem::ProLayoutFor(shift);
        const bool match = meters::gamemem::ProAnchorsMatch(layout, g.chargeType.fieldDisp, g.maxBoost.fieldDisp, g.power.fieldDisp, g.torque.fieldDisp);
        printf("extras (boost, tyres, G-force, power): %s (layout moved by %d bytes from the studied build: charge type %X, max boost %X, power %X, torque %X)\n",
               match ? "the four getters sit where the layout says, the extras will be read" : "THE GETTERS HAVE MOVED relative to the engine speed: the extras will be switched off",
               static_cast<int>(shift), static_cast<unsigned>(g.chargeType.fieldDisp), static_cast<unsigned>(g.maxBoost.fieldDisp),
               static_cast<unsigned>(g.power.fieldDisp), static_cast<unsigned>(g.torque.fieldDisp));
    } else {
        printf("extras (boost, tyres, G-force, power): some of the four getters were not decoded: the extras will be switched off\n");
    }
    return recognised == 5 ? 0 : 1;
}
