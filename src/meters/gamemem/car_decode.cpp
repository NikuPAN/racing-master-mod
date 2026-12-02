#include "car_decode.h"

#include <cstring>

namespace meters {
namespace gamemem {

namespace {

constexpr size_t kWindow = 0x60;   // code bytes looked at for one function

// The bytes at `address`, as many as can be read up to `max` (a function near the end of a readable
// block is still decoded). Returns how many were read.
size_t Fetch(const Reader& reader, uintptr_t address, uint8_t* buffer, size_t max) {
    for (size_t n = max; n >= 8; --n) {
        if (reader.Bytes(address, buffer, n)) {
            return n;
        }
    }
    return 0;
}

struct Cursor {
    const uint8_t* bytes;
    size_t size;
    uintptr_t address;   // where bytes[0] is in the game
    size_t i = 0;

    bool Have(size_t n) const { return i + n <= size; }
    uintptr_t Here() const { return address + i; }
    bool Byte(uint8_t expected) {
        if (!Have(1) || bytes[i] != expected) return false;
        ++i;
        return true;
    }
    bool Bytes(const uint8_t* expected, size_t n) {
        if (!Have(n) || std::memcmp(bytes + i, expected, n) != 0) return false;
        i += n;
        return true;
    }
    bool I8(int32_t* v) {
        if (!Have(1)) return false;
        *v = static_cast<int8_t>(bytes[i]);
        ++i;
        return true;
    }
    bool I32(int32_t* v) {
        if (!Have(4)) return false;
        std::memcpy(v, bytes + i, 4);
        i += 4;
        return true;
    }
};

// A memory operand [reg + disp] in the two encodings compilers use: mod 01 (8-bit) and mod 10 (32-bit),
// with the base register in the ModRM byte's low bits and no index. `modrmReg` is the register field the
// instruction must have (the other operand). A negative displacement is refused: these are fields.
bool MemOperand(Cursor* c, uint8_t modrmReg, uint8_t baseReg, int32_t* disp) {
    if (!c->Have(1)) return false;
    const uint8_t modrm = c->bytes[c->i];
    const uint8_t mod = modrm >> 6;
    if (((modrm >> 3) & 7) != modrmReg || (modrm & 7) != baseReg || (mod != 1 && mod != 2)) return false;
    ++c->i;
    int32_t d = 0;
    if (mod == 1 ? !c->I8(&d) : !c->I32(&d)) return false;
    if (d < 0 || d > 0x1000000) return false;
    *disp = d;
    return true;
}

// 48 8B /r : mov r64, [base + disp]
bool MovR64FromMem(Cursor* c, uint8_t dst, uint8_t base, int32_t* disp) {
    const size_t start = c->i;
    if (c->Byte(0x48) && c->Byte(0x8B) && MemOperand(c, dst, base, disp)) return true;
    c->i = start;
    return false;
}

constexpr uint8_t kRax = 0, kRcx = 1;

// The common head of the getters: `mov rax,[rcx+d]`, `test rax,rax`, then a conditional jump around the
// "no state" path. On success `bodyStart` is where the real work begins and `coreDisp` the first offset.
bool Head(Cursor* c, int32_t* coreDisp, uintptr_t* bodyStart) {
    if (!MovR64FromMem(c, kRax, kRcx, coreDisp)) return false;
    static const uint8_t test[] = {0x48, 0x85, 0xC0};   // test rax, rax
    if (!c->Bytes(test, sizeof(test))) return false;
    if (!c->Have(2)) return false;
    const uint8_t jcc = c->bytes[c->i];
    int32_t rel = 0;
    if (jcc != 0x75 && jcc != 0x74) return false;   // jne body / je nothing
    ++c->i;
    if (!c->I8(&rel)) return false;
    const uintptr_t after = c->Here();
    *bodyStart = (jcc == 0x75) ? after + static_cast<intptr_t>(rel) : after;
    // je: the "nothing" path is at the target and the body falls through; the body follows right here.
    // jne: the body is at the target and the bytes between are the "nothing" path (xorps/ret or ret).
    return true;
}

// A cursor over the code at `address` (fresh read).
bool Open(const Reader& reader, uintptr_t address, uint8_t* buffer, Cursor* c) {
    const size_t n = Fetch(reader, address, buffer, kWindow);
    if (n == 0) return false;
    c->bytes = buffer;
    c->size = n;
    c->address = address;
    c->i = 0;
    return true;
}

bool ReadScale(const Reader& reader, uintptr_t ripAfterInstruction, int32_t rel, float* scale) {
    float v = 0.0f;
    if (!reader.Get(ripAfterInstruction + static_cast<intptr_t>(rel), &v)) return false;
    // A scale is a plain, finite, small positive number (60/2pi, 3600, 0.001 ...); anything else means
    // the instruction was something other than the multiply the decoder thinks it is.
    if (!(v > 1e-6f && v < 1e6f)) return false;
    *scale = v;
    return true;
}

}  // namespace

bool FollowExecThunk(const Reader& reader, uintptr_t thunk, uintptr_t* getter) {
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, thunk, buffer, &c)) return false;
    // The thunk steps the script's code pointer, then calls the getter (E8 rel32). The first call within
    // its first 0x40 bytes is it.
    const size_t limit = c.size < 0x40 ? c.size : 0x40;
    for (size_t i = 0; i + 5 <= limit; ++i) {
        if (buffer[i] == 0xE8) {
            int32_t rel = 0;
            std::memcpy(&rel, buffer + i + 1, 4);
            const uintptr_t target = thunk + i + 5 + static_cast<intptr_t>(rel);
            *getter = target;
            return true;
        }
    }
    return false;
}

// The other shape some getters have, on the actor that owns the car's component (the electric motor's limit):
//     mov rdx,[rcx+0xC0]  / test rdx,rdx / je   : the component, whose fields are the car state's
//     lea rax,[rdx+base]  / test rax,rax / je   : a sub-structure's address (not needed)
//     movss xmm0,[rdx+field] / mulss xmm0,[rip+scale] / ret
// The result has the field and scale; `coreDisp` is the actor's pointer to the state (0xC0), not the car object's, so the
// caller must reach the state another way (the same state the other getters reach through the object's own pointer).
bool DecodeActorFloat(const Reader& reader, uintptr_t getter, FloatField* out) {
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, getter, buffer, &c)) return false;
    int32_t coreDisp = 0;
    static const uint8_t movRdx[] = {0x48, 0x8B, 0x91};   // mov rdx, [rcx+disp32]
    if (!c.Bytes(movRdx, sizeof(movRdx)) || !c.I32(&coreDisp) || coreDisp < 0 || coreDisp > 0x1000000) return false;
    static const uint8_t testRdx[] = {0x48, 0x85, 0xD2};   // test rdx, rdx
    int32_t skip = 0;
    if (!c.Bytes(testRdx, sizeof(testRdx)) || !c.Byte(0x74) || !c.I8(&skip)) return false;
    static const uint8_t lea[] = {0x48, 0x8D, 0x82};       // lea rax, [rdx+disp32]
    static const uint8_t testRax[] = {0x48, 0x85, 0xC0};
    int32_t base = 0;
    if (!c.Bytes(lea, sizeof(lea)) || !c.I32(&base) || !c.Bytes(testRax, sizeof(testRax)) || !c.Byte(0x74) || !c.I8(&skip)) return false;
    static const uint8_t movss[] = {0xF3, 0x0F, 0x10, 0x82};   // movss xmm0, [rdx+disp32]
    int32_t fieldDisp = 0;
    if (!c.Bytes(movss, sizeof(movss)) || !c.I32(&fieldDisp) || fieldDisp < 0 || fieldDisp > 0x1000000) return false;
    static const uint8_t mulss[] = {0xF3, 0x0F, 0x59, 0x05};
    float scale = 1.0f;
    if (c.Bytes(mulss, sizeof(mulss))) {
        int32_t rel = 0;
        if (!c.I32(&rel) || !ReadScale(reader, c.Here(), rel, &scale)) return false;
    }
    if (!c.Byte(0xC3)) return false;
    out->ok = true;
    out->coreDisp = coreDisp;
    out->fieldDisp = fieldDisp;
    out->scale = scale;
    out->viaActor = true;
    return true;
}

FloatField DecodeFloatGetter(const Reader& reader, uintptr_t getter) {
    FloatField out;
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, getter, buffer, &c)) return out;
    int32_t coreDisp = 0;
    uintptr_t body = 0;
    if (!Head(&c, &coreDisp, &body)) {
        DecodeActorFloat(reader, getter, &out);
        return out;
    }

    // Jump to the body (jne) or fall through to it (je).
    Cursor b = {};
    uint8_t bodyBuffer[kWindow];
    if (!Open(reader, body, bodyBuffer, &b)) return out;

    // movss xmm0, [rax+disp]  (F3 0F 10 /r with the register field 0)
    static const uint8_t movss[] = {0xF3, 0x0F, 0x10};
    int32_t fieldDisp = 0;
    if (!b.Bytes(movss, sizeof(movss)) || !MemOperand(&b, 0, kRax, &fieldDisp)) return out;

    float scale = 1.0f;
    for (int step = 0; step < 4; ++step) {
        if (b.Byte(0xC3)) {   // ret
            out.ok = true;
            out.coreDisp = coreDisp;
            out.fieldDisp = fieldDisp;
            out.scale = scale;
            return out;
        }
        static const uint8_t mulss[] = {0xF3, 0x0F, 0x59, 0x05};   // mulss xmm0, [rip+rel]
        if (b.Bytes(mulss, sizeof(mulss))) {
            int32_t rel = 0;
            float factor = 0.0f;
            if (!b.I32(&rel) || !ReadScale(reader, b.Here(), rel, &factor)) return out;
            scale *= factor;
            continue;
        }
        if (b.Byte(0xE9)) {   // jmp rel32 to a shared conversion (m/s -> km/h): follow it once
            int32_t rel = 0;
            if (!b.I32(&rel)) return out;
            const uintptr_t target = b.Here() + static_cast<intptr_t>(rel);
            uint8_t tail[kWindow];
            Cursor t = {};
            if (!Open(reader, target, tail, &t)) return out;
            for (int tstep = 0; tstep < 4; ++tstep) {
                if (t.Byte(0xC3)) {
                    out.ok = true;
                    out.coreDisp = coreDisp;
                    out.fieldDisp = fieldDisp;
                    out.scale = scale;
                    return out;
                }
                int32_t trel = 0;
                float factor = 0.0f;
                if (!t.Bytes(mulss, sizeof(mulss)) || !t.I32(&trel) || !ReadScale(reader, t.Here(), trel, &factor)) {
                    return out;
                }
                scale *= factor;
            }
            return out;
        }
        return out;   // anything else (min/max, sign flips ...): not a plain read
    }
    return out;
}

ByteField DecodeInlineByteThunk(const Reader& reader, uintptr_t thunk) {
    ByteField out;
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, thunk, buffer, &c)) return out;
    // Scan the thunk's first bytes for movzx eax, byte [rcx+disp] (0F B6 81 d32, or 0F B6 41 d8) and the store of al to the result
    // (88 00 with r8 as base: 41 88 00).
    for (size_t i = 0; i + 8 <= c.size && i < 0x40; ++i) {
        int32_t disp = 0;
        size_t next = 0;
        if (buffer[i] == 0x0F && buffer[i + 1] == 0xB6 && buffer[i + 2] == 0x81) {
            std::memcpy(&disp, buffer + i + 3, 4);
            next = i + 7;
        } else if (buffer[i] == 0x0F && buffer[i + 1] == 0xB6 && buffer[i + 2] == 0x41) {
            disp = static_cast<int8_t>(buffer[i + 3]);
            next = i + 4;
        } else {
            continue;
        }
        if (disp < 0 || disp > 0x1000000 || next + 3 > c.size) continue;
        if (buffer[next] == 0x41 && buffer[next + 1] == 0x88 && buffer[next + 2] == 0x00) {
            out.ok = true;
            out.disp = disp;
            return out;
        }
    }
    return out;
}

PointerField DecodePointerGetter(const Reader& reader, uintptr_t getter) {
    PointerField out;
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, getter, buffer, &c)) return out;
    int32_t disp = 0;
    if (!MovR64FromMem(&c, kRax, kRcx, &disp)) return out;
    if (!c.Byte(0xC3)) return out;   // ret
    out.ok = true;
    out.disp = disp;
    return out;
}

IntField DecodeIntGetter(const Reader& reader, uintptr_t getter) {
    IntField out;
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, getter, buffer, &c)) return out;
    int32_t coreDisp = 0;
    uintptr_t body = 0;
    if (!Head(&c, &coreDisp, &body)) return out;
    Cursor b = {};
    uint8_t bodyBuffer[kWindow];
    if (!Open(reader, body, bodyBuffer, &b)) return out;
    // mov eax, [rax+disp]   (8B /r, register field 0)
    int32_t fieldDisp = 0;
    if (!b.Byte(0x8B) || !MemOperand(&b, 0, kRax, &fieldDisp) || !b.Byte(0xC3)) return out;
    out.ok = true;
    out.coreDisp = coreDisp;
    out.fieldDisp = fieldDisp;
    return out;
}

PlayerChain DecodePlayerGetter(const Reader& reader, uintptr_t getter) {
    PlayerChain out;
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, getter, buffer, &c)) return out;
    int32_t d0 = 0;
    uintptr_t body = 0;
    if (!Head(&c, &d0, &body)) return out;
    Cursor b = {};
    uint8_t bodyBuffer[kWindow];
    if (!Open(reader, body, bodyBuffer, &b)) return out;
    int32_t d1 = 0, d2 = 0, d3 = 0;
    if (!MovR64FromMem(&b, kRax, kRax, &d1)) return out;   // mov rax, [rax+d1]
    if (!MovR64FromMem(&b, kRcx, kRax, &d2)) return out;   // mov rcx, [rax+d2]
    // cmp dword [rcx+d3], 0   (83 /7 ib: register field 7)
    if (!b.Byte(0x83) || !MemOperand(&b, 7, kRcx, &d3) || !b.Byte(0x00)) return out;
    static const uint8_t sete[] = {0x0F, 0x94, 0xC0};   // sete al
    if (!b.Bytes(sete, sizeof(sete)) || !b.Byte(0xC3)) return out;
    out.ok = true;
    out.d0 = d0;
    out.d1 = d1;
    out.d2 = d2;
    out.d3 = d3;
    return out;
}

LateralGField DecodeLateralGetter(const Reader& reader, uintptr_t getter) {
    LateralGField out;
    uint8_t buffer[kWindow];
    Cursor c = {};
    if (!Open(reader, getter, buffer, &c)) return out;
    int32_t coreDisp = 0;
    if (!MovR64FromMem(&c, kRcx, kRcx, &coreDisp)) return out;   // mov rcx, [rcx+0x38]
    static const uint8_t testRcx[] = {0x48, 0x85, 0xC9};          // test rcx, rcx
    static const uint8_t noState[] = {0x0F, 0x57, 0xC0, 0xC3};    // xorps xmm0,xmm0 / ret
    int32_t skip = 0, rel = 0;
    if (!c.Bytes(testRcx, sizeof(testRcx)) || !c.Byte(0x75) || !c.I8(&skip) || skip != 4 || !c.Bytes(noState, sizeof(noState)) || !c.Byte(0xE9) || !c.I32(&rel)) return out;
    const uintptr_t body = c.Here() + static_cast<intptr_t>(rel);

    // The body is longer than the window of the other getters (the dot product sits between the loads and the division).
    uint8_t code[0x80];
    Cursor b = {};
    b.size = Fetch(reader, body, code, sizeof(code));
    if (b.size == 0) return out;
    b.bytes = code;
    b.address = body;
    int32_t flag = 0, axis = 0, accel = 0, divisor = 0;
    static const uint8_t cmpByte[] = {0x80, 0xB9};        // cmp byte [rcx+disp32], imm8
    static const uint8_t axisLoad[] = {0x0F, 0x10, 0x91};   // movups xmm2, [rcx+disp32]
    static const uint8_t accelLoad[] = {0x0F, 0x10, 0x89};  // movups xmm1, [rcx+disp32]
    if (!b.Bytes(cmpByte, sizeof(cmpByte)) || !b.I32(&flag) || !b.Byte(0x00)) return out;
    if (!b.Bytes(axisLoad, sizeof(axisLoad)) || !b.I32(&axis)) return out;
    if (!b.Bytes(accelLoad, sizeof(accelLoad)) || !b.I32(&accel)) return out;
    static const uint8_t divide[] = {0xF3, 0x0F, 0x5E, 0x81};   // divss xmm0, [rcx+disp32]
    bool found = false;
    for (size_t j = b.i; j + 8 <= b.size && !found; ++j) {
        if (std::memcmp(code + j, divide, sizeof(divide)) == 0) {
            std::memcpy(&divisor, code + j + 4, 4);
            found = true;
        }
    }
    const int32_t limit = 0x1000000;
    if (!found || flag < 0 || flag > limit || axis < 0 || axis > limit || accel < 0 || accel > limit || divisor < 0 || divisor > limit) return out;
    out.ok = true;
    out.coreDisp = coreDisp;
    out.flag = flag;
    out.axis = axis;
    out.accel = accel;
    out.divisor = divisor;
    return out;
}

}  // namespace gamemem
}  // namespace meters
