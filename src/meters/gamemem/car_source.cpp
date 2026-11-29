#include "car_source.h"

#include "../../core/log.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>

namespace meters {
namespace gamemem {

namespace {

// The native functions whose bodies say where the car's numbers live. Order matters: it indexes thunks_.
// The first five are needed; the rest only tell what kind of car it is (how many forward gears, how fast it can go, its
// class) and are used when the game's code for them has the shape the decoder knows.
constexpr int kCoreNames = 5;
constexpr int kNameCount = 13;
const char* const kNames[kNameCount] = {"GetEngineRPM", "GetEngineRevLimitRate", "GetSpeedKPH", "GetCurrentGear", "IsPlayer",
                                         "GetTopGear", "GetMaxSpeed", "GetEstimatedTopSpeed", "GetCarClass",
                                         "GetElectricalEngineRotationRate", "GetElectricalEngineMaxRotationRate", "GetPlayerVehicle", "GetIsFinished"};
enum { kRpm = 0, kLimit = 1, kSpeed = 2, kGear = 3, kPlayer = 4, kTopGear = 5, kMaxSpeed = 6, kEstTopSpeed = 7, kClass = 8,
       kElecRpm = 9, kElecMax = 10, kPlayerVehicle = 11, kFinished = 12 };

constexpr size_t kPiece = 1u << 20;
constexpr size_t kOverlap = 64;
constexpr int kMaxStringHits = 4;
constexpr int kMaxCandidates = 16;

uint64_t NowMs() {
    return GetTickCount64();
}

// ---- finding the getters in the executable --------------------------------------------------------------------

struct GetterScan {
    const ImageInfo* image;
    Reader reader;
    uintptr_t strings[kNameCount][kMaxStringHits];
    int stringCount[kNameCount];
    // What decoded.
    FloatField rpm, limit, speed;
    IntField gear;
    PlayerChain player;
    IntField topGear, carClass;
    FloatField maxSpeed, estTopSpeed;
    FloatField elecRpm, elecMax;
    PointerField playerVehicle;
    ByteField finished;
    uintptr_t thunks[kNameCount];
};

bool StringVisit(void* context, const uint8_t* bytes, size_t size, uintptr_t address) {
    GetterScan* scan = static_cast<GetterScan*>(context);
    for (size_t i = 0; i + 2 < size; ++i) {
        if (bytes[i] != 0) continue;
        const uint8_t first = bytes[i + 1];
        if (first != 'G' && first != 'I') continue;
        for (int n = 0; n < kNameCount; ++n) {
            const size_t length = std::strlen(kNames[n]);
            if (i + 2 + length >= size || bytes[i + 1] != static_cast<uint8_t>(kNames[n][0])) continue;
            if (std::memcmp(bytes + i + 1, kNames[n], length) != 0 || bytes[i + 1 + length] != 0) continue;
            const uintptr_t at = address + i + 1;
            bool known = false;
            for (int k = 0; k < scan->stringCount[n]; ++k) known = known || scan->strings[n][k] == at;
            if (!known && scan->stringCount[n] < kMaxStringHits) scan->strings[n][scan->stringCount[n]++] = at;
        }
    }
    return true;
}

// A table of native functions is pairs of (name pointer, function pointer). A pair whose name pointer is one of
// the strings found is a thunk candidate; it counts when it leads to a getter of the expected shape.
void TryThunk(GetterScan* scan, int name, uintptr_t thunk) {
    if (scan->thunks[name] != 0 || !scan->image->Contains(thunk)) return;
    if (name == kFinished) {
        // The exec thunk reads the byte itself (no getter behind it).
        scan->finished = DecodeInlineByteThunk(scan->reader, thunk);
        if (scan->finished.ok) scan->thunks[name] = thunk;
        return;
    }
    uintptr_t getter = 0;
    if (!FollowExecThunk(scan->reader, thunk, &getter) || !scan->image->Contains(getter)) return;
    bool ok = false;
    switch (name) {
        case kRpm: scan->rpm = DecodeFloatGetter(scan->reader, getter); ok = scan->rpm.ok; break;
        case kLimit: scan->limit = DecodeFloatGetter(scan->reader, getter); ok = scan->limit.ok; break;
        case kSpeed: scan->speed = DecodeFloatGetter(scan->reader, getter); ok = scan->speed.ok; break;
        case kGear: scan->gear = DecodeIntGetter(scan->reader, getter); ok = scan->gear.ok; break;
        case kPlayer: scan->player = DecodePlayerGetter(scan->reader, getter); ok = scan->player.ok; break;
        case kTopGear: scan->topGear = DecodeIntGetter(scan->reader, getter); ok = scan->topGear.ok; break;
        case kMaxSpeed: scan->maxSpeed = DecodeFloatGetter(scan->reader, getter); ok = scan->maxSpeed.ok; break;
        case kEstTopSpeed: scan->estTopSpeed = DecodeFloatGetter(scan->reader, getter); ok = scan->estTopSpeed.ok; break;
        case kClass: scan->carClass = DecodeIntGetter(scan->reader, getter); ok = scan->carClass.ok; break;
        case kElecRpm: scan->elecRpm = DecodeFloatGetter(scan->reader, getter); ok = scan->elecRpm.ok; break;
        case kElecMax: scan->elecMax = DecodeFloatGetter(scan->reader, getter); ok = scan->elecMax.ok; break;
        case kPlayerVehicle: scan->playerVehicle = DecodePointerGetter(scan->reader, getter); ok = scan->playerVehicle.ok; break;
    }
    if (ok) scan->thunks[name] = thunk;
}

bool PointerVisit(void* context, const uint8_t* bytes, size_t size, uintptr_t /*address*/) {
    GetterScan* scan = static_cast<GetterScan*>(context);
    for (size_t i = 0; i + 16 <= size; i += 8) {
        uint64_t value;
        std::memcpy(&value, bytes + i, 8);
        if (value < 0x10000) continue;
        for (int n = 0; n < kNameCount; ++n) {
            for (int k = 0; k < scan->stringCount[n]; ++k) {
                if (scan->strings[n][k] != value) continue;
                uint64_t thunk;
                std::memcpy(&thunk, bytes + i + 8, 8);
                TryThunk(scan, n, static_cast<uintptr_t>(thunk));
            }
        }
    }
    return true;
}

// ---- finding the class ------------------------------------------------------------------------------------------

struct FunctionHit {
    uintptr_t object;
    uintptr_t outer;
    int name;
    bool confirmed;   // the function object holds the thunk we decoded
};

struct ClassScan {
    const UeReader* ue;
    uintptr_t functionClass;
    const uintptr_t* thunks;
    FunctionHit hits[96];
    int hitCount;
};

bool FunctionVisit(void* context, uintptr_t object, uint32_t) {
    ClassScan* scan = static_cast<ClassScan*>(context);
    if (scan->ue->ClassOf(object) != scan->functionClass) return true;
    char name[64];
    if (!scan->ue->ObjectName(object, name, sizeof(name))) return true;
    for (int n = 0; n < kCoreNames; ++n) {
        if (std::strcmp(name, kNames[n]) != 0) continue;
        if (scan->hitCount >= 96) return false;
        FunctionHit& hit = scan->hits[scan->hitCount++];
        hit.object = object;
        hit.outer = scan->ue->OuterOf(object);
        hit.name = n;
        hit.confirmed = false;
        // The UFunction keeps the native function's address (UFunction::Func) a little past the UStruct part.
        uint8_t body[0xF0];
        if (scan->thunks[n] != 0 && ReadMemory(object + 0x30, body, sizeof(body))) {
            for (size_t i = 0; i + 8 <= sizeof(body); i += 8) {
                uint64_t v;
                std::memcpy(&v, body + i, 8);
                if (v == scan->thunks[n]) hit.confirmed = true;
            }
        }
        break;
    }
    return true;
}

// ---- finding the car ---------------------------------------------------------------------------------------------

struct Candidate {
    uintptr_t object;
    bool player;
    float rpm;
};

struct CarScan {
    CarFinder* finder;
    const UeReader* ue;
    bool (*isCar)(CarFinder*, uintptr_t);
    Candidate list[kMaxCandidates];
    int count;
    int seen;
};

}  // namespace

bool CarFinder::IsCarClass(uintptr_t cls) {
    if (cls == 0 || carClass_ == 0) return false;
    const auto found = classMemo_.find(cls);
    if (found != classMemo_.end()) return found->second != 0;
    const bool car = ue_.IsSubclass(cls, carClass_);
    classMemo_[cls] = car ? 1 : 0;
    return car;
}

void ScanGetters(const ImageInfo& image, Getters* out) {
    GetterScan scan = {};
    scan.image = &image;
    scan.reader = ProcessReader();
    for (int i = 0; i < image.count; ++i) {
        if (!image.sections[i].executable) ForEachReadable(image.sections[i].range, kPiece, kOverlap, &StringVisit, &scan);
    }
    for (int i = 0; i < image.count; ++i) {
        if (!image.sections[i].executable) ForEachReadable(image.sections[i].range, kPiece, kOverlap, &PointerVisit, &scan);
    }
    out->rpm = scan.rpm;
    out->limit = scan.limit;
    out->speed = scan.speed;
    out->gear = scan.gear;
    out->player = scan.player;
    out->topGear = scan.topGear;
    out->carClass = scan.carClass;
    out->maxSpeed = scan.maxSpeed;
    out->estTopSpeed = scan.estTopSpeed;
    out->elecRpm = scan.elecRpm;
    out->elecMax = scan.elecMax;
    out->playerVehicle = scan.playerVehicle;
    out->finished = scan.finished;
    for (int n = 0; n < kNameCount; ++n) {
        out->thunks[n] = scan.thunks[n];
        out->stringHits[n] = scan.stringCount[n];
    }
}

bool CarFinder::FindGetters(const ImageInfo& image) {
    Getters found;
    ScanGetters(image, &found);
    for (int n = 0; n < kCoreNames; ++n) {
        if (found.stringHits[n] == 0) {
            Log("meters: the game's memory: the game's function \"%s\" is not in this build's executable", kNames[n]);
        }
    }
    rpm_ = found.rpm;
    limit_ = found.limit;
    speed_ = found.speed;
    gear_ = found.gear;
    player_ = found.player;
    topGear_ = found.topGear;
    carClass_Field_ = found.carClass;
    maxSpeed_ = found.maxSpeed;
    estTopSpeed_ = found.estTopSpeed;
    elecRpm_ = found.elecRpm;
    elecMax_ = found.elecMax;
    playerVehicle_ = found.playerVehicle;
    finished_ = found.finished;
    // The motor's limit is read through the actor's pointer to the state (0xC0), not the car object's: the state is the same one
    // the other getters reach through the object's own pointer, so it is read the same way (field offsets are in the state).
    // The actor's pointer is kept: the game's own "player vehicle" may be an actor, not a car object.
    actorStateDisp_ = (elecMax_.ok && elecMax_.viaActor) ? elecMax_.coreDisp : 0;
    if (elecMax_.ok && elecMax_.viaActor && rpm_.ok) elecMax_.coreDisp = rpm_.coreDisp;
    if (playerVehicle_.ok) {
        Log("meters: the game's memory: the game keeps the local player's vehicle at 0x%X of its manager object (GetPlayerVehicle)",
            static_cast<unsigned>(playerVehicle_.disp));
    } else {
        Log("meters: the game's memory: GetPlayerVehicle was not recognised; the player's car is picked by the IsPlayer test");
    }    for (int n = 0; n < kNameCount; ++n) thunks_[n] = found.thunks[n];
    Log("meters: the game's memory: kind-of-car getters: GetTopGear %s, GetMaxSpeed %s, GetEstimatedTopSpeed %s, GetCarClass %s, "
        "electric motor speed %s, electric motor limit %s",
        topGear_.ok ? "decoded" : "not decoded", maxSpeed_.ok ? "decoded" : "not decoded",
        estTopSpeed_.ok ? "decoded" : "not decoded", carClass_Field_.ok ? "decoded" : "not decoded",
        elecRpm_.ok ? "decoded" : "not decoded", elecMax_.ok ? "decoded" : "not decoded");

    if (rpm_.ok) {
        Log("meters: the game's memory: engine speed is at 0x%X in the car's state (pointer at 0x%X in the car object), times %.4f for rpm",
            static_cast<unsigned>(rpm_.fieldDisp), static_cast<unsigned>(rpm_.coreDisp), static_cast<double>(rpm_.scale));
    } else {
        Log("meters: the game's memory: the engine speed getter was not recognised in this build");
    }
    if (limit_.ok) {
        Log("meters: the game's memory: the rev limit is at 0x%X in the car's state, times %.4f for rpm",
            static_cast<unsigned>(limit_.fieldDisp), static_cast<double>(limit_.scale));
    } else {
        Log("meters: the game's memory: the rev limit getter was not recognised, so the rev limit you typed (rev_limit) is used");
    }
    if (speed_.ok) {
        Log("meters: the game's memory: speed is at 0x%X in the car's state, times %.4f for km/h", static_cast<unsigned>(speed_.fieldDisp),
            static_cast<double>(speed_.scale));
    } else {
        Log("meters: the game's memory: the speed getter was not recognised in this build");
    }
    if (gear_.ok) {
        Log("meters: the game's memory: the gear is at 0x%X in the car's state", static_cast<unsigned>(gear_.fieldDisp));
    } else {
        Log("meters: the game's memory: the gear getter was not recognised in this build, so no gear is shown");
    }
    if (player_.ok) {
        Log("meters: the game's memory: the player's car is told apart by the game's own IsPlayer test");
    } else {
        Log("meters: the game's memory: the game's IsPlayer test was not recognised, so the first running car is taken as yours");
    }
    return rpm_.ok || speed_.ok;
}

bool CarFinder::FindCarClass() {
    ClassScan scan = {};
    scan.ue = &ue_;
    scan.thunks = thunks_;
    scan.functionClass = ue_.FindObject("Function", "Class");
    if (scan.functionClass == 0) {
        Log("meters: the game's memory: the class of functions was not found in the object table");
        return false;
    }
    ue_.ForEachObject(&FunctionVisit, &scan);
    if (scan.hitCount == 0) {
        Log("meters: the game's memory: none of the car's functions is in the object table yet (the game may still be starting)");
        return false;
    }
    // The class that owns the most of them, confirmed ones counting double.
    uintptr_t best = 0;
    int bestScore = 0;
    bool bestConfirmed = false;
    for (int i = 0; i < scan.hitCount; ++i) {
        const uintptr_t outer = scan.hits[i].outer;
        if (outer == 0) continue;
        int score = 0;
        bool confirmed = false;
        for (int j = 0; j < scan.hitCount; ++j) {
            if (scan.hits[j].outer == outer) {
                score += scan.hits[j].confirmed ? 2 : 1;
                confirmed = confirmed || scan.hits[j].confirmed;
            }
        }
        if (score > bestScore) {
            best = outer;
            bestScore = score;
            bestConfirmed = confirmed;
        }
    }
    if (best == 0) {
        Log("meters: the game's memory: %d function(s) with the car's names were found, but none of them has a readable outer class", scan.hitCount);
        ue_.LogObjectBytes("a car function", scan.hits[0].object, 0x60);
        return false;
    }
    char name[96] = "?";
    ue_.ObjectName(best, name, sizeof(name));
    carClass_ = best;
    classMemo_.clear();
    Log("meters: the game's memory: the car's class is \"%s\" (%s)", name, bestConfirmed ? "its functions point at the code found" : "matched by name only");
    return true;
}

bool CarFinder::Discover() {
    carClass_ = 0;
    car_ = 0;
    ImageInfo image;
    if (!MainImage(&image)) {
        Log("meters: the game's memory: the game's own sections could not be read");
        return false;
    }
    Range writable[ImageInfo::kMaxSections];
    int count = 0;
    for (int i = 0; i < image.count; ++i) {
        if (image.sections[i].writable) writable[count++] = image.sections[i].range;
    }
    if (!ue_.Find(writable, count)) return false;
    if (!FindGetters(image)) return false;
    if (!FindCarClass()) return false;
    FindManagerClass();
    FindFinishClass();
    return true;
}

bool CarFinder::CarState(uintptr_t car, uintptr_t* core) const {
    const int32_t disp = rpm_.ok ? rpm_.coreDisp : speed_.coreDisp;
    uint64_t pointer = 0;
    if (!ReadMemory(car + disp, &pointer, 8) || !LooksLikePointer(pointer)) return false;
    uint32_t probe = 0;
    const int32_t field = rpm_.ok ? rpm_.fieldDisp : speed_.fieldDisp;
    if (!ReadMemory(static_cast<uintptr_t>(pointer) + field, &probe, 4)) return false;
    *core = static_cast<uintptr_t>(pointer);
    return true;
}

namespace {

bool CarVisit(void* context, uintptr_t object, uint32_t) {
    CarScan* scan = static_cast<CarScan*>(context);
    if (scan->count >= kMaxCandidates) return false;
    const uintptr_t cls = scan->ue->ClassOf(object);
    if (cls == 0 || !scan->isCar(scan->finder, cls)) return true;
    ++scan->seen;
    Candidate& c = scan->list[scan->count];
    c.object = object;
    c.player = false;
    c.rpm = 0.0f;
    ++scan->count;
    return true;
}

}  // namespace

namespace {

// The function objects named GetPlayerVehicle whose code pointer is the thunk that decoded: their outer is the manager's class.
struct ManagerClassScan {
    const UeReader* ue;
    uintptr_t functionClass;
    uintptr_t thunk;
    uintptr_t outer;
    const char* name;
};

bool ManagerClassVisit(void* context, uintptr_t object, uint32_t) {
    ManagerClassScan* scan = static_cast<ManagerClassScan*>(context);
    if (scan->ue->ClassOf(object) != scan->functionClass) return true;
    char name[64];
    if (!scan->ue->ObjectName(object, name, sizeof(name)) || std::strcmp(name, scan->name) != 0) return true;
    uint8_t body[0xF0];
    if (!ReadMemory(object + 0x30, body, sizeof(body))) return true;
    for (size_t i = 0; i + 8 <= sizeof(body); i += 8) {
        uint64_t v;
        std::memcpy(&v, body + i, 8);
        if (v == scan->thunk) {
            scan->outer = scan->ue->OuterOf(object);
            return false;
        }
    }
    return true;
}

struct ManagerScan {
    const UeReader* ue;
    uintptr_t managerClass;
    uintptr_t found[8];
    int count;
};

bool ManagerVisit(void* context, uintptr_t object, uint32_t) {
    ManagerScan* scan = static_cast<ManagerScan*>(context);
    if (scan->count >= 8) return false;
    const uintptr_t cls = scan->ue->ClassOf(object);
    if (cls == 0 || (cls != scan->managerClass && !scan->ue->IsSubclass(cls, scan->managerClass))) return true;
    char name[64];
    if (scan->ue->ObjectName(object, name, sizeof(name)) && std::strncmp(name, "Default__", 9) == 0) return true;   // the class's default object
    scan->found[scan->count++] = object;
    return true;
}

}  // namespace

// The class whose native function GetPlayerVehicle was decoded (the game's own holder of the local player's vehicle).
bool CarFinder::FindManagerClass() {
    managerClass_ = 0;
    if (!playerVehicle_.ok || thunks_[kPlayerVehicle] == 0) return false;
    ManagerClassScan scan = {};
    scan.ue = &ue_;
    scan.functionClass = ue_.FindObject("Function", "Class");
    scan.thunk = thunks_[kPlayerVehicle];
    scan.name = "GetPlayerVehicle";
    if (scan.functionClass == 0) return false;
    ue_.ForEachObject(&ManagerClassVisit, &scan);
    if (scan.outer == 0) {
        Log("meters: the game's memory: no function object of GetPlayerVehicle points at the code found, so the IsPlayer test is used");
        return false;
    }
    managerClass_ = scan.outer;
    char name[96] = "?";
    ue_.ObjectName(managerClass_, name, sizeof(name));
    Log("meters: the game's memory: GetPlayerVehicle belongs to the class \"%s\"", name);
    return true;
}

// Does the memory at `core` read like a car's state (a plausible rpm, speed and rev limit)?
bool CarFinder::PlausibleState(uintptr_t core) const {
    if (!rpm_.ok || !speed_.ok) return false;
    float rawRpm = 0.0f, rawSpeed = 0.0f;
    if (!ReadMemory(core + rpm_.fieldDisp, &rawRpm, 4) || !ReadMemory(core + speed_.fieldDisp, &rawSpeed, 4)) return false;
    const float rpm = rawRpm * rpm_.scale, kph = rawSpeed * speed_.scale;
    if (!(rpm > -100.0f && rpm < 40000.0f && kph > -1500.0f && kph < 1500.0f)) return false;
    if (limit_.ok) {
        float rawLimit = 0.0f;
        if (!ReadMemory(core + limit_.fieldDisp, &rawLimit, 4)) return false;
        const float limit = rawLimit * limit_.scale;
        if (!(limit >= 500.0f && limit <= 40000.0f)) return false;
    }
    return true;
}

namespace {

struct FinishScan {
    const UeReader* ue;
    uintptr_t cls;
    int32_t stateDisp;     // where an object of the class would keep the car's state pointer (0 = not known)
    uintptr_t core;
    uintptr_t found[8];
    int count;
    uintptr_t owner;       // the instance whose state pointer is the car's
};

bool FinishVisit(void* context, uintptr_t object, uint32_t) {
    FinishScan* scan = static_cast<FinishScan*>(context);
    const uintptr_t cls = scan->ue->ClassOf(object);
    if (cls == 0 || (cls != scan->cls && !scan->ue->IsSubclass(cls, scan->cls))) return true;
    char name[64];
    if (scan->ue->ObjectName(object, name, sizeof(name)) && std::strncmp(name, "Default__", 9) == 0) return true;
    if (scan->stateDisp > 0) {
        uint64_t pointer = 0;
        if (ReadMemory(object + scan->stateDisp, &pointer, 8) && pointer == scan->core) {
            scan->owner = object;
            return false;
        }
    }
    if (scan->count < 8) scan->found[scan->count++] = object;
    return true;
}

}  // namespace

// Which object carries the game's "race finished" flag for this car: the class that owns GetIsFinished, and of its objects the one that
// points at this car's state, or the only one there is. 0 = not known (the flag is then not used).
void CarFinder::FindFinishClass() {
    finishClass_ = 0;
    if (!finished_.ok || thunks_[kFinished] == 0) return;
    ManagerClassScan owner = {};
    owner.ue = &ue_;
    owner.functionClass = ue_.FindObject("Function", "Class");
    owner.thunk = thunks_[kFinished];
    owner.name = "GetIsFinished";
    if (owner.functionClass == 0) return;
    ue_.ForEachObject(&ManagerClassVisit, &owner);
    if (owner.outer == 0) {
        Log("meters: the game's memory: no function object of GetIsFinished points at the code found, so a finished race is not noticed");
        return;
    }
    finishClass_ = owner.outer;
    char name[96] = "?";
    ue_.ObjectName(finishClass_, name, sizeof(name));
    Log("meters: the game's memory: GetIsFinished belongs to the class \"%s\" (the car's vehicle component)", name);
}

void CarFinder::FindFinishObject(uintptr_t core) {
    finishObject_ = 0;
    if (!finished_.ok || thunks_[kFinished] == 0) return;
    if (finishClass_ == 0) FindFinishClass();
    if (finishClass_ == 0) return;
    FinishScan scan = {};
    scan.ue = &ue_;
    scan.cls = finishClass_;
    scan.stateDisp = actorStateDisp_;
    scan.core = core;
    ue_.ForEachObject(&FinishVisit, &scan);
    char className[96] = "?";
    ue_.ObjectName(finishClass_, className, sizeof(className));
    if (scan.owner != 0) {
        finishObject_ = scan.owner;
        Log("meters: the race-finished flag (GetIsFinished, class \"%s\") is read from the object that points at this car's state", className);
    } else if (scan.count == 1) {
        finishObject_ = scan.found[0];
        Log("meters: the race-finished flag (GetIsFinished, class \"%s\") is read from its only object", className);
    } else {
        Log("meters: the race-finished flag (GetIsFinished, class \"%s\") has %d objects and none points at this car's state, so it is not used", className, scan.count);
    }
}

bool CarFinder::RaceFinished(bool* finished) const {
    if (finishObject_ == 0 || !finished_.ok) return false;
    uint8_t value = 0;
    if (!ue_.StillAlive(finishObject_) || !ReadMemory(finishObject_ + finished_.disp, &value, 1)) return false;
    *finished = value != 0;
    return true;
}

namespace {

// Objects whose class is, or derives from, `base` (a memo of the classes already asked about keeps the sweep short).
struct DerivedScan {
    const UeReader* ue;
    uintptr_t base;
    std::unordered_map<uintptr_t, char>* memo;
    uintptr_t found[8];
    int count;
};

bool DerivedVisit(void* context, uintptr_t object, uint32_t) {
    DerivedScan* scan = static_cast<DerivedScan*>(context);
    if (scan->count >= 8) return false;
    const uintptr_t cls = scan->ue->ClassOf(object);
    if (cls == 0) return true;
    auto it = scan->memo->find(cls);
    char is = 0;
    if (it == scan->memo->end()) {
        is = scan->ue->IsSubclass(cls, scan->base) ? 1 : 0;
        (*scan->memo)[cls] = is;
    } else {
        is = it->second;
    }
    if (!is) return true;
    char name[64];
    if (scan->ue->ObjectName(object, name, sizeof(name)) && std::strncmp(name, "Default__", 9) == 0) return true;
    scan->found[scan->count++] = object;
    return true;
}

// The first pointer in the first bytes of `object` to an object of the pawn class: the pawn a controller possesses.
bool HeldPawn(const UeReader& ue, uintptr_t controller, uintptr_t pawnClass, uintptr_t* pawn, int32_t* offset) {
    static uint8_t body[0x800];
    size_t size = sizeof(body);
    while (size >= 0x100 && !ReadMemory(controller, body, size)) size /= 2;
    if (size < 0x100) return false;
    for (size_t at = 0x30; at + 8 <= size; at += 8) {
        uint64_t q;
        std::memcpy(&q, body + at, 8);
        if (!LooksLikePointer(q)) continue;
        const uintptr_t cls = ue.ClassOf(static_cast<uintptr_t>(q));
        if (cls != 0 && ue.IsSubclass(cls, pawnClass)) {
            *pawn = static_cast<uintptr_t>(q);
            *offset = static_cast<int32_t>(at);
            return true;
        }
    }
    return false;
}

}  // namespace

namespace {

struct RacerScan {
    const UeReader* ue;
    uintptr_t componentClass;
    std::unordered_map<uintptr_t, char>* memo;
    uintptr_t found[24];
    int count;
};

bool RacerVisit(void* context, uintptr_t object, uint32_t) {
    RacerScan* scan = static_cast<RacerScan*>(context);
    if (scan->count >= 24) return false;
    const uintptr_t cls = scan->ue->ClassOf(object);
    if (cls == 0) return true;
    auto it = scan->memo->find(cls);
    char is = 0;
    if (it == scan->memo->end()) {
        is = scan->ue->IsSubclass(cls, scan->componentClass) ? 1 : 0;
        (*scan->memo)[cls] = is;
    } else {
        is = it->second;
    }
    if (!is) return true;
    char name[64];
    if (scan->ue->ObjectName(object, name, sizeof(name)) && std::strncmp(name, "Default__", 9) == 0) return true;
    scan->found[scan->count++] = object;
    return true;
}

}  // namespace

// Every vehicle component that leads to a car state: the cars on the track (also the garage's showcase car, and the recorded rival of a
// time attack). -1 = they cannot be listed (the class or the state's place is not known).
int CarFinder::CollectRacers(uintptr_t* out, int max) const {
    if (finishClass_ == 0 || actorStateDisp_ == 0) return -1;
    std::unordered_map<uintptr_t, char> memo;
    RacerScan scan = {};
    scan.ue = &ue_;
    scan.componentClass = finishClass_;
    scan.memo = &memo;
    ue_.ForEachObject(&RacerVisit, &scan);
    int n = 0;
    for (int i = 0; i < scan.count && n < max; ++i) {
        uint64_t pointer = 0;
        if (ReadMemory(scan.found[i] + actorStateDisp_, &pointer, 8) && LooksLikePointer(pointer) && PlausibleState(static_cast<uintptr_t>(pointer))) {
            out[n++] = scan.found[i];
        }
    }
    return n;
}

// How a pointer found elsewhere (the game's race-progress object holds one; the camera looks at one) relates to the cars' components: it
// is the component, the component holds it (its owner), or it holds the component. Returns the one car it relates to, -1 for none, -2
// for several (then `how` says which, by bits: 1 equal, 2 the component holds it, 4 it holds the component; `offset` the place found).
int CarFinder::RelateToRacers(uintptr_t pointer, const uintptr_t* racers, int n, int* how, int* offset) const {
    static uint8_t held[0x1000];
    static uint8_t body[0x400];
    size_t heldSize = sizeof(held);
    while (heldSize >= 0x100 && !ReadMemory(pointer, held, heldSize)) heldSize /= 2;
    if (heldSize < 0x100) heldSize = 0;
    int matches = 0, which = -1, exact = 0, exactAt = -1;
    for (int i = 0; i < n; ++i) {
        int bits = 0;
        offset[i] = 0;
        if (racers[i] == pointer) bits |= 1;
        if (ReadMemory(racers[i], body, sizeof(body))) {
            for (size_t at = 0x28; at + 8 <= sizeof(body); at += 8) {
                uint64_t q;
                std::memcpy(&q, body + at, 8);
                if (q == pointer) {
                    bits |= 2;
                    offset[i] = static_cast<int>(at);
                    break;
                }
            }
        }
        for (size_t at = 0x28; at + 8 <= heldSize; at += 8) {
            uint64_t q;
            std::memcpy(&q, held + at, 8);
            if (q == racers[i]) {
                bits |= 4;
                if (offset[i] == 0) offset[i] = static_cast<int>(at);
                break;
            }
        }
        how[i] = bits;
        if (bits != 0) {
            ++matches;
            which = i;
            if (bits & 1) {
                ++exact;
                exactAt = i;
            }
        }
    }
    if (matches == 1) return which;
    if (matches == 0) return -1;
    if (exact == 1) return exactAt;
    return -2;
}

// Choose the player's car among the vehicle components, never by guessing: the only car there is, or the one the game's own
// race-progress object holds. 1 = taken, 0 = this route is not available (no components can be listed, none exist), 2 = there are several
// cars and none can be told as the player's yet (the skin stays hidden: a wrong car is worse than none).
int CarFinder::FindByRacers() {
    uintptr_t racers[24];
    const int n = CollectRacers(racers, 24);
    if (n <= 0) return 0;
    racerManager_ = 0;
    racerPointer_ = 0;
    int chosen = -1;
    const char* why = "";
    bool managerHoldsSomething = false;
    if (managerClass_ != 0 && playerVehicle_.ok) {
        ManagerScan scan = {};
        scan.ue = &ue_;
        scan.managerClass = managerClass_;
        ue_.ForEachObject(&ManagerVisit, &scan);
        for (int i = 0; i < scan.count && chosen < 0; ++i) {
            uint64_t vehicle = 0;
            if (!ReadMemory(scan.found[i] + playerVehicle_.disp, &vehicle, 8) || vehicle == 0 || !LooksLikePointer(vehicle)) continue;
            managerHoldsSomething = true;
            int how[24], offset[24];
            const int r = RelateToRacers(static_cast<uintptr_t>(vehicle), racers, n, how, offset);
            if (r >= 0) {
                chosen = r;
                racerManager_ = scan.found[i];
                racerPointer_ = static_cast<uintptr_t>(vehicle);
                why = how[r] & 1 ? "the vehicle the game's race-progress object holds" :
                      (how[r] & 2 ? "the car of the vehicle the game's race-progress object holds" : "the car owned by the vehicle the game's race-progress object holds");
            }
        }
    }
    // A lone car is the player's only when the game's own record does not name some other vehicle (a race loading brings its cars one by one).
    if (chosen < 0 && n == 1 && !managerHoldsSomething) {
        chosen = 0;
        why = "the only car with a state in the game";
    }
    if (chosen < 0) {
        if (!loggedAmbiguous_) {
            loggedAmbiguous_ = true;
            Log("meters: %d cars are on the track and none can be told as yours yet; the skin stays hidden until one can", n);
        }
        return 2;
    }
    loggedAmbiguous_ = false;
    uint64_t statePointer = 0;
    if (!ReadMemory(racers[chosen] + actorStateDisp_, &statePointer, 8)) return 2;
    car_ = racers[chosen];
    vehicleKind_ = 1;
    racerRoute_ = racerManager_ != 0 ? 2 : 1;
    candidates_ = n;
    identifiedPlayer_ = racerManager_ != 0;
    Log("meters: the player's car is %s (%d car%s on the track)", why, n, n == 1 ? "" : "s");
    ReadClassText(static_cast<uintptr_t>(statePointer));
    LogStateDump(static_cast<uintptr_t>(statePointer));
    FindFinishObject(static_cast<uintptr_t>(statePointer));
    lastAliveCheckMs_ = NowMs();
    lastRacerCheckMs_ = lastAliveCheckMs_;
    badSamples_ = 0;
    return 1;
}

// What the camera looks at (the standard "view target"): the local PlayerController's camera manager holds pointers to actors.
void CarFinder::LogViewTarget(const uintptr_t* racers, int n) {
    const uintptr_t controllerClass = ue_.FindObject("PlayerController", "Class");
    const uintptr_t cameraClass = ue_.FindObject("PlayerCameraManager", "Class");
    const uintptr_t actorClass = ue_.FindObject("Actor", "Class");
    if (controllerClass == 0 || cameraClass == 0 || actorClass == 0) {
        Log("meters: view target: the classes PlayerController, PlayerCameraManager or Actor were not found");
        return;
    }
    std::unordered_map<uintptr_t, char> memo;
    DerivedScan scan = {};
    scan.ue = &ue_;
    scan.base = controllerClass;
    scan.memo = &memo;
    ue_.ForEachObject(&DerivedVisit, &scan);
    for (int c = 0; c < scan.count && c < 2; ++c) {
        uintptr_t camera = 0;
        int32_t cameraOffset = 0;
        if (!HeldPawn(ue_, scan.found[c], cameraClass, &camera, &cameraOffset)) {
            Log("meters: view target: controller %d holds no camera manager", c + 1);
            continue;
        }
        static uint8_t body[0x1800];
        size_t size = sizeof(body);
        while (size >= 0x200 && !ReadMemory(camera, body, size)) size /= 2;
        if (size < 0x200) continue;
        int listed = 0;
        for (size_t at = 0x30; at + 8 <= size && listed < 10; at += 8) {
            uint64_t q;
            std::memcpy(&q, body + at, 8);
            if (!LooksLikePointer(q)) continue;
            const uintptr_t cls = ue_.ClassOf(static_cast<uintptr_t>(q));
            if (cls == 0 || !ue_.IsSubclass(cls, actorClass)) continue;
            ++listed;
            char name[96] = "?", className[96] = "?";
            ue_.ObjectName(static_cast<uintptr_t>(q), name, sizeof(name));
            ue_.ObjectName(cls, className, sizeof(className));
            int how[24], offset[24];
            const int r = n > 0 ? RelateToRacers(static_cast<uintptr_t>(q), racers, n, how, offset) : -1;
            Log("meters: view target: the camera manager (controller %d, at +0x%X) holds at +0x%X the actor \"%s\" of class \"%s\"%s", c + 1,
                static_cast<unsigned>(cameraOffset), static_cast<unsigned>(at), name, className,
                r >= 0 ? " <- it relates to one of the cars (see which in the racer lines)" : "");
            if (r >= 0) Log("meters: view target:   relates to racer %d (bits %d: 1 equal, 2 the car holds it at +0x%X, 4 it holds the car)", r + 1, how[r], static_cast<unsigned>(offset[r]));
        }
    }
}

// For the next round: every car's state, what the game's race-progress object holds and how that relates to the cars, and what the camera
// looks at. Written at the first reading and 15 s into a race (a few lines each).
void CarFinder::LogRacers() {
    static int reports = 0;
    if (reports >= 12) return;
    uintptr_t racers[24];
    const int n = CollectRacers(racers, 24);
    if (n <= 0) return;
    ++reports;
    for (int i = 0; i < n; ++i) {
        uint64_t pointer = 0;
        ReadMemory(racers[i] + actorStateDisp_, &pointer, 8);
        const uintptr_t core = static_cast<uintptr_t>(pointer);
        float rpm = 0.0f, kph = 0.0f, limit = 0.0f;
        int32_t gear = -1, top = -1;
        float raw = 0.0f;
        if (rpm_.ok && ReadMemory(core + rpm_.fieldDisp, &raw, 4)) rpm = raw * rpm_.scale;
        if (speed_.ok && ReadMemory(core + speed_.fieldDisp, &raw, 4)) kph = raw * speed_.scale;
        if (limit_.ok && ReadMemory(core + limit_.fieldDisp, &raw, 4)) limit = raw * limit_.scale;
        if (gear_.ok) ReadMemory(core + gear_.fieldDisp, &gear, 4);
        if (topGear_.ok) ReadMemory(core + topGear_.fieldDisp, &top, 4);
        uint8_t finished = 0;
        if (finished_.ok) ReadMemory(racers[i] + finished_.disp, &finished, 1);
        Log("meters: racer %d: component %llx, %.0f km/h, %.0f rpm, limit %.0f, gear %d of %d, finished %d%s", i + 1,
            static_cast<unsigned long long>(racers[i]), static_cast<double>(kph), static_cast<double>(rpm), static_cast<double>(limit),
            static_cast<int>(gear), static_cast<int>(top), static_cast<int>(finished), racers[i] == car_ ? "  <- the car read" : "");
    }
    if (managerClass_ != 0 && playerVehicle_.ok) {
        ManagerScan scan = {};
        scan.ue = &ue_;
        scan.managerClass = managerClass_;
        ue_.ForEachObject(&ManagerVisit, &scan);
        for (int m = 0; m < scan.count; ++m) {
            uint64_t vehicle = 0;
            if (!ReadMemory(scan.found[m] + playerVehicle_.disp, &vehicle, 8) || vehicle == 0) {
                Log("meters: race-progress object %d holds no vehicle", m + 1);
                continue;
            }
            char name[96] = "?", className[96] = "?";
            ue_.ObjectName(static_cast<uintptr_t>(vehicle), name, sizeof(name));
            ue_.ObjectName(ue_.ClassOf(static_cast<uintptr_t>(vehicle)), className, sizeof(className));
            int how[24], offset[24];
            const int r = RelateToRacers(static_cast<uintptr_t>(vehicle), racers, n, how, offset);
            if (r >= 0) {
                Log("meters: race-progress object %d holds \"%s\" of class \"%s\": it relates to racer %d (bits %d: 1 equal, 2 the car holds it, 4 it holds the car; at +0x%X)", m + 1, name,
                    className, r + 1, how[r], static_cast<unsigned>(offset[r]));
            } else {
                Log("meters: race-progress object %d holds \"%s\" of class \"%s\": %s", m + 1, name, className, r == -2 ? "it relates to several cars" : "it relates to none of the cars");
            }
        }
    }
    LogViewTarget(racers, n);
}

bool CarFinder::StateOf(uintptr_t vehicle, uintptr_t* core) const {
    const int32_t disp = (vehicleKind_ == 1) ? actorStateDisp_ : (rpm_.ok ? rpm_.coreDisp : speed_.coreDisp);
    uint64_t pointer = 0;
    if (!ReadMemory(vehicle + disp, &pointer, 8) || !LooksLikePointer(pointer)) return false;
    *core = static_cast<uintptr_t>(pointer);
    return true;
}

bool CarFinder::FindCar() {
    car_ = 0;
    candidates_ = 0;
    identifiedPlayer_ = false;
    vehicleKind_ = 0;
    if (carClass_ == 0) return false;

    // First among the vehicle components themselves: the only car there is, or the one the game's race-progress object holds. With several
    // cars and none told, nothing is read at all (the IsPlayer test below names every car, and a wrong car is worse than none).
    racerRoute_ = 0;
    const int byRacers = FindByRacers();
    if (byRacers == 1) return true;
    if (byRacers == 2) return false;
    // No vehicle component can be listed (the class or the state's place is not known): the IsPlayer test below, a guess that is only
    // safe when there is one car.
    struct Local {
        static bool IsCar(CarFinder* f, uintptr_t cls) { return f->IsCarClass(cls); }
    };
    CarScan scan = {};
    scan.finder = this;
    scan.ue = &ue_;
    scan.isCar = &Local::IsCar;
    ue_.ForEachObject(&CarVisit, &scan);

    // Keep the objects with a car state behind them (the class's default object has none).
    Candidate usable[kMaxCandidates];
    int usableCount = 0;
    for (int i = 0; i < scan.count; ++i) {
        uintptr_t core = 0;
        if (!CarState(scan.list[i].object, &core)) continue;
        Candidate c = scan.list[i];
        if (rpm_.ok) {
            float raw = 0.0f;
            ReadMemory(core + rpm_.fieldDisp, &raw, 4);
            c.rpm = raw * rpm_.scale;
        }
        if (player_.ok) {
            uint64_t p1 = 0, p2 = 0, p3 = 0;
            int32_t v = 1;
            c.player = ReadMemory(c.object + player_.d0, &p1, 8) && LooksLikePointer(p1) &&
                       ReadMemory(static_cast<uintptr_t>(p1) + player_.d1, &p2, 8) && LooksLikePointer(p2) &&
                       ReadMemory(static_cast<uintptr_t>(p2) + player_.d2, &p3, 8) && LooksLikePointer(p3) &&
                       ReadMemory(static_cast<uintptr_t>(p3) + player_.d3, &v, 4) && v == 0;
        }
        usable[usableCount++] = c;
    }
    candidates_ = usableCount;
    if (usableCount == 0) return false;

    int pick = -1;
    if (player_.ok) {
        for (int i = 0; i < usableCount; ++i) {
            if (usable[i].player && (pick < 0 || usable[i].rpm > usable[pick].rpm)) pick = i;
        }
        identifiedPlayer_ = pick >= 0;
    }
    if (pick < 0) {
        // Could not tell: the one whose engine is running (highest rpm), the first on a tie.
        pick = 0;
        for (int i = 1; i < usableCount; ++i) {
            if (usable[i].rpm > usable[pick].rpm) pick = i;
        }
    }
    car_ = usable[pick].object;
    uintptr_t pickedCore = 0;
    if (CarState(car_, &pickedCore)) {
        ReadClassText(pickedCore);
        LogStateDump(pickedCore);
        FindFinishObject(pickedCore);
    }
    // What the first real run needs to see: every car with a state, by name, and which one was taken.
    for (int i = 0; i < usableCount && i < 8; ++i) {
        char objectName[96] = "?", className[96] = "?";
        ue_.ObjectName(usable[i].object, objectName, sizeof(objectName));
        ue_.ObjectName(ue_.ClassOf(usable[i].object), className, sizeof(className));
        Log("meters: car %d: \"%s\" of class \"%s\", %s, engine %.0f rpm%s", i + 1, objectName, className,
            player_.ok ? (usable[i].player ? "the game says it is the player's" : "the game says it is not the player's") : "player test not available",
            static_cast<double>(usable[i].rpm), i == pick ? "  <- read" : "");
    }
    lastAliveCheckMs_ = NowMs();
    badSamples_ = 0;
    return true;
}

namespace {

// The game's GetCarClass copies a string from offset 0x1278 of an object (read from its code, build 43bf8d49b58): that object is
// the one whose pointer at 0xC0 is the car's physics state, the same one the other getters reach through the car object's 0x38.
struct ActorScan {
    uintptr_t core;
    uintptr_t found;
};

bool ActorVisit(void* context, uintptr_t object, uint32_t) {
    ActorScan* scan = static_cast<ActorScan*>(context);
    uint64_t pointer = 0;
    if (ReadMemory(object + 0xC0, &pointer, 8) && pointer == scan->core) {
        scan->found = object;
        return false;
    }
    return true;
}

}  // namespace

void CarFinder::ReadClassText(uintptr_t core) {
    ActorScan scan = {core, 0};
    ue_.ForEachObject(&ActorVisit, &scan);
    if (scan.found == 0) {
        Log("meters: the car's class text (GetCarClass) could not be read: no object points at this car's state through 0xC0");
        return;
    }
    uint64_t pointer = 0;
    int32_t count = 0;
    char text[48] = "";
    if (ReadMemory(scan.found + 0x1278, &pointer, 8) && ReadMemory(scan.found + 0x1280, &count, 4) && LooksLikePointer(pointer) &&
        count > 0 && count <= 40) {
        uint16_t wide[40] = {};
        if (ReadMemory(static_cast<uintptr_t>(pointer), wide, static_cast<size_t>(count) * 2)) {
            int n = 0;
            for (int i = 0; i < count && n < 46; ++i) {
                if (wide[i] == 0) break;
                text[n++] = (wide[i] >= 0x20 && wide[i] < 0x7F) ? static_cast<char>(wide[i]) : '?';
            }
            text[n] = 0;
        }
    }
    char objectName[96] = "?", className[96] = "?";
    ue_.ObjectName(scan.found, objectName, sizeof(objectName));
    ue_.ObjectName(ue_.ClassOf(scan.found), className, sizeof(className));
    Log("meters: this car's class text (GetCarClass): \"%s\" (from object \"%s\" of class \"%s\")", text, objectName, className);
}

// For the next round of learning what kind of car it is (a variable gearbox): the car state's words around the gear, as bytes.
void CarFinder::LogStateDump(uintptr_t core) const {
    static int dumps = 0;
    if (dumps >= 10) return;
    constexpr uintptr_t kFrom = 0xF3C0;
    constexpr size_t kSize = 0x600;
    static uint8_t bytes[kSize];
    if (!ReadMemory(core + kFrom, bytes, kSize)) return;
    ++dumps;
    for (size_t line = 0; line < kSize; line += 64) {
        char hex[2 * 64 + 1];
        for (size_t i = 0; i < 64; ++i) std::snprintf(hex + 2 * i, 3, "%02X", bytes[line + i]);
        Log("meters: state dump %d +%04X: %s", dumps, static_cast<unsigned>(kFrom + line), hex);
    }
}

bool CarFinder::Sample(CarSample* out) {
    if (car_ == 0) return false;
    const uint64_t now = NowMs();
    if (now - lastAliveCheckMs_ >= 250) {
        lastAliveCheckMs_ = now;
        if (racerRoute_ != 0) {
            // The game's race-progress object still holds the same vehicle; a lone car stays the lone one (a race loading brings others).
            uint64_t held = 0;
            bool lost = !ue_.StillAlive(car_);
            if (!lost && racerRoute_ == 2) {
                lost = !ue_.StillAlive(racerManager_) || !ReadMemory(racerManager_ + playerVehicle_.disp, &held, 8) || held != racerPointer_;
            }
            if (!lost && racerRoute_ == 1 && now - lastRacerCheckMs_ >= 2000) {
                lastRacerCheckMs_ = now;
                uintptr_t others[24];
                lost = CollectRacers(others, 24) != 1;
            }
            if (lost) {
                car_ = 0;
                return false;
            }
        } else if (!ue_.StillAlive(car_) || !IsCarClass(ue_.ClassOf(car_))) {
            car_ = 0;
            return false;
        }
    }
    CarSample s;
    bool good = false;
    uintptr_t core = 0;
    if (!StateOf(car_, &core)) {
        if (++badSamples_ >= 60) car_ = 0;
        return false;
    }
    auto readFloat = [&](const FloatField& f, float* value) {
        float raw = 0.0f;
        if (!f.ok || !ReadMemory(core + f.fieldDisp, &raw, 4)) return false;
        *value = raw * f.scale;
        return true;
    };
    auto readInt = [&](const IntField& f, int32_t* value) {
        return f.ok && ReadMemory(core + f.fieldDisp, value, 4);
    };
    float number = 0.0f;
    if (readFloat(rpm_, &number) && number > -100.0f && number < 40000.0f) {
        s.hasRpm = true;
        s.rpm = number < 0.0f ? 0.0f : number;
        good = true;
    }
    if (readFloat(limit_, &number) && number >= 500.0f && number <= 40000.0f) {
        s.hasRevLimit = true;
        s.revLimitRpm = number;
    }
    if (readFloat(speed_, &number) && number > -1500.0f && number < 1500.0f) {
        s.hasSpeed = true;
        s.speedKph = number;
        good = true;
    }
    int32_t whole = 0;
    if (readInt(gear_, &whole)) {
        s.hasGear = true;
        s.rawGear = whole;
    }
    if (readInt(topGear_, &whole)) s.topGear = whole;
    if (readInt(carClass_Field_, &whole)) s.carClassValue = whole;
    if (readFloat(maxSpeed_, &number)) s.maxSpeed = number;
    if (readFloat(estTopSpeed_, &number)) s.estTopSpeed = number;
    // An electric car's motor has its own speed and limit; some cars leave the engine's at 0 (the owner's run, 2026-11-29).
    if (readFloat(elecRpm_, &number)) s.elecRpm = number;
    if (readFloat(elecMax_, &number)) s.elecMax = number;
    bool finished = false;
    if (RaceFinished(&finished)) {
        s.hasFinished = true;
        s.finished = finished;
    }
    if (!good) {
        if (++badSamples_ >= 60) car_ = 0;   // half a second of nothing readable: look for the car again
        return false;
    }
    badSamples_ = 0;
    *out = s;
    return true;
}

Reading ReadingFromSample(const CarSample& sample, unsigned typedRevLimit, uint64_t nowMs) {
    Reading r;
    r.tickMs = nowMs;
    if (sample.hasSpeed) {
        r.speedKph = std::fabs(sample.speedKph);
        r.valid |= kHasSpeed;
    }
    float rpm = sample.rpm;
    float limit = sample.hasRevLimit ? sample.revLimitRpm : static_cast<float>(typedRevLimit);
    bool carriesLimit = sample.hasRevLimit;
    // The engine reads 0 while a moving electric car's motor turns: take the motor's speed and limit instead.
    const bool movingOnMotor = sample.hasRpm && sample.rpm < 50.0f && sample.hasSpeed && std::fabs(sample.speedKph) >= 5.0f &&
                               sample.elecRpm > 50.0f && sample.elecMax >= 500.0f && sample.elecMax <= 40000.0f;
    if (movingOnMotor) {
        rpm = sample.elecRpm;
        limit = sample.elecMax;
        carriesLimit = true;
    }
    if (sample.hasRpm && limit > 0.0f) {
        float fraction = rpm / limit;
        if (fraction > 1.25f) fraction = 1.25f;
        r.rpmFraction = fraction;
        r.valid |= kHasRpm;
        if (carriesLimit) {
            r.revLimitRpm = limit;
            r.valid |= kHasRevLimit;
        }
    }
    int32_t gear = 0;
    if (sample.hasGear && ToGear(sample.rawGear, &gear)) {
        // A car with a single forward gear (an electric car) shows D, as the game's own display does.
        if (gear >= 1 && sample.topGear == 1) gear = kGearDrive;
        r.gear = gear;
        r.valid |= kHasGear;
    }
    // The car's top speed, when the game's own number is a plausible one in km/h.
    const float candidates[2] = {sample.maxSpeed, sample.estTopSpeed};
    for (float v : candidates) {
        if (v >= 120.0f && v <= 700.0f) {
            r.topSpeedKph = v;
            r.valid |= kHasTopSpeed;
            break;
        }
    }
    return r;
}

// ---- the thread ----------------------------------------------------------------------------------------------------

namespace {

struct ThreadState {
    Channel* channel;
    unsigned typedRevLimit;
};

ThreadState g_state = {nullptr, 0};

DWORD WINAPI CarThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    static CarFinder* finder = new CarFinder();   // lives as long as the process
    Channel* channel = g_state.channel;
    uint64_t nextAttemptMs = 0;
    uint32_t discoverFailures = 0;
    bool loggedWaiting = false;
    bool loggedFirst = false;
    bool loggedIdle = false;
    bool finishArmed = false;
    bool lastFinished = false;
    int finishLines = 0;
    uint64_t racerLogAt = 0;
    DrivenFilter driven;
    int32_t lastRawGear = -99;
    int gearLines = 0;
    uint64_t lastLoss = 0;
    for (;;) {
        const uint64_t now = NowMs();
        if (!finder->Discovered()) {
            if (now >= nextAttemptMs) {
                if (!finder->Discover()) {
                    ++discoverFailures;
                    // The game builds its tables while it loads: try again, quietly, at a growing distance.
                    nextAttemptMs = now + (discoverFailures < 5 ? 3000 : 20000);
                    if (!loggedWaiting) {
                        loggedWaiting = true;
                        Log("meters: the game's memory could not be read yet; trying again every few seconds (the log above says what was missing)");
                    }
                } else {
                    Log("meters: the game's memory is readable; waiting for a car");
                }
            }
            Sleep(250);
            continue;
        }
        if (!finder->HasCar()) {
            if (now >= nextAttemptMs) {
                if (finder->FindCar()) {
                    loggedFirst = false;
                    driven.Reset();
                    finishArmed = false;
                    lastFinished = false;
                    Log("meters: found %s (%d car%s in memory)", finder->IdentifiedPlayer() ? "the player's car" : "a car, taken as the player's",
                        finder->Candidates(), finder->Candidates() == 1 ? "" : "s");
                } else {
                    nextAttemptMs = now + 2000;
                    channel->Clear();
                }
            }
            Sleep(100);
            continue;
        }
        CarSample sample;
        if (finder->Sample(&sample)) {
            // The game's own "race finished" flag: trusted only after it has been seen off while the car was moving (an object that
            // merely looks like the flag would otherwise hide the skin in the middle of a race), then it hides the skin until the next car.
            if (sample.hasFinished) {
                if (!sample.finished && sample.hasSpeed && std::fabs(sample.speedKph) >= 5.0f) finishArmed = true;
                if (sample.finished != lastFinished && finishLines < 20) {
                    ++finishLines;
                    Log("meters: the race-finished flag is now %d (%s)", sample.finished ? 1 : 0, finishArmed ? "trusted: it was seen off while driving" : "not trusted yet");
                }
                lastFinished = sample.finished;
            }
            const bool raceOver = finishArmed && sample.hasFinished && sample.finished;
            if (!driven.Update(CarLooksDriven(sample) && !raceOver, now)) {
                if (!loggedIdle) {
                    loggedIdle = true;
                    Log("meters: the car found is not being driven (neutral or a dead engine, and not moving: the garage or a screen after the race); the skin stays hidden until it is");
                }
                channel->Clear();
                Sleep(50);
                continue;
            }
            loggedIdle = false;
            // For learning what each kind of car reports (a car with one gear, a variable gearbox): the first changes of
            // the game's own gear number, with the car's forward gear count.
            if (sample.hasGear && sample.rawGear != lastRawGear) {
                lastRawGear = sample.rawGear;
                if (gearLines < 40) {
                    ++gearLines;
                    Log("meters: gear is now %d in the game's numbers (forward gears of this car: %d, class %d)", static_cast<int>(sample.rawGear),
                        static_cast<int>(sample.topGear), static_cast<int>(sample.carClassValue));
                }
            }
            const Reading reading = ReadingFromSample(sample, g_state.typedRevLimit, now);
            channel->Publish(reading);
            if (!loggedFirst) {
                loggedFirst = true;
                Log("meters: first reading from the game: %.0f km/h, %.0f rpm, rev limit %.0f rpm%s, gear %d (the game's own number)",
                    static_cast<double>(sample.speedKph), static_cast<double>(sample.rpm), static_cast<double>(sample.revLimitRpm),
                    sample.hasRevLimit ? "" : " (not read)", static_cast<int>(sample.rawGear));
                Log("meters: this car: forward gears %d, class %d, GetMaxSpeed %.1f, GetEstimatedTopSpeed %.1f (-1 = not read)",
                    static_cast<int>(sample.topGear), static_cast<int>(sample.carClassValue), static_cast<double>(sample.maxSpeed),
                    static_cast<double>(sample.estTopSpeed));
                // Who else is on the track right now, and again a while into the race (when the cars are moving).
                finder->LogRacers();
                racerLogAt = now + 15000;
            }
            if (racerLogAt != 0 && now >= racerLogAt) {
                racerLogAt = 0;
                finder->LogRacers();
            }
        } else if (!finder->HasCar()) {
            if (now - lastLoss > 5000) {
                Log("meters: the car is gone (the race ended or the game changed scene); looking again");
                lastLoss = now;
            }
            channel->Clear();
            nextAttemptMs = now + 500;
        }
        Sleep(8);
    }
}

}  // namespace

bool CarSourceStart(Channel* channel, unsigned typedRevLimit) {
    if (!channel) return false;
    g_state.channel = channel;
    g_state.typedRevLimit = typedRevLimit;
    HANDLE thread = CreateThread(nullptr, 0, &CarThread, nullptr, 0, nullptr);
    if (!thread) return false;
    CloseHandle(thread);
    return true;
}

}  // namespace gamemem
}  // namespace meters
