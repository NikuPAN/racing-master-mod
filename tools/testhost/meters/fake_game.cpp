#include "fake_game.h"

#include <cstddef>
#include <cstring>
#include <cwchar>
#include <initializer_list>

namespace mtr {

namespace {

// ---- what the stand-in's layout is (documented shapes of UE 4.26; the field offsets are made up) -------------------

constexpr int kObjectCount = 6000;       // the scanner wants thousands of objects, as the real table has
constexpr size_t kObjectSize = 0x800;   // like the real objects, big enough that a scan of an object stays inside it
constexpr size_t kItemSize = 24;
constexpr size_t kChunkItems = 65536;

// Where the stand-in keeps the car's numbers (not the game's offsets).
constexpr uint32_t kCoreDisp = 0x38;
constexpr uint32_t kRpmField = 0x1618;
constexpr uint32_t kLimitField = 0x150C;
constexpr uint32_t kSpeedField = 0x1888;
constexpr uint32_t kGearField = 0x17B0;
constexpr uint32_t kChain0 = 0x40, kChain1 = 0x8C0, kChain2 = 0x2F0, kChain3 = 0x6A0;
constexpr size_t kCoreSize = 0x1900;
constexpr uint32_t kManagerField = 0x70;      // where the manager object keeps the player's vehicle
constexpr uint32_t kActorCoreDisp = 0xA0;     // where an actor (the vehicle object) keeps its pointer to the state
constexpr uint32_t kElecMaxField = 0x1688;
constexpr uint32_t kFinishedField = 0xB0;     // the vehicle object's race-finished byte
constexpr uint32_t kRaceClockField = 0x1430;  // the race clock: the studied 0xF430 moved as the engine speed is (0x1618 here, 0xF618 there)
constexpr int kNameTotal = 8;

constexpr float kRpmPerRadian = 9.5492964f;   // 60 / 2pi
constexpr float kScaleA = 3600.0f, kScaleB = 0.001f;

struct FakePool {
    uint64_t lock;
    uint32_t currentBlock;
    uint32_t cursor;
    uint64_t blocks[8192];
};

struct FakeArray {
    int32_t objFirstGcIndex;
    int32_t objLastNonGcIndex;
    int32_t maxObjectsNotConsideredByGc;
    bool openForDisregardForGc;
    uint8_t pad[3];
    uint64_t objects;      // 0x10: FUObjectItem**
    uint64_t preAllocated; // 0x18
    int32_t maxElements;   // 0x20
    int32_t numElements;   // 0x24
    int32_t maxChunks;     // 0x28
    int32_t numChunks;     // 0x2C
};

alignas(16) FakePool g_pool;
alignas(16) uint8_t g_nameBlock[1u << 17];
alignas(16) FakeArray g_array;
alignas(16) uint64_t g_chunkTable[1];
alignas(16) uint8_t g_chunk[kChunkItems * kItemSize];
alignas(16) uint8_t g_objects[kObjectCount][kObjectSize];

alignas(16) uint8_t g_core[3][kCoreSize];   // the AI car, the player's car, the player's new car after a restart (SetFakeRestart)
alignas(16) uint8_t g_p1[2][0x900];
alignas(16) uint8_t g_p2[2][0x300];
alignas(16) uint8_t g_p3[2][0x6B0];

// The names of the five native functions, each preceded by a 0 byte, in writable data the scanner reads.
char g_strings[] = "\0GetEngineRPM\0GetEngineRevLimitRate\0GetSpeedKPH\0GetCurrentGear\0IsPlayer\0GetPlayerVehicle\0GetElectricalEngineMaxRotationRate\0GetIsFinished\0";
const char* const kNames[kNameTotal] = {"GetEngineRPM", "GetEngineRevLimitRate", "GetSpeedKPH", "GetCurrentGear", "IsPlayer",
                                        "GetPlayerVehicle", "GetElectricalEngineMaxRotationRate", "GetIsFinished"};

struct Pair {
    const char* name;
    const void* function;
};
Pair g_decoyPairs[kNameTotal];   // name -> a function that is not a getter (as the game's construct stubs)
Pair g_realPairs[kNameTotal];    // name -> the exec thunk

alignas(16) uint8_t g_decoyCode[64];
alignas(16) uint8_t g_thunk[kNameTotal][64];
alignas(16) uint8_t g_getter[kNameTotal][64];
alignas(16) uint8_t g_conv[32];
alignas(16) float g_scales[3] = {kRpmPerRadian, kScaleA, kScaleB};

bool g_built = false;
uint32_t g_next = 0;
uint8_t* g_playerObject = nullptr;
uint32_t g_playerIndex = 0;
uint8_t* g_managerObject = nullptr;
uint8_t* g_vehicleObject = nullptr;
uint32_t g_vehicleIndex = 0;
int g_managerMode = 1;                 // what the manager holds: 0 nothing, 1 the player's vehicle component, 2 its pawn, 3 the rival's component
uint8_t* g_pawnObject = nullptr;
uint8_t* g_rivalPawn = nullptr;
uint8_t* g_rivalVehicle = nullptr;
uint32_t g_rivalIndex = 0;
uint8_t* g_rallyAssist = nullptr;      // the rally assist object on the player's vehicle (SetFakeRallyEvent)
uint32_t g_rallyIndex = 0;
constexpr uint32_t kOwnerField = 0x98;            // where the vehicle component keeps the pawn it belongs to
constexpr uint32_t kPawnHoldsField = 0x100;       // where a pawn keeps its vehicle component (the two point at each other, as in the game)
uint8_t* g_newVehicle = nullptr;       // the player's new vehicle component after a restart from the pause menu (SetFakeRestart)
uint32_t g_newVehicleIndex = 0;
uint8_t* g_newPawn = nullptr;          // the new pawn of SetFakeRestart(2)
uint8_t* g_secondManager = nullptr;    // the second race-progress object of SetFakeRestart(2)
uint32_t g_secondManagerIndex = 0;

// ---- helpers --------------------------------------------------------------------------------------------------------

void Put32(uint8_t* at, int32_t v) { std::memcpy(at, &v, 4); }
void Put64(uint8_t* at, uint64_t v) { std::memcpy(at, &v, 8); }

void Rel32(uint8_t* at, const void* target) {
    const intptr_t rel = reinterpret_cast<intptr_t>(target) - (reinterpret_cast<intptr_t>(at) + 4);
    Put32(at, static_cast<int32_t>(rel));
}

struct Asm {
    uint8_t* base;
    size_t n = 0;
    void B(std::initializer_list<uint8_t> bytes) {
        for (uint8_t b : bytes) base[n++] = b;
    }
    void D32(int32_t v) {
        Put32(base + n, v);
        n += 4;
    }
    uint8_t* Rel() {   // a rel32 slot to patch later
        uint8_t* at = base + n;
        n += 4;
        return at;
    }
};

uint32_t AddName(const char* text) {
    // The game's entry format: a 4-byte id (the entry's own index), a 2-byte header (the length shifted up one bit),
    // the characters; the next entry starts on a 4-byte boundary.
    const uint32_t index = g_pool.cursor / 4;
    const size_t length = std::strlen(text);
    const uint16_t header = static_cast<uint16_t>(length << 1);
    std::memcpy(g_nameBlock + g_pool.cursor, &index, 4);
    std::memcpy(g_nameBlock + g_pool.cursor + 4, &header, 2);
    std::memcpy(g_nameBlock + g_pool.cursor + 6, text, length);
    g_pool.cursor += static_cast<uint32_t>((6 + length + 3) & ~size_t(3));
    return index;
}

// A name that is not plain ASCII: the pool keeps it in UTF-16, bit 0 of the header set and the length counted in characters.
void AddWideName(const wchar_t* text) {
    const uint32_t index = g_pool.cursor / 4;
    const size_t length = std::wcslen(text);
    const uint16_t header = static_cast<uint16_t>((length << 1) | 1);
    std::memcpy(g_nameBlock + g_pool.cursor, &index, 4);
    std::memcpy(g_nameBlock + g_pool.cursor + 4, &header, 2);
    std::memcpy(g_nameBlock + g_pool.cursor + 6, text, length * 2);
    g_pool.cursor += static_cast<uint32_t>((6 + length * 2 + 3) & ~size_t(3));
}

uint8_t* NewObject(const char* name, uint8_t* cls, uint8_t* outer) {
    const uint32_t index = g_next++;
    uint8_t* o = g_objects[index];
    std::memset(o, 0, kObjectSize);
    Put64(o + 0x00, 0x00007FF700001000ull);   // a vtable pointer that points nowhere in particular
    Put32(o + 0x0C, static_cast<int32_t>(index));
    Put64(o + 0x10, reinterpret_cast<uint64_t>(cls));
    Put32(o + 0x18, static_cast<int32_t>(AddName(name)));
    Put64(o + 0x30, reinterpret_cast<uint64_t>(outer));   // not 0x20: the reader must calibrate where the outer object is
    Put64(g_chunk + static_cast<size_t>(index) * kItemSize, reinterpret_cast<uint64_t>(o));
    return o;
}

void SetSuper(uint8_t* cls, uint8_t* super) { Put64(cls + 0x40, reinterpret_cast<uint64_t>(super)); }

void WriteCar(int slot, const FakeCar& car) {
    float raw = car.rpm / kRpmPerRadian;
    std::memcpy(g_core[slot] + kRpmField, &raw, 4);
    raw = car.revLimitRpm / kRpmPerRadian;
    std::memcpy(g_core[slot] + kLimitField, &raw, 4);
    raw = car.speedKph / (kScaleA * kScaleB);
    std::memcpy(g_core[slot] + kSpeedField, &raw, 4);
    std::memcpy(g_core[slot] + kGearField, &car.rawGear, 4);
}

void MakeCarInstance(int slot, uint8_t* object, bool player) {
    Put64(object + kCoreDisp, reinterpret_cast<uint64_t>(g_core[slot]));
    Put64(object + kChain0, reinterpret_cast<uint64_t>(g_p1[slot]));
    Put64(g_p1[slot] + kChain1, reinterpret_cast<uint64_t>(g_p2[slot]));
    Put64(g_p2[slot] + kChain2, reinterpret_cast<uint64_t>(g_p3[slot]));
    Put32(g_p3[slot] + kChain3, player ? 0 : 1);
}

// ---- the code the decoder reads ---------------------------------------------------------------------------------------

void BuildCode() {
    // Exec thunks: the prologue and the call to the getter, as in the game.
    for (int i = 0; i < kNameTotal; ++i) {
        if (i == 7) {
            // GetIsFinished: the thunk reads the byte itself (no getter behind it), as the game's does.
            Asm a = {g_thunk[i]};
            a.B({0x48, 0x8B, 0x42, 0x20, 0x45, 0x33, 0xC9, 0x48, 0x85, 0xC0, 0x41, 0x0F, 0x95, 0xC1, 0x4C, 0x03, 0xC8, 0x4C, 0x89, 0x4A, 0x20});
            a.B({0x0F, 0xB6, 0x81});
            a.D32(static_cast<int32_t>(kFinishedField));
            a.B({0x41, 0x88, 0x00, 0xC3});
            continue;
        }
        Asm a = {g_thunk[i]};
        a.B({0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x42, 0x20, 0x45, 0x33, 0xC9, 0x48, 0x85, 0xC0, 0x49, 0x8B, 0xD8, 0x41,
             0x0F, 0x95, 0xC1, 0x4C, 0x03, 0xC8, 0x4C, 0x89, 0x4A, 0x20, 0xE8});
        Rel32(a.Rel(), g_getter[i]);
        if (i == 5) {
            a.B({0x48, 0x89, 0x03, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3});   // mov [rbx], rax
        } else {
            a.B({0xF3, 0x0F, 0x11, 0x03, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3});
        }
    }
    // The decoy: a construct stub of the game's kind (it has a call in it, and no getter behind it).
    {
        Asm a = {g_decoyCode};
        a.B({0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x48, 0x85, 0xC0, 0x75, 0x1A, 0x48, 0x8D, 0x15, 0, 0, 0, 0,
             0x48, 0x8D, 0x0D, 0, 0, 0, 0, 0xE8, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3});
    }
    // GetEngineRPM and GetEngineRevLimitRate: a float behind the car's state, times 60/2pi.
    const uint32_t floatFields[2] = {kRpmField, kLimitField};
    for (int i = 0; i < 2; ++i) {
        Asm a = {g_getter[i]};
        a.B({0x48, 0x8B, 0x41, static_cast<uint8_t>(kCoreDisp), 0x48, 0x85, 0xC0, 0x75, 0x04, 0x0F, 0x57, 0xC0, 0xC3});
        a.B({0xF3, 0x0F, 0x10, 0x80});
        a.D32(static_cast<int32_t>(floatFields[i]));
        a.B({0xF3, 0x0F, 0x59, 0x05});
        Rel32(a.Rel(), &g_scales[0]);
        a.B({0xC3});
    }
    // GetSpeedKPH: a float, then a jump to the shared m/s to km/h conversion (two multiplies).
    {
        Asm a = {g_getter[2]};
        a.B({0x48, 0x8B, 0x41, static_cast<uint8_t>(kCoreDisp), 0x48, 0x85, 0xC0, 0x75, 0x04, 0x0F, 0x57, 0xC0, 0xC3});
        a.B({0xF3, 0x0F, 0x10, 0x80});
        a.D32(static_cast<int32_t>(kSpeedField));
        a.B({0xE9});
        Rel32(a.Rel(), g_conv);
        Asm c = {g_conv};
        c.B({0xF3, 0x0F, 0x59, 0x05});
        Rel32(c.Rel(), &g_scales[1]);
        c.B({0xF3, 0x0F, 0x59, 0x05});
        Rel32(c.Rel(), &g_scales[2]);
        c.B({0xC3});
    }
    // GetCurrentGear: an integer.
    {
        Asm a = {g_getter[3]};
        a.B({0x48, 0x8B, 0x41, static_cast<uint8_t>(kCoreDisp), 0x48, 0x85, 0xC0, 0x75, 0x01, 0xC3, 0x8B, 0x80});
        a.D32(static_cast<int32_t>(kGearField));
        a.B({0xC3});
    }
    // IsPlayer: three pointers and a compare with 0.
    {
        Asm a = {g_getter[4]};
        a.B({0x48, 0x8B, 0x41, static_cast<uint8_t>(kChain0), 0x48, 0x85, 0xC0, 0x75, 0x01, 0xC3});
        a.B({0x48, 0x8B, 0x80});
        a.D32(static_cast<int32_t>(kChain1));
        a.B({0x48, 0x8B, 0x88});
        a.D32(static_cast<int32_t>(kChain2));
        a.B({0x83, 0xB9});
        a.D32(static_cast<int32_t>(kChain3));
        a.B({0x00, 0x0F, 0x94, 0xC0, 0xC3});
    }
    // GetPlayerVehicle: a pointer field of the manager object, returned as it is.
    {
        Asm a = {g_getter[5]};
        a.B({0x48, 0x8B, 0x41, static_cast<uint8_t>(kManagerField), 0xC3});
    }
    // GetElectricalEngineMaxRotationRate: on the actor, which reaches the state through its own pointer, then a float times 60/2pi.
    {
        Asm a = {g_getter[6]};
        a.B({0x48, 0x8B, 0x91});
        a.D32(static_cast<int32_t>(kActorCoreDisp));
        a.B({0x48, 0x85, 0xD2, 0x74, 0x1D, 0x48, 0x8D, 0x82});
        a.D32(0x1668);
        a.B({0x48, 0x85, 0xC0, 0x74, 0x11, 0xF3, 0x0F, 0x10, 0x82});
        a.D32(static_cast<int32_t>(kElecMaxField));
        a.B({0xF3, 0x0F, 0x59, 0x05});
        Rel32(a.Rel(), &g_scales[0]);
        a.B({0xC3, 0x0F, 0x57, 0xC0, 0xC3});
    }
    // The tables of native functions: names in g_strings, function pointers to the decoy or the real thunk.
    const char* at = g_strings + 1;
    for (int i = 0; i < kNameTotal; ++i) {
        g_decoyPairs[i] = {at, g_decoyCode};
        g_realPairs[i] = {at, g_thunk[i]};
        at += std::strlen(at) + 1;
    }
}

}  // namespace

void BuildFakeGame() {
    if (g_built) return;
    g_built = true;
    BuildCode();

    // The name pool: block 0, with "None" and "ByteProperty" first, as the engine registers them.
    g_pool.currentBlock = 0;
    g_pool.cursor = 0;
    g_pool.blocks[0] = reinterpret_cast<uint64_t>(g_nameBlock);
    AddName("None");
    AddName("ByteProperty");
    AddWideName(L"測試");   // "測試": the walk over every name must step over a wide one

    // The object array: one chunk.
    g_chunkTable[0] = reinterpret_cast<uint64_t>(g_chunk);
    g_array.objects = reinterpret_cast<uint64_t>(g_chunkTable);
    g_array.maxElements = static_cast<int32_t>(kChunkItems);
    g_array.maxChunks = 1;
    g_array.numChunks = 1;

    // The root classes: Object <- Field <- Struct <- Class, and Function. "Class" is an instance of itself.
    uint8_t* package = NewObject("/Script/CoreUObject", nullptr, nullptr);
    uint8_t* object = NewObject("Object", nullptr, package);
    uint8_t* field = NewObject("Field", nullptr, package);
    uint8_t* structure = NewObject("Struct", nullptr, package);
    uint8_t* klass = NewObject("Class", nullptr, package);
    uint8_t* function = NewObject("Function", klass, package);
    for (uint8_t* o : {object, field, structure, klass}) Put64(o + 0x10, reinterpret_cast<uint64_t>(klass));
    Put64(package + 0x10, reinterpret_cast<uint64_t>(object));
    SetSuper(field, object);
    SetSuper(structure, field);
    SetSuper(klass, structure);
    SetSuper(function, structure);

    // The car class, a class derived from it, an unrelated class with a function of the same name as a getter.
    uint8_t* fakePackage = NewObject("/Script/FakeGame", package, nullptr);
    uint8_t* carClass = NewObject("FakeCar", klass, fakePackage);
    SetSuper(carClass, object);
    uint8_t* blueprintClass = NewObject("FakeCar_BP_C", klass, fakePackage);
    SetSuper(blueprintClass, carClass);
    uint8_t* otherClass = NewObject("FakeOther", klass, fakePackage);
    SetSuper(otherClass, object);
    for (int i = 0; i < 5; ++i) {
        uint8_t* f = NewObject(kNames[i], function, carClass);
        Put64(f + 0xD8, reinterpret_cast<uint64_t>(g_thunk[i]));
    }
    // The game's manager of the local player's vehicle: a class with GetPlayerVehicle, its default object (holds nothing) and its
    // instance, which holds the vehicle object below.
    uint8_t* managerClass = NewObject("FakeRaceManager", klass, fakePackage);
    SetSuper(managerClass, object);
    uint8_t* vehicleClass = NewObject("FakeVehicleComponent", klass, fakePackage);
    SetSuper(vehicleClass, object);
    uint8_t* getPlayerVehicle = NewObject("GetPlayerVehicle", function, managerClass);
    Put64(getPlayerVehicle + 0xD8, reinterpret_cast<uint64_t>(g_thunk[5]));
    uint8_t* getIsFinished = NewObject("GetIsFinished", function, vehicleClass);
    Put64(getIsFinished + 0xD8, reinterpret_cast<uint64_t>(g_thunk[7]));
    uint8_t* decoyFunction = NewObject("GetEngineRPM", function, otherClass);   // same name, another class, no thunk
    Put64(decoyFunction + 0xD8, 0x00007FF7DEADBEE0ull);

    // The cars: the class's default object (no car state), an AI car, and the player's car of the derived class.
    NewObject("Default__FakeCar", carClass, fakePackage);
    uint8_t* ai = NewObject("FakeCar_AI", carClass, fakePackage);
    MakeCarInstance(0, ai, false);
    g_playerObject = NewObject("FakeCar_Player", blueprintClass, fakePackage);
    g_playerIndex = g_next - 1;
    MakeCarInstance(1, g_playerObject, true);

    // The pawns the cars belong to (the vehicle components point at them).
    uint8_t* fakePawnClass = NewObject("FakePawn_C", klass, fakePackage);
    SetSuper(fakePawnClass, object);
    g_pawnObject = NewObject("FakePawn_0", fakePawnClass, fakePackage);
    g_rivalPawn = NewObject("FakePawn_1", fakePawnClass, fakePackage);

    NewObject("Default__FakeRaceManager", managerClass, fakePackage);
    g_managerObject = NewObject("FakeRaceManager_0", managerClass, fakePackage);
    g_vehicleObject = NewObject("FakeVehicle", vehicleClass, fakePackage);
    g_vehicleIndex = g_next - 1;
    Put64(g_vehicleObject + kActorCoreDisp, reinterpret_cast<uint64_t>(g_core[1]));
    Put64(g_vehicleObject + kOwnerField, reinterpret_cast<uint64_t>(g_pawnObject));
    // The rival's vehicle component: its own state (the AI car's) and its own pawn.
    g_rivalVehicle = NewObject("FakeVehicleRival", vehicleClass, fakePackage);
    g_rivalIndex = g_next - 1;
    Put64(g_rivalVehicle + kActorCoreDisp, reinterpret_cast<uint64_t>(g_core[0]));
    Put64(g_rivalVehicle + kOwnerField, reinterpret_cast<uint64_t>(g_rivalPawn));
    Put64(g_pawnObject + kPawnHoldsField, reinterpret_cast<uint64_t>(g_vehicleObject));
    // (The rival's pawn holds nothing: it sits right after the player's in this table, inside the 0x1000 bytes read from a held pawn.)
    SetFakeManagerHolds(1);
    // A race restarted from the pause menu: the player's new vehicle component with a car state of its own, a new pawn and a second
    // race-progress object; out of the object table until SetFakeRestart lists them.
    g_newVehicle = NewObject("FakeVehicleRetry", vehicleClass, fakePackage);
    g_newVehicleIndex = g_next - 1;
    Put64(g_newVehicle + kActorCoreDisp, reinterpret_cast<uint64_t>(g_core[2]));
    g_newPawn = NewObject("FakePawn_2", fakePawnClass, fakePackage);
    g_secondManager = NewObject("FakeRaceManager_1", managerClass, fakePackage);
    g_secondManagerIndex = g_next - 1;
    Put64(g_secondManager + kManagerField, reinterpret_cast<uint64_t>(g_newPawn));
    SetFakeRestart(0);

    // The rally event's assist configuration: a class named as the game's (Rally_C), its default object (outer: the package, never counted), and an
    // instance on the player's vehicle object, out of the object table until a test lists it (SetFakeRallyEvent).
    uint8_t* rallyClass = NewObject("Rally_C", klass, fakePackage);
    SetSuper(rallyClass, object);
    NewObject("Default__Rally_C", rallyClass, fakePackage);
    g_rallyAssist = NewObject("Rally_C", rallyClass, g_vehicleObject);
    g_rallyIndex = g_next - 1;
    SetFakeRallyEvent(false);

    // Decoys the rally check must not take for the rally event (they were also what the removed scene probe of 2026-12-03 looked
    // for): a world in a map package and a game mode whose names hold "Rally", and an enum value with "Rally" in the name pool only.
    uint8_t* engine = NewObject("/Script/Engine", package, nullptr);
    uint8_t* worldClass = NewObject("World", klass, engine);
    SetSuper(worldClass, object);
    uint8_t* mapPackage = NewObject("/Game/Maps/FakeStage_Rally", package, nullptr);
    NewObject("FakeStage_Rally", worldClass, mapPackage);
    uint8_t* modeBase = NewObject("GameModeBase", klass, engine);
    SetSuper(modeBase, object);
    uint8_t* modeClass = NewObject("BP_FakeRallyMode_C", klass, fakePackage);
    SetSuper(modeClass, modeBase);
    NewObject("Default__BP_FakeRallyMode_C", modeClass, fakePackage);
    NewObject("BP_FakeRallyMode_C_0", modeClass, mapPackage);
    AddName("EFakeEvent::Rally");
    AddName("HorizontalAlignment");

    // Thousands of other objects, as in any game.
    uint8_t* filler = nullptr;
    while (g_next < kObjectCount) {
        filler = NewObject("Filler", object, package);
        (void)filler;
    }
    g_array.numElements = static_cast<int32_t>(g_next);

    FakeCar ai0;
    ai0.speedKph = 120.0f;
    ai0.rpm = 4000.0f;
    ai0.revLimitRpm = 7000.0f;
    ai0.rawGear = 3;
    WriteCar(0, ai0);
    FakeCar me;
    me.rpm = 1000.0f;
    me.revLimitRpm = 9000.0f;
    me.rawGear = 0;
    WriteCar(1, me);
    FakeCar grid;   // the new car of a restart, on the starting grid
    grid.rpm = 1000.0f;
    grid.revLimitRpm = 9000.0f;
    grid.rawGear = 1;
    WriteCar(2, grid);
}

void SetFakePlayerCar(const FakeCar& car) { WriteCar(1, car); }
void SetFakeAiCar(const FakeCar& car) { WriteCar(0, car); }

void RemoveFakePlayerCar() {
    Put64(g_chunk + static_cast<size_t>(g_playerIndex) * kItemSize, 0);
}

void RestoreFakePlayerCar() {
    Put64(g_chunk + static_cast<size_t>(g_playerIndex) * kItemSize, reinterpret_cast<uint64_t>(g_playerObject));
}

void SetFakeVehicleComponentsListed(bool listed) {
    Put64(g_chunk + static_cast<size_t>(g_vehicleIndex) * kItemSize, listed ? reinterpret_cast<uint64_t>(g_vehicleObject) : 0);
    Put64(g_chunk + static_cast<size_t>(g_rivalIndex) * kItemSize, listed ? reinterpret_cast<uint64_t>(g_rivalVehicle) : 0);
}

void SetFakeRivalListed(bool listed) {
    Put64(g_chunk + static_cast<size_t>(g_rivalIndex) * kItemSize, listed ? reinterpret_cast<uint64_t>(g_rivalVehicle) : 0);
}

void SetFakeRallyEvent(bool rally) {
    Put64(g_chunk + static_cast<size_t>(g_rallyIndex) * kItemSize, rally ? reinterpret_cast<uint64_t>(g_rallyAssist) : 0);
}

void SetFakeRaceFinished(bool finished) {
    g_vehicleObject[kFinishedField] = finished ? 1 : 0;
}

void SetFakeRaceClock(float seconds) {
    std::memcpy(g_core[1] + kRaceClockField, &seconds, 4);
}

void SetFakeManagerHolds(int mode) {
    g_managerMode = mode;
    uint8_t* held = nullptr;
    if (mode == 1) held = g_vehicleObject;
    if (mode == 2) held = g_pawnObject;
    if (mode == 3) held = g_rivalVehicle;
    Put64(g_managerObject + kManagerField, reinterpret_cast<uint64_t>(held));
}

void SetFakeRestart(int mode) {
    const bool listed = mode != 0;
    Put64(g_chunk + static_cast<size_t>(g_newVehicleIndex) * kItemSize, listed ? reinterpret_cast<uint64_t>(g_newVehicle) : 0);
    Put64(g_chunk + static_cast<size_t>(g_secondManagerIndex) * kItemSize, mode == 2 ? reinterpret_cast<uint64_t>(g_secondManager) : 0);
    uint8_t* newOwner = mode == 2 ? g_newPawn : g_pawnObject;
    Put64(g_newVehicle + kOwnerField, listed ? reinterpret_cast<uint64_t>(newOwner) : 0);
    Put64(g_newPawn + kPawnHoldsField, mode == 2 ? reinterpret_cast<uint64_t>(g_newVehicle) : 0);
    // Mode 1: the old pawn now holds only its new component; the old component still points at the pawn.
    Put64(g_pawnObject + kPawnHoldsField, reinterpret_cast<uint64_t>(mode == 1 ? g_newVehicle : g_vehicleObject));
}

void SetFakeAiLooksLikePlayer(bool looks) {
    const int32_t flag = looks ? 0 : 1;
    std::memcpy(g_p3[0] + kChain3, &flag, 4);
}

void SwapFakePlayerFlags() {
    int32_t a = 0, b = 0;
    std::memcpy(&a, g_p3[0] + kChain3, 4);
    std::memcpy(&b, g_p3[1] + kChain3, 4);
    std::memcpy(g_p3[0] + kChain3, &b, 4);
    std::memcpy(g_p3[1] + kChain3, &a, 4);
}

}  // namespace mtr
