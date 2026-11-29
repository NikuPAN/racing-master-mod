// Reading the car's layout out of the game's own getter functions (src\meters\gamemem\car_decode.h).
//
// The byte blocks below are the real instructions of the installed game build (build 43bf8d49b58, 2026-10-09,
// g112-Win64-Shipping.exe, copied from the file on disk with their addresses), so the decoder is checked
// against what it will meet in the game and not against bytes made up to suit it.
#include "meterstest.h"

#include "meters/gamemem/car_decode.h"

#include <cmath>
#include <cstring>
#include <string>

namespace mtr {

namespace {

struct Block {
    const char* name;
    unsigned long long address;
    std::vector<uint8_t> bytes;
};

const std::vector<Block>& Blocks() {
    static const std::vector<Block> blocks = {
        { "RpmThunk", 0x141e4de50ull, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x42, 0x20, 0x45, 0x33, 0xc9, 0x48, 0x85, 0xc0, 0x49, 0x8b, 0xd8, 0x41, 0x0f, 0x95, 0xc1, 0x4c, 0x03, 0xc8, 0x4c, 0x89, 0x4a, 0x20, 0xe8, 0xbd, 0xbf, 0xee, 0xff, 0xf3, 0x0f, 0x11, 0x03, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3 } },
        { "RpmGetter", 0x141d39e30ull, { 0x48, 0x8b, 0x41, 0x38, 0x48, 0x85, 0xc0, 0x75, 0x04, 0x0f, 0x57, 0xc0, 0xc3, 0xf3, 0x0f, 0x10, 0x80, 0x18, 0xf6, 0x00, 0x00, 0xf3, 0x0f, 0x59, 0x05, 0x53, 0x1e, 0x2f, 0x05, 0xc3, 0xcc, 0xcc } },
        { "RpmScale", 0x14702bca0ull, { 0xeb, 0xc9, 0x18, 0x41 } },
        { "LimitThunk", 0x141e4deb0ull, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x42, 0x20, 0x45, 0x33, 0xc9, 0x48, 0x85, 0xc0, 0x49, 0x8b, 0xd8, 0x41, 0x0f, 0x95, 0xc1, 0x4c, 0x03, 0xc8, 0x4c, 0x89, 0x4a, 0x20, 0xe8, 0xad, 0xbf, 0xee, 0xff, 0xf3, 0x0f, 0x11, 0x03, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3 } },
        { "LimitGetter", 0x141d39e80ull, { 0x48, 0x8b, 0x41, 0x38, 0x48, 0x85, 0xc0, 0x75, 0x04, 0x0f, 0x57, 0xc0, 0xc3, 0xf3, 0x0f, 0x10, 0x80, 0x0c, 0xf5, 0x00, 0x00, 0xf3, 0x0f, 0x59, 0x05, 0x03, 0x1e, 0x2f, 0x05, 0xc3, 0xcc, 0xcc } },
        { "SpeedThunk", 0x141e4f890ull, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x42, 0x20, 0x45, 0x33, 0xc9, 0x48, 0x85, 0xc0, 0x49, 0x8b, 0xd8, 0x41, 0x0f, 0x95, 0xc1, 0x4c, 0x03, 0xc8, 0x4c, 0x89, 0x4a, 0x20, 0xe8, 0xad, 0xbf, 0xee, 0xff, 0xf3, 0x0f, 0x11, 0x03, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3 } },
        { "SpeedGetter", 0x141d3b860ull, { 0x48, 0x8b, 0x41, 0x38, 0x48, 0x85, 0xc0, 0x75, 0x04, 0x0f, 0x57, 0xc0, 0xc3, 0xf3, 0x0f, 0x10, 0x80, 0x88, 0x08, 0x01, 0x00, 0xe9, 0xf6, 0xd2, 0x8d, 0x03, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc } },
        { "SpeedConv", 0x145618b70ull, { 0xf3, 0x0f, 0x59, 0x05, 0xd0, 0x8a, 0xf2, 0x01, 0xf3, 0x0f, 0x59, 0x05, 0x68, 0x42, 0x98, 0x01, 0xc3 } },
        { "SpeedScaleA", 0x147541648ull, { 0x00, 0x00, 0x61, 0x45 } },
        { "SpeedScaleB", 0x146f9cde8ull, { 0x6f, 0x12, 0x83, 0x3a } },
        { "GearThunk", 0x141e4c870ull, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x42, 0x20, 0x45, 0x33, 0xc9, 0x48, 0x85, 0xc0, 0x49, 0x8b, 0xd8, 0x41, 0x0f, 0x95, 0xc1, 0x4c, 0x03, 0xc8, 0x4c, 0x89, 0x4a, 0x20, 0xe8, 0xcd, 0xbc, 0xee, 0xff, 0x89, 0x03, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3, 0xcc, 0xcc } },
        { "GearGetter", 0x141d38560ull, { 0x48, 0x8b, 0x41, 0x38, 0x48, 0x85, 0xc0, 0x75, 0x01, 0xc3, 0x8b, 0x80, 0xb0, 0xf7, 0x00, 0x00, 0xc3, 0xcc } },
        { "PlayerThunk", 0x141e51d60ull, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x42, 0x20, 0x45, 0x33, 0xc9, 0x48, 0x85, 0xc0, 0x49, 0x8b, 0xd8, 0x41, 0x0f, 0x95, 0xc1, 0x4c, 0x03, 0xc8, 0x4c, 0x89, 0x4a, 0x20, 0xe8, 0x0d, 0xc1, 0xee, 0xff, 0x88, 0x03, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3, 0xcc, 0xcc } },
        { "PlayerGetter", 0x141d3de90ull, { 0x48, 0x8b, 0x41, 0x40, 0x48, 0x85, 0xc0, 0x75, 0x01, 0xc3, 0x48, 0x8b, 0x80, 0xb8, 0x08, 0x00, 0x00, 0x48, 0x8b, 0x88, 0xe8, 0x02, 0x00, 0x00, 0x83, 0xb9, 0x98, 0x06, 0x00, 0x00, 0x00, 0x0f, 0x94, 0xc0, 0xc3, 0xcc } },
        { "FinishedThunk", 0x141e8aa90ull, { 0x48, 0x8b, 0x42, 0x20, 0x45, 0x33, 0xc9, 0x48, 0x85, 0xc0, 0x41, 0x0f, 0x95, 0xc1, 0x4c, 0x03, 0xc8, 0x4c, 0x89, 0x4a, 0x20, 0x0f, 0xb6, 0x81, 0xb8, 0x06, 0x00, 0x00, 0x41, 0x88, 0x00, 0xc3 } },
        { "PlayerVehicleGetter", 0x141cb3e60ull, { 0x48, 0x8b, 0x41, 0x68, 0xc3, 0xcc, 0xcc, 0xcc } },
        { "ElecMaxGetter", 0x141dee900ull, { 0x48, 0x8b, 0x91, 0xc0, 0x00, 0x00, 0x00, 0x48, 0x85, 0xd2, 0x74, 0x1d, 0x48, 0x8d, 0x82, 0x68, 0xf6, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x11, 0xf3, 0x0f, 0x10, 0x82, 0x88, 0xf6, 0x00, 0x00, 0xf3, 0x0f, 0x59, 0x05, 0x78, 0xd3, 0x23, 0x05, 0xc3, 0x0f, 0x57, 0xc0, 0xc3 } },
    };
    return blocks;
}

const std::vector<Block>* g_blocks = nullptr;

bool ReadBlocks(void*, uintptr_t address, void* out, size_t size) {
    for (const Block& b : *g_blocks) {
        if (address >= b.address && address + size <= b.address + b.bytes.size()) {
            std::memcpy(out, b.bytes.data() + (address - b.address), size);
            return true;
        }
    }
    return false;
}

uintptr_t At(const char* name) {
    for (const Block& b : *g_blocks) {
        if (std::strcmp(b.name, name) == 0) return static_cast<uintptr_t>(b.address);
    }
    return 0;
}

}  // namespace

void TestCarDecode() {
    using namespace meters::gamemem;
    g_blocks = &Blocks();
    Reader reader;
    reader.read = &ReadBlocks;

    // The race-finished flag: GetIsFinished's exec thunk reads the byte itself (read from the game's code, 2026-11-29).
    const ByteField finished = DecodeInlineByteThunk(reader, At("FinishedThunk"));
    Check(finished.ok && finished.disp == 0x6B8, "car decode: GetIsFinished reads the byte at 0x6B8 of its object inside its exec thunk", "ok=%d disp=%x", finished.ok, finished.disp);

    // The game's holder of the local player's vehicle: GetPlayerVehicle only returns a pointer field of its manager object.
    const PointerField vehicle = DecodePointerGetter(reader, At("PlayerVehicleGetter"));
    Check(vehicle.ok && vehicle.disp == 0x68, "car decode: GetPlayerVehicle returns the pointer at 0x68 of its manager object", "ok=%d disp=%x", vehicle.ok, vehicle.disp);

    // The electric motor's limit lives on the actor: it reaches the state through the actor's own pointer (0xC0) and has a
    // sub-structure address check before the read. Found by reading the game's code, 2026-11-29.
    const FloatField motorMax = DecodeFloatGetter(reader, At("ElecMaxGetter"));
    Check(motorMax.ok && motorMax.viaActor && motorMax.coreDisp == 0xC0 && motorMax.fieldDisp == 0xF688 && std::fabs(motorMax.scale - 9.5492964f) < 1e-4f,
          "car decode: GetElectricalEngineMaxRotationRate reads the float at 0xF688 of the state through the actor's pointer, times 60/2pi",
          "ok=%d core=%x field=%x scale=%g", motorMax.ok, motorMax.coreDisp, motorMax.fieldDisp, static_cast<double>(motorMax.scale));

    // The engine's rpm: the thunk calls the getter, the getter reads a float behind the object's pointer and
    // multiplies by 60 / 2pi.
    uintptr_t getter = 0;
    Check(FollowExecThunk(reader, At("RpmThunk"), &getter) && getter == At("RpmGetter"), "car decode: the exec thunk of GetEngineRPM leads to its getter",
          "got %llx want %llx", static_cast<unsigned long long>(getter), static_cast<unsigned long long>(At("RpmGetter")));
    const FloatField rpm = DecodeFloatGetter(reader, getter);
    Check(rpm.ok && rpm.coreDisp == 0x38 && rpm.fieldDisp == 0xF618 && std::fabs(rpm.scale - 9.5492964f) < 1e-4f,
          "car decode: GetEngineRPM reads the float at 0xF618 of the car's state, times 60/2pi",
          "ok=%d core=%x field=%x scale=%g", rpm.ok, rpm.coreDisp, rpm.fieldDisp, static_cast<double>(rpm.scale));

    getter = 0;
    FollowExecThunk(reader, At("LimitThunk"), &getter);
    const FloatField limit = DecodeFloatGetter(reader, getter);
    Check(limit.ok && limit.coreDisp == 0x38 && limit.fieldDisp == 0xF50C && std::fabs(limit.scale - 9.5492964f) < 1e-4f,
          "car decode: GetEngineRevLimitRate reads the float at 0xF50C, times 60/2pi (the rev limit in rpm)",
          "ok=%d field=%x scale=%g", limit.ok, limit.fieldDisp, static_cast<double>(limit.scale));

    // The speed ends in a jump to a shared conversion with two multiplies: 3600 and 0.001 (m/s to km/h).
    getter = 0;
    FollowExecThunk(reader, At("SpeedThunk"), &getter);
    const FloatField speed = DecodeFloatGetter(reader, getter);
    Check(speed.ok && speed.fieldDisp == 0x10888 && std::fabs(speed.scale - 3.6f) < 1e-3f,
          "car decode: GetSpeedKPH reads the float at 0x10888 and follows the jump to the metres-per-second conversion (x3.6)",
          "ok=%d field=%x scale=%g", speed.ok, speed.fieldDisp, static_cast<double>(speed.scale));

    getter = 0;
    FollowExecThunk(reader, At("GearThunk"), &getter);
    const IntField gear = DecodeIntGetter(reader, getter);
    Check(gear.ok && gear.coreDisp == 0x38 && gear.fieldDisp == 0xF7B0, "car decode: GetCurrentGear reads the integer at 0xF7B0",
          "ok=%d field=%x", gear.ok, gear.fieldDisp);

    getter = 0;
    FollowExecThunk(reader, At("PlayerThunk"), &getter);
    const PlayerChain player = DecodePlayerGetter(reader, getter);
    Check(player.ok && player.d0 == 0x40 && player.d1 == 0x8B8 && player.d2 == 0x2E8 && player.d3 == 0x698,
          "car decode: IsPlayer follows three pointers (0x40, 0x8B8, 0x2E8) and tests the integer at 0x698 against 0",
          "ok=%d %x %x %x %x", player.ok, player.d0, player.d1, player.d2, player.d3);

    // The wrong decoder on a getter must say "not recognised", never invent offsets.
    getter = 0;
    FollowExecThunk(reader, At("RpmThunk"), &getter);
    Check(!DecodeIntGetter(reader, getter).ok && !DecodePlayerGetter(reader, getter).ok,
          "car decode: a float getter is not taken for an integer getter or for IsPlayer");
    getter = 0;
    FollowExecThunk(reader, At("GearThunk"), &getter);
    Check(!DecodeFloatGetter(reader, getter).ok, "car decode: an integer getter is not taken for a float getter");

    // Unreadable code, and a thunk without a call.
    uintptr_t none = 0;
    Check(!FollowExecThunk(reader, 0x1000, &none) && !DecodeFloatGetter(reader, 0x1000).ok && !DecodeIntGetter(reader, 0x1000).ok,
          "car decode: unreadable code is not recognised");
    // A scale that is not a sane multiplier (here: the code bytes themselves) is refused.
    Reader empty;
    Check(!DecodeFloatGetter(empty, At("RpmGetter")).ok, "car decode: a reader that reads nothing recognises nothing");

    // A game update that only moves the fields: the same shape with other numbers still decodes.
    std::vector<Block> moved = Blocks();
    for (Block& b : moved) {
        if (std::strcmp(b.name, "RpmGetter") == 0) {
            b.bytes[17] = 0x20;   // movss xmm0,[rax+0xF620]: the low byte of the displacement
            b.bytes[3] = 0x48;    // mov rax,[rcx+0x48]: the object's pointer moved
        }
    }
    g_blocks = &moved;
    const FloatField after = DecodeFloatGetter(reader, At("RpmGetter"));
    Check(after.ok && after.coreDisp == 0x48 && after.fieldDisp == 0xF620, "car decode: a moved field is followed, not remembered",
          "ok=%d core=%x field=%x", after.ok, after.coreDisp, after.fieldDisp);
    // ... and a changed shape (the multiply replaced by a subtract) is refused.
    for (Block& b : moved) {
        if (std::strcmp(b.name, "RpmGetter") == 0) b.bytes[23] = 0x5C;   // mulss -> subss
    }
    Check(!DecodeFloatGetter(reader, At("RpmGetter")).ok, "car decode: a getter that no longer has the known shape is not recognised");
    g_blocks = &Blocks();
}

}  // namespace mtr
