#pragma once

// Reading the layout of the game's car object out of the game's own code.
//
// The game (Unreal Engine 4.26, native class with `GetEngineRPM`, `GetSpeedKPH`, `GetEngineRevLimitRate`,
// `GetCurrentGear` and `IsPlayer`) keeps the car's physics state in a native structure that its
// `UObject` points to. Every one of those getters is a few instructions that say where the number is:
//
//     mov rax, [rcx+0x38]          ; the object's pointer to the car's state
//     test rax, rax / jne body     ; no state: 0
//   body:
//     movss xmm0, [rax+0xF618]     ; the engine's angular speed (rad/s)
//     mulss xmm0, [rip+scale]      ; 60 / 2pi: revolutions per minute
//     ret
//
// This file recognises exactly those shapes (a handful of x86-64 encodings, not a disassembler) so the
// offsets are taken from the game as it is installed instead of being written into this mod. A game
// update that only moves a field still works; one that changes the shape makes the decoder say "not
// recognised" and the meters fall back to what the player typed. Nothing here executes game code: it
// only reads bytes.
//
// Pure logic: the bytes come through a Reader, so tests feed it the real instruction bytes of the
// current game build, and the mod feeds it the process's own memory.

#include <cstddef>
#include <cstdint>

namespace meters {
namespace gamemem {

// Reads `size` bytes at `address` into `out`; false on any fault or when the address is not readable.
using ReadFn = bool (*)(void* context, uintptr_t address, void* out, size_t size);

struct Reader {
    ReadFn read = nullptr;
    void* context = nullptr;

    bool Bytes(uintptr_t address, void* out, size_t size) const { return read && read(context, address, out, size); }
    template <class T>
    bool Get(uintptr_t address, T* value) const {
        return Bytes(address, value, sizeof(T));
    }
};

// value = *(float*)(core + fieldDisp) * scale, where core = *(uintptr_t*)(object + coreDisp).
struct FloatField {
    bool ok = false;
    int32_t coreDisp = 0;
    int32_t fieldDisp = 0;
    float scale = 1.0f;
    bool viaActor = false;   // decoded from the actor-style getter: coreDisp is the actor's pointer to the state, not the car object's
};

// value = *(int32_t*)(core + fieldDisp).
struct IntField {
    bool ok = false;
    int32_t coreDisp = 0;
    int32_t fieldDisp = 0;
};

// value = *(uintptr_t*)(object + disp): a getter that only returns a pointer field (GetPlayerVehicle).
struct PointerField {
    bool ok = false;
    int32_t disp = 0;
};

// value = *(uint8_t*)(object + disp): a bool getter whose exec thunk has the read inside it (GetIsFinished).
struct ByteField {
    bool ok = false;
    int32_t disp = 0;
};

// IsPlayer: p1 = *(object + d0); p2 = *(p1 + d1); p3 = *(p2 + d2); the car is the player's when
// *(int32_t*)(p3 + d3) == 0.
struct PlayerChain {
    bool ok = false;
    int32_t d0 = 0, d1 = 0, d2 = 0, d3 = 0;
};

// The exec thunk of a native function (what the game's name table points at) calls the real getter.
// Finds that call. False when no call is found in the thunk's first bytes.
bool FollowExecThunk(const Reader& reader, uintptr_t thunk, uintptr_t* getter);

// Each decoder reads the getter at `getter`. `ok` in the result says whether the shape was recognised.
FloatField DecodeFloatGetter(const Reader& reader, uintptr_t getter);
IntField DecodeIntGetter(const Reader& reader, uintptr_t getter);
PlayerChain DecodePlayerGetter(const Reader& reader, uintptr_t getter);
// GetLateralG: where the G-force's inputs live in the car's state (read from the game's code, 2026-12-02, after the update that moved the state's tail but
// not its head). The getter is `mov rcx,[rcx+0x38]` / `test rcx,rcx` / `jne +4` / `xorps xmm0,xmm0` / `ret` / `jmp body`; the body is
//     cmp byte [rcx+flag],0          ; the game gives 0 when this byte is set
//     movups xmm2,[rcx+axis]         ; the car's right axis (up and forward follow at +0x10 and +0x20)
//     movups xmm1,[rcx+accel]        ; the acceleration vector, m/s2
//     ...                            ; dot product
//     divss xmm0,[rcx+divisor]       ; over 9.81
struct LateralGField {
    bool ok = false;
    int32_t coreDisp = 0;   // the object's pointer to the car's state
    int32_t flag = 0;
    int32_t axis = 0;
    int32_t accel = 0;
    int32_t divisor = 0;
};
LateralGField DecodeLateralGetter(const Reader& reader, uintptr_t getter);
// The exec thunk itself reads the byte: `movzx eax, byte [rcx+disp]` then `mov [r8], al`.
ByteField DecodeInlineByteThunk(const Reader& reader, uintptr_t thunk);
// `mov rax,[rcx+disp]` then `ret`.
PointerField DecodePointerGetter(const Reader& reader, uintptr_t getter);

}  // namespace gamemem
}  // namespace meters
