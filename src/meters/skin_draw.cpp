#include "skin_draw.h"

#include "demo_source.h"
#include "rpm_scale.h"
#include "../core/log.h"

#include <windows.h>

#include <d3d11.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

#include "imgui.h"

namespace meters {

namespace {

constexpr int kMaxPictures = kMaxElements * 2;   // an element names at most two pictures
constexpr float kMphPerKph = 0.621371f;
constexpr float kPi = 3.14159265358979f;

// ---- shared with the worker ---------------------------------------------------------------------------

std::atomic<LoadedSkin*> g_mailbox{nullptr};   // a skin waiting for the frame thread
MeterSettings g_settings;                      // written before the frame hook exists, read-only after
const Channel* g_channel = nullptr;            // the same
float g_demoRpm = -1.0f;                       // test host: the demo drive's rpm fraction held at this (DrawSetDemoRpm); negative = the drive's own
int g_demoTwin = -1;                           // test host: the demo car has a second turbo, 0 out, 1 in (DrawSetDemoTwin); negative = one turbo
double g_fixedDemoSeconds = -1.0;              // the same
float g_smoothed[kMaxElements] = {};            // each smoothed dial's value as drawn (draw thread only)
float g_smoothed2[kMaxElements] = {};           // a G dot's second coordinate
bool g_smoothedValid[kMaxElements] = {};
long long g_lastDrawQpc = 0;
bool g_windowMode = false;                     // the skin has a window of its own: drawn at its top-left, no corner and margin

// ---- frame thread only ----------------------------------------------------------------------------------

LoadedSkin* g_skin = nullptr;                              // the skin on screen
uint32_t g_hiddenGroups = 0;                              // what the hotkeys hid (DrawSetHiddenGroups)
ID3D11ShaderResourceView* g_views[kMaxPictures] = {};      // one per picture of g_skin, null when not made
ID3D11Device* g_device = nullptr;                          // the panel's device, not AddRef'd here
bool g_viewsReady = false;                                 // every picture of g_skin has its view
bool g_uploadFailedLogged = false;
bool g_firstDrawLogged = false;
ULONGLONG g_demoStart = 0;

// The tachometer scales the mod made for the ranges cars have asked for (type=scale): three pictures each (the ordinary scale and the red ticks and
// numbers), kept so that a range is made once. A few are kept; the least recently used one is dropped for a new range. Frame thread only.
constexpr int kMaxScaleCache = 8;
struct MadeScale {
    bool used = false;
    bool failed = false;                         // the range could not be made: not tried again every frame
    int element = -1;
    int maxRpm = 0;
    unsigned long long lastUse = 0;
    ID3D11ShaderResourceView* white = nullptr;
    ID3D11ShaderResourceView* redTicks = nullptr;
    ID3D11ShaderResourceView* redNumbers = nullptr;
};
MadeScale g_scales[kMaxScaleCache];
unsigned long long g_scaleClock = 0;

void ReleaseScale(MadeScale* s) {
    if (s->white) s->white->Release();
    if (s->redTicks) s->redTicks->Release();
    if (s->redNumbers) s->redNumbers->Release();
    *s = MadeScale();
}

void ReleaseViews() {
    for (int i = 0; i < kMaxPictures; ++i) {
        if (g_views[i]) {
            g_views[i]->Release();
            g_views[i] = nullptr;
        }
    }
    for (MadeScale& s : g_scales) ReleaseScale(&s);
    g_viewsReady = false;
}

// One picture to a texture the shader can read. Immutable: it is never written again.
ID3D11ShaderResourceView* MakeView(ID3D11Device* device, const Picture& picture) {
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = static_cast<UINT>(picture.width);
    desc.Height = static_cast<UINT>(picture.height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data = {};
    data.pSysMem = picture.rgba.data();
    data.SysMemPitch = static_cast<UINT>(picture.width) * 4;
    ID3D11Texture2D* texture = nullptr;
    if (FAILED(device->CreateTexture2D(&desc, &data, &texture)) || !texture) {
        return nullptr;
    }
    ID3D11ShaderResourceView* view = nullptr;
    if (FAILED(device->CreateShaderResourceView(texture, nullptr, &view))) {
        view = nullptr;
    }
    texture->Release();
    return view;
}

void MakeViews() {
    ReleaseViews();
    if (!g_skin || !g_device) {
        return;
    }
    const size_t count = g_skin->pictures.size();
    if (count > static_cast<size_t>(kMaxPictures)) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        g_views[i] = MakeView(g_device, g_skin->pictures[i]);
        if (!g_views[i]) {
            ReleaseViews();
            if (!g_uploadFailedLogged) {
                g_uploadFailedLogged = true;
                Log("meters: the skin's pictures could not be sent to the graphics card; nothing is drawn");
            }
            return;
        }
    }
    g_viewsReady = true;
}

// Takes a waiting skin, if there is one, and makes its textures.
void TakeMailbox() {
    LoadedSkin* incoming = g_mailbox.exchange(nullptr, std::memory_order_acquire);
    if (!incoming) {
        return;
    }
    ReleaseViews();
    std::memset(g_smoothedValid, 0, sizeof(g_smoothedValid));
    delete g_skin;
    g_skin = incoming;
    g_firstDrawLogged = false;
    g_uploadFailedLogged = false;
    MakeViews();
}

// ---- reading what to show -----------------------------------------------------------------------------

std::atomic<unsigned long long> g_busyReads{0};   // reads that found the reading thread mid-write (DrawBusyReads)
LastReading g_lastReading;   // what the last read gave, for a read that finds the reading thread mid-write (one drawing thread at a time)

bool CurrentReading(Reading* out) {
    if (g_settings.demo) {
        double seconds = g_fixedDemoSeconds;
        if (seconds < 0.0) {
            if (g_demoStart == 0) {
                g_demoStart = GetTickCount64();
            }
            seconds = static_cast<double>(GetTickCount64() - g_demoStart) / 1000.0;
        }
        *out = DemoReading(seconds);
        if (g_demoRpm >= 0.0f) out->rpmFraction = g_demoRpm;
        if (g_demoTwin >= 0) {   // the A80's numbers: its small turbo tops out at 1.0 bar
            out->maxBoost = 1.0f;
            out->boost2 = g_demoTwin > 0 ? 1.0f : 0.0f;
            out->valid |= kHasBoost2;
        }
        return true;
    }
    if (!g_channel) return false;
    Reading fresh;
    const Channel::ReadResult result = g_channel->ReadState(&fresh);
    if (result == Channel::ReadResult::Busy) g_busyReads.fetch_add(1, std::memory_order_relaxed);
    return ResolveReading(result, fresh, &g_lastReading, out);   // a busy channel shows the last reading (telemetry.h)
}

// ---- drawing --------------------------------------------------------------------------------------------

ImTextureID TextureOf(int pictureIndex) {
    return static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(g_views[pictureIndex]));
}

float Clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// The squeezed first part of an automatic rpm gauge (low_part), for a gauge to `maxValue`; an even scale when the skin gives none.
ScaleMap MapOf(const SkinElement& e, float maxValue) {
    return e.autoRange ? MakeScaleMap(maxValue, e.lowFraction, e.lowShare, e.lowAbove, StepsForRange(maxValue).label) : ScaleMap();
}

// The rev limit the tachometer's numbers use: the car's own, read from the game (the reading carries it), else
// the player's ([meters] rev_limit), or, for the demo drive, a typical one so that a skin with rpm numbers can be
// previewed. 0 = none: an element in rpm stays hidden.
float EffectiveRevLimit(const Reading& r) {
    if ((r.valid & kHasRevLimit) && r.revLimitRpm > 0.0f) {
        return r.revLimitRpm;
    }
    if (g_settings.revLimit > 0) {
        return static_cast<float>(g_settings.revLimit);
    }
    return g_settings.demo ? static_cast<float>(kDemoRevLimitRpm) : 0.0f;
}

// The car's top speed that picks the speedometer's scale: the game's own for the car when it could be read, else a guess
// from how fast the car has gone: 320 km/h (the common kind), 420 once it has been seen faster than 320 (kept until the
// game restarts). One writer (the frame thread), so a plain static.
float EffectiveTopSpeed(const Reading& r) {
    static float peak = 0.0f;
    if ((r.valid & kHasTopSpeed) && r.topSpeedKph > 0.0f) {
        return r.topSpeedKph;
    }
    if ((r.valid & kHasSpeed) && r.speedKph > peak) peak = r.speedKph;
    return peak > 330.0f ? 420.0f : 320.0f;
}

// The value a source means, in the unit the element asked for. False when the reading lacks it.
bool ValueOf(const Reading& r, const SkinElement& e, float* value) {
    switch (e.source) {
        case Source::Speed:
            if (!(r.valid & kHasSpeed)) return false;
            *value = e.unit == SpeedUnit::Mph ? r.speedKph * kMphPerKph : r.speedKph;
            return true;
        case Source::Rpm:
            if (!(r.valid & kHasRpm)) return false;
            if (e.rpmUnits) {
                // The reading carries the engine's speed as a fraction of the rev limit; revolutions are that times the limit.
                const float limit = EffectiveRevLimit(r);
                if (limit <= 0.0f) return false;
                *value = r.rpmFraction * limit;
            } else {
                *value = r.rpmFraction;
            }
            return true;
        case Source::Gear:
            if (!(r.valid & kHasGear)) return false;
            *value = static_cast<float>(r.gear);
            return true;
        case Source::Boost:
            if (!(r.valid & kHasBoost)) return false;
            if (e.type == ElementType::Dial && (r.valid & kHasBoost2)) {
                // A car with a second turbo (the owner, 2026-12-05): the needle is the big turbo, which the game switches in and out; the small turbo's
                // boost is an arc inside the gauge (type=arc, requires=boost2). Full scale while it is in, the start while it is not.
                *value = e.autoRange ? r.boost2 * r.maxBoost : r.boost2;
                return true;
            }
            // A dial with max_value=auto reads bar (its scale is numbered from the car's own maximum boost); otherwise the share of that maximum.
            *value = e.autoRange ? r.boost * r.maxBoost : r.boost;
            return true;
        case Source::Boost2:
            if (!(r.valid & kHasBoost2)) return false;
            // With max_value=auto in bar, on the second turbo's own range; otherwise 0 (out) or 1 (in).
            *value = e.autoRange ? (r.boost2 > 0.5f ? kSecondTurboInBar : kSecondTurboOutBar) : r.boost2;
            return true;
        case Source::Power:
            if (!(r.valid & kHasPower)) return false;
            *value = r.powerKw;
            return true;
        case Source::Torque:
            if (!(r.valid & kHasPower)) return false;
            *value = r.torqueNm;
            return true;
        case Source::GLat:
            if (!(r.valid & kHasG)) return false;
            *value = std::fabs(r.gLateral);
            return true;
        case Source::GFwd:
            if (!(r.valid & kHasG)) return false;
            *value = std::fabs(r.gForward);
            return true;
        case Source::TyreRL:
        case Source::TyreRR:
        case Source::TyreFL:
        case Source::TyreFR: {
            if (!(r.valid & kHasTyres)) return false;
            const int index = e.source == Source::TyreRL ? 0 : (e.source == Source::TyreRR ? 1 : (e.source == Source::TyreFL ? 2 : 3));
            *value = r.tyreC[index] < 0.0f ? 0.0f : r.tyreC[index];
            return true;
        }
        case Source::None:
            return false;
    }
    return false;
}

struct Placement {
    ImVec2 origin;   // top-left of the skin on the screen
    float scale;
};

ImVec2 At(const Placement& p, float x, float y) {
    return ImVec2(p.origin.x + x * p.scale, p.origin.y + y * p.scale);
}

void DrawImage(ImDrawList* list, const Placement& p, const SkinElement& e) {
    const int index = (g_settings.boostPsi && e.pictureAltIndex >= 0) ? e.pictureAltIndex : e.pictureIndex;   // psi: the skin's own face for it, when it has one
    const Picture& picture = g_skin->pictures[static_cast<size_t>(index)];
    list->AddImage(TextureOf(index), At(p, e.x, e.y), At(p, e.x + picture.width, e.y + picture.height));
}

void DrawDial(ImDrawList* list, const Placement& p, const SkinElement& e, float value, float minValue, float maxValue) {
    if (e.pictureIndex >= 0) {
        DrawImage(list, p, e);
    }
    const Picture& needle = g_skin->pictures[static_cast<size_t>(e.needleIndex)];
    const float t = Clamp01((value - minValue) / (maxValue - minValue));
    const ScaleMap map = MapOf(e, maxValue);
    const float degrees = map.breakRpm > 0.0f ? AngleForRpm(map, Clamp01(value / maxValue) * maxValue, maxValue, e.minAngle, e.maxAngle)
                                              : e.minAngle + (e.maxAngle - e.minAngle) * t;
    const float angle = degrees * kPi / 180.0f;   // clockwise from up
    const float c = std::cos(angle), s = std::sin(angle);
    const ImVec2 centre = At(p, e.centreX, e.centreY);
    // The needle's corners from its pivot, turned clockwise (screen y points down).
    const float x0 = -e.pivotX * p.scale, x1 = (needle.width - e.pivotX) * p.scale;
    const float y0 = -e.pivotY * p.scale, y1 = (needle.height - e.pivotY) * p.scale;
    auto turn = [&](float x, float y) { return ImVec2(centre.x + x * c - y * s, centre.y + x * s + y * c); };
    list->AddImageQuad(TextureOf(e.needleIndex), turn(x0, y0), turn(x1, y0), turn(x1, y1), turn(x0, y1));
}

// Cell `index` of a one-row atlas.
void DrawCell(ImDrawList* list, const Placement& p, const SkinElement& e, int index, float x) {
    const Picture& atlas = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
    const float u0 = static_cast<float>(index * e.cellWidth) / atlas.width;
    const float u1 = static_cast<float>((index + 1) * e.cellWidth) / atlas.width;
    const float v1 = static_cast<float>(e.cellHeight) / atlas.height;
    list->AddImage(TextureOf(e.pictureIndex), At(p, x, e.y), At(p, x + e.cellWidth, e.y + e.cellHeight), ImVec2(u0, 0.0f),
                   ImVec2(u1, v1));
}

void DrawDigits(ImDrawList* list, const Placement& p, const SkinElement& e, float value) {
    const float step = e.cellWidth + e.spacing;
    if (e.source == Source::Gear) {
        // Only the last place shows the gear: its number, N for neutral, R for reverse, D for a car with one forward
        // gear and V for a variable gearbox (an atlas of 12 cells has no D and V: nothing is drawn for those).
        const int gear = static_cast<int>(std::lround(value));
        int index = gear > 0 ? (gear > 9 ? 9 : gear) : (gear == 0 ? 10 : 11);
        if (gear == kGearDrive) index = 12;
        if (gear == kGearVariable) index = 13;
        const Picture& atlas = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
        if ((index + 1) * e.cellWidth > atlas.width) return;
        DrawCell(list, p, e, index, e.x + (e.digits - 1) * step);
        return;
    }
    if (e.decimals > 0) {
        // A number with a decimal point (G-force): `digits` places, the last `decimals` of them after the point, a narrow point between, rounded to the shown
        // places and capped at the largest the places hold. The atlas's 11th cell is the point.
        int scale = 1;
        for (int i = 0; i < e.decimals; ++i) scale *= 10;
        int limit = 1;
        for (int i = 0; i < e.digits; ++i) limit *= 10;
        const float magnitude = value < 0.0f ? 0.0f : value;
        int number = magnitude >= static_cast<float>(limit - 1) / static_cast<float>(scale) ? limit - 1 : static_cast<int>(magnitude * static_cast<float>(scale) + 0.5f);
        if (number >= limit) number = limit - 1;
        const float dotWidth = e.cellWidth * 0.45f;
        const float whole = e.digits * static_cast<float>(e.cellWidth) + (e.digits - 1) * e.spacing + dotWidth;
        // The integer part has at least one digit (0.8, not .8); digits to the left of it are left blank.
        int integerPlaces = 1;
        for (int q = scale * 10; q <= number && integerPlaces < e.digits - e.decimals; q *= 10) ++integerPlaces;
        const int shown = integerPlaces + e.decimals;
        const float used = shown * static_cast<float>(e.cellWidth) + (shown - 1) * e.spacing + dotWidth;
        float x = e.x + (e.alignCentre ? (whole - used) * 0.5f : whole - used);
        int divisor = 1;
        for (int i = 1; i < shown; ++i) divisor *= 10;
        for (int place = 0; place < shown; ++place) {
            if (place == integerPlaces) {
                DrawCell(list, p, e, 10, x - (e.cellWidth - dotWidth) * 0.5f);
                x += dotWidth;
            }
            DrawCell(list, p, e, (number / divisor) % 10, x);
            x += e.cellWidth + e.spacing;
            divisor /= 10;
        }
        return;
    }
    // The speed drops its fraction, as the game's own number does (154.9 shows 154); other sources are whole numbers already.
    // A speed beyond the places shows the largest number they hold (999 on three places), whatever the reading is, a glitch or not: the
    // float is clamped before it becomes an integer, so no huge, infinite or not-a-number value can reach the conversion.
    int limit = 1;
    for (int i = 0; i < e.digits; ++i) limit *= 10;
    int number = 0;
    if (value >= static_cast<float>(limit)) {
        number = limit - 1;
    } else if (value > 0.0f) {
        number = static_cast<int>(value + 0.001f);
        if (number >= limit) number = limit - 1;
    }
    // How many places show: all of them with leading zeros, else just the digits of the number. The shown digits sit at the
    // right end of the places, or in the middle of them with align=centre.
    int shown = e.digits;
    if (!e.leadingZeros) {
        shown = 1;
        for (int q = 10; q <= number && shown < e.digits; q *= 10) ++shown;
    }
    const float base = e.alignCentre ? (e.digits - shown) * step * 0.5f : (e.digits - shown) * step;
    int power = 1;
    for (int place = 0; place < shown; ++place) {
        DrawCell(list, p, e, (number / power) % 10, e.x + base + (shown - 1 - place) * step);
        power *= 10;
    }
}

void DrawBar(ImDrawList* list, const Placement& p, const SkinElement& e, float value, float maxValue) {
    const Picture& picture = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
    const float f = Clamp01((value - e.minValue) / (maxValue - e.minValue));
    if (f <= 0.0f) {
        return;
    }
    const float w = static_cast<float>(picture.width), h = static_cast<float>(picture.height);
    if (e.vertical) {
        list->AddImage(TextureOf(e.pictureIndex), At(p, e.x, e.y + h * (1.0f - f)), At(p, e.x + w, e.y + h),
                       ImVec2(0.0f, 1.0f - f), ImVec2(1.0f, 1.0f));
    } else {
        list->AddImage(TextureOf(e.pictureIndex), At(p, e.x, e.y), At(p, e.x + w * f, e.y + h), ImVec2(0.0f, 0.0f),
                       ImVec2(f, 1.0f));
    }
}

// The sector, in radians as ImGui's arcs count them (up is -90 degrees), in which a picture of marks in a colour shows for a zone from `from` to
// `to` on a scale of `minValue` to `maxValue`. With `snap` (the step between the picture's marks) the sector starts half a step before the first mark at
// or above the zone's start, so no number is cut in two, and runs half a step past the end (the last number sits on the scale's end angle).
void SectorOf(float minValue, float maxValue, float minAngle, float maxAngle, float from, float to, float snap, const ScaleMap& map, float* a0, float* a1) {
    auto angleRaw = [&](float value) {
        if (map.breakRpm > 0.0f) return (AngleForRpm(map, value, maxValue, minAngle, maxAngle) - 90.0f) * kPi / 180.0f;
        const float t = (value - minValue) / (maxValue - minValue);
        return (minAngle + (maxAngle - minAngle) * t - 90.0f) * kPi / 180.0f;
    };
    float pictureFrom = from;
    if (snap > 0.0f) {
        pictureFrom = std::max(std::ceil(from / snap - 0.001f) * snap - snap * 0.5f, minValue);
    }
    *a0 = angleRaw(std::min(std::max(pictureFrom, minValue), maxValue));
    *a1 = angleRaw(snap > 0.0f ? to + snap * 0.5f : to);
}

// A picture shown only inside a sector of a dial: a fan of triangles from the dial's centre, textured with the picture placed at (originX, originY)
// on the skin. The fan is longer than the picture; outside it the texture is clear.
void DrawSector(ImDrawList* list, const Placement& p, ImTextureID texture, float pictureWidth, float pictureHeight, float originX, float originY,
                float centreX, float centreY, float a0, float a1) {
    const ImVec2 origin = At(p, originX, originY);
    const float width = pictureWidth * p.scale, height = pictureHeight * p.scale;
    const ImVec2 centre = At(p, centreX, centreY);
    const float reach = std::sqrt(width * width + height * height);
    const float lo = std::min(a0, a1), hi = std::max(a0, a1);
    int segments = static_cast<int>(std::ceil((hi - lo) / (kPi / 36.0f)));
    if (segments < 1) segments = 1;
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    auto uv = [&](const ImVec2& pos) { return ImVec2((pos.x - origin.x) / width, (pos.y - origin.y) / height); };
    list->PushTexture(texture);
    list->PrimReserve(segments * 3, segments * 3);
    for (int i = 0; i < segments; ++i) {
        const float b0 = lo + (hi - lo) * static_cast<float>(i) / static_cast<float>(segments);
        const float b1 = lo + (hi - lo) * static_cast<float>(i + 1) / static_cast<float>(segments);
        const ImVec2 q0(centre.x + std::cos(b0) * reach, centre.y + std::sin(b0) * reach);
        const ImVec2 q1(centre.x + std::cos(b1) * reach, centre.y + std::sin(b1) * reach);
        const ImDrawIdx base = static_cast<ImDrawIdx>(list->_VtxCurrentIdx);
        list->PrimWriteIdx(base);
        list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1));
        list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 2));
        list->PrimWriteVtx(centre, uv(centre), white);
        list->PrimWriteVtx(q0, uv(q0), white);
        list->PrimWriteVtx(q1, uv(q1), white);
    }
    list->PopTexture();
}

// The coloured end of a tachometer: an arc from `zoneWidth` rpm below the rev limit to the limit, on the scale of
// the dial it sits over (same value range and angles). Stroked along the middle of its thickness.
// An arc from angle a0 to a1 (radians, a0 < a1) at radius r, solid or dashed (`on` and `off` in screen pixels along the arc).
void StrokeArc(ImDrawList* list, ImVec2 centre, float r, float a0, float a1, ImU32 colour, float width, float on, float off) {
    if (!(on > 0.0f) || !(off > 0.0f) || !(r > 0.0f)) {
        list->PathArcTo(centre, r, a0, a1, 48);
        list->PathStroke(colour, width, ImDrawFlags_None);
        return;
    }
    const float onAngle = on / r, step = (on + off) / r;
    int dashes = 0;
    for (float t = a0; t < a1 && dashes < 400; t += step, ++dashes) {
        const float end = std::min(t + onAngle, a1);
        list->PathArcTo(centre, r, t, end, 4);
        list->PathStroke(colour, width, ImDrawFlags_None);
    }
}

// lit_blink: on for the first half of each flash. With the demo frozen at one moment (test host) the flash is frozen there too.
bool BlinkOn(float hz) {
    if (!(hz > 0.0f)) return true;
    const double ms = g_fixedDemoSeconds >= 0.0 ? g_fixedDemoSeconds * 1000.0 : static_cast<double>(GetTickCount64());
    const double halves = ms * static_cast<double>(hz) * 2.0 / 1000.0;
    return (static_cast<unsigned long long>(halves) & 1ull) == 0;
}

// type=arc: a solid arc from the dial's start to the value.
void DrawArc(ImDrawList* list, const Placement& p, const SkinElement& e, float value, float minValue, float maxValue) {
    if (!(maxValue > minValue) || !(value > minValue)) {
        return;   // nothing to show at or below the start
    }
    const float t = Clamp01((value - minValue) / (maxValue - minValue));
    const float a0 = (e.minAngle - 90.0f) * kPi / 180.0f;   // degrees clockwise from up, as the dial's; ImGui's up is -90 degrees
    const float a1 = (e.minAngle + (e.maxAngle - e.minAngle) * t - 90.0f) * kPi / 180.0f;
    if (a0 == a1) {
        return;
    }
    const float middle = (e.radius - e.thickness * 0.5f) * p.scale;
    StrokeArc(list, At(p, e.centreX, e.centreY), middle, std::min(a0, a1), std::max(a0, a1), IM_COL32(e.colourR, e.colourG, e.colourB, e.colourA),
              e.thickness * p.scale, 0.0f, 0.0f);
}

// `rpm`: the car's revolutions now, negative when not known (then nothing is lit).
void DrawZone(ImDrawList* list, const Placement& p, const SkinElement& e, float limit, float maxValue, float rpm) {
    // zone_step: from the multiple of that step just below the car's rev limit to the end of the scale (never narrower than one
    // step). zone_from: a fixed band up to the end of the scale. Otherwise the last zoneWidth rpm below the rev limit.
    float from, to;
    if (e.zoneStep > 0.0f) {
        from = std::floor(limit / e.zoneStep) * e.zoneStep;
        from = std::max(std::min(from, maxValue - e.zoneStep), e.minValue);
        to = maxValue;
    } else if (e.zoneFrom >= 0.0f) {
        from = std::max(e.zoneFrom, e.minValue);
        to = maxValue;
    } else {
        from = std::max(limit - e.zoneWidth, e.minValue);
        to = std::min(limit, maxValue);
    }
    if (e.zoneBefore > 0.0f) {   // the band just below: a warning before the red zone
        to = from;
        from = std::max(from - e.zoneBefore, e.minValue);
    }
    if (!(to > from)) {
        return;
    }
    // Degrees clockwise from up, as the dial's; ImGui's arcs start from the right and grow clockwise on a screen
    // whose y points down, so up is -90 degrees.
    const ScaleMap map = MapOf(e, maxValue);
    auto angleOf = [&](float value) {
        if (map.breakRpm > 0.0f) return (AngleForRpm(map, Clamp01(value / maxValue) * maxValue, maxValue, e.minAngle, e.maxAngle) - 90.0f) * kPi / 180.0f;
        const float t = Clamp01((value - e.minValue) / (maxValue - e.minValue));
        return (e.minAngle + (e.maxAngle - e.minAngle) * t - 90.0f) * kPi / 180.0f;
    };
    const float a0 = angleOf(from), a1 = angleOf(to);
    if (e.zoneArc) {
        const float middle = (e.radius - e.thickness * 0.5f) * p.scale;
        StrokeArc(list, At(p, e.centreX, e.centreY), middle, std::min(a0, a1), std::max(a0, a1), IM_COL32(e.colourR, e.colourG, e.colourB, e.colourA),
                  e.thickness * p.scale, e.dashOn * p.scale, e.dashOff * p.scale);
    }
    // Lit while the rpm is inside the band; a band that runs to the scale's end, or with lit_above, from its start upward. The halo first:
    // two wider arcs of the same colour, faint, so the lit arc reads as a light next to the white numbers.
    if (e.hasLit && rpm >= from && (rpm < to || to >= maxValue || e.litAbove) && BlinkOn(e.litBlinkHz)) {
        const float middle = (e.litRadius - e.litThickness * 0.5f) * p.scale;
        const ImVec2 centre = At(p, e.centreX, e.centreY);
        const float lo = std::min(a0, a1), hi = std::max(a0, a1);
        if (e.litGlow > 0.0f) {
            const float spread = e.litGlow / std::max(middle / p.scale, 1.0f);   // the halo also reaches a little past both ends
            StrokeArc(list, centre, middle, lo - spread, hi + spread, IM_COL32(e.litR, e.litG, e.litB, e.litA * 22 / 100),
                      (e.litThickness + 2.0f * e.litGlow) * p.scale, 0.0f, 0.0f);
            StrokeArc(list, centre, middle, lo - spread * 0.5f, hi + spread * 0.5f, IM_COL32(e.litR, e.litG, e.litB, e.litA * 40 / 100),
                      (e.litThickness + e.litGlow) * p.scale, 0.0f, 0.0f);
        }
        StrokeArc(list, centre, middle, lo, hi, IM_COL32(e.litR, e.litG, e.litB, e.litA), e.litThickness * p.scale, 0.0f, 0.0f);
    }
    if (e.pictureIndex >= 0) {
        float s0, s1;
        SectorOf(e.minValue, maxValue, e.minAngle, e.maxAngle, from, to, e.zoneSnap, map, &s0, &s1);
        const Picture& art = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
        DrawSector(list, p, TextureOf(e.pictureIndex), static_cast<float>(art.width), static_cast<float>(art.height), e.x, e.y, e.centreX,
                   e.centreY, s0, s1);
    }
}

// The scale (type=scale) for a gauge of `maxRpm`: made on first use, then kept (see g_scales). Null when it cannot be made.
// `boostKind`: 0 a tachometer (maxRpm in rpm), 1 a boost gauge (maxRpm: its end in hundredths of a bar, plus 1,000,000 when numbered in psi), 2 the second
// turbo's gauge (its marks are fixed; maxRpm: 1,000,000 when numbered in psi, else 0).
MadeScale* ScaleFor(int index, const SkinElement& e, int maxRpm, int boostKind = 0) {
    const bool boost = boostKind != 0;
    ++g_scaleClock;
    MadeScale* free = nullptr;
    MadeScale* oldest = &g_scales[0];
    for (MadeScale& s : g_scales) {
        if (s.used && s.element == index && s.maxRpm == maxRpm) {
            s.lastUse = g_scaleClock;
            return s.failed ? nullptr : &s;
        }
        if (!s.used && !free) free = &s;
        if (s.lastUse < oldest->lastUse) oldest = &s;
    }
    MadeScale* slot = free ? free : oldest;
    ReleaseScale(slot);
    slot->used = true;
    slot->element = index;
    slot->maxRpm = maxRpm;
    slot->lastUse = g_scaleClock;
    slot->failed = true;   // until the three pictures are made
    if (!g_device || e.pictureIndex < 0) return nullptr;

    const Picture& digits = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
    GlyphAtlas atlas;
    atlas.rgba = digits.rgba.data();
    atlas.width = digits.width;
    atlas.height = digits.height;
    atlas.cellWidth = e.cellWidth;
    atlas.cellHeight = e.cellHeight;
    ScaleStyle style;
    style.size = e.size;
    style.centreX = e.centreX - e.x;
    style.centreY = e.centreY - e.y;
    style.radius = e.radius;
    style.minAngle = e.minAngle;
    style.maxAngle = e.maxAngle;
    style.lowFraction = e.lowFraction;
    style.lowShare = e.lowShare;
    style.lowAbove = e.lowAbove;
    style.tickR = e.tickR; style.tickG = e.tickG; style.tickB = e.tickB;
    style.numberR = e.numberR; style.numberG = e.numberG; style.numberB = e.numberB;
    style.redR = e.colourR; style.redG = e.colourG; style.redB = e.colourB;
    Picture layer;
    layer.width = layer.height = e.size;
    ID3D11ShaderResourceView** targets[3] = {&slot->white, &slot->redTicks, &slot->redNumbers};
    const ScaleLayer layers[3] = {ScaleLayer::Normal, ScaleLayer::RedTicks, ScaleLayer::RedNumbers};
    const int layerCount = boost ? 1 : 3;   // a boost gauge has no red end
    const bool boostPsi = boost && maxRpm >= 1000000;   // a boost gauge in psi is kept under 1,000,000 plus its end in psi
    LARGE_INTEGER frequency, begin, finish;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&begin);
    for (int i = 0; i < layerCount; ++i) {
        const bool rendered = boostKind == 2 ? RenderBoostScale(style, BoostMarksSecond(boostPsi), atlas, &layer.rgba, boostPsi)
                              : boost ? RenderBoostScale(style, static_cast<float>(boostPsi ? maxRpm - 1000000 : maxRpm) / 100.0f, atlas, &layer.rgba, boostPsi)
                                      : RenderScale(style, static_cast<float>(maxRpm), atlas, layers[i], &layer.rgba);
        if (!rendered || !(*targets[i] = MakeView(g_device, layer))) {
            for (int k = 0; k < 3; ++k) {
                if (*targets[k]) { (*targets[k])->Release(); *targets[k] = nullptr; }
            }
            Log("meters: the %s scale for a gauge of %d could not be made, so the numbers and ticks of that range are not drawn", boost ? "boost" : "tachometer", maxRpm);
            return nullptr;
        }
    }
    QueryPerformanceCounter(&finish);
    slot->failed = false;
    Log("meters: the %s scale for a gauge of %d%s was made in %.1f ms (once for this range)", boost ? "boost" : "tachometer", boostPsi ? maxRpm - 1000000 : maxRpm,
        boost ? (boostPsi ? " (hundredths of a bar, numbered in psi)" : " (hundredths of a bar)") : " rpm",
        static_cast<double>(finish.QuadPart - begin.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart));
    return slot;
}

// A boost gauge's ticks and numbers, for the car's own maximum boost (rpm_scale.h: BoostMarksFor): five numbers, 0 0.5 1.0 1.5 2.0 on a 2.0 car.
void DrawBoostScale(ImDrawList* list, const Placement& p, const SkinElement& e, int index, const Reading& reading) {
    const bool psi = g_settings.boostPsi;
    const BoostMarks marks = BoostMarksFor(reading.maxBoost);
    if (!(marks.end > 0.0f)) return;
    const MadeScale* made = ScaleFor(index, e, (psi ? 1000000 : 0) + static_cast<int>(std::lround(marks.end * 100.0f)), true);
    if (!made) return;
    const float side = static_cast<float>(e.size);
    list->AddImage(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(made->white)), At(p, e.x, e.y), At(p, e.x + side, e.y + side));
}

// The scale's ticks and numbers for the car's gauge, and its red end inside the red zone's sector.
// The second turbo's gauge: -0.5 0 0.5 1.0 1.5 2.0 (rpm_scale.h: BoostMarksSecond), the same for every car that has one.
void DrawSecondTurboScale(ImDrawList* list, const Placement& p, const SkinElement& e, int index) {
    const MadeScale* made = ScaleFor(index, e, g_settings.boostPsi ? 1000000 : 0, 2);
    if (!made) return;
    const float side = static_cast<float>(e.size);
    list->AddImage(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(made->white)), At(p, e.x, e.y), At(p, e.x + side, e.y + side));
}

// The range of a dial or an arc: with max_value=auto the car's rev limit, its maximum boost, or the second turbo's fixed range. False while it is not known.
bool RangeOf(const SkinElement& e, const Reading& reading, float revLimit, float* lo, float* hi) {
    *lo = e.minValue;
    *hi = e.maxValue;
    if (!e.autoRange) return true;
    if (e.source == Source::Boost2) {
        *lo = kSecondTurboOutBar;
        *hi = kSecondTurboInBar;
        return true;
    }
    if (e.source == Source::Boost) {
        *hi = BoostEndBar(reading.maxBoost, g_settings.boostPsi);
        return *hi > 0.0f;
    }
    if (!(revLimit > 0.0f)) return false;   // the gauge's range comes from the car's rev limit, not known yet
    *hi = AutoRpmMax(revLimit, e.autoRound, e.autoExtra);
    return true;
}

void DrawScale(ImDrawList* list, const Placement& p, const SkinElement& e, int index, float limit) {
    const float maxRpm = AutoRpmMax(limit, e.autoRound, e.autoExtra);
    if (!(maxRpm >= 1000.0f)) return;
    const MadeScale* made = ScaleFor(index, e, static_cast<int>(maxRpm));
    if (!made) return;
    const float side = static_cast<float>(e.size);
    list->AddImage(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(made->white)), At(p, e.x, e.y), At(p, e.x + side, e.y + side));
    // The red end: from the multiple of the zone step just below the rev limit to the end of the gauge (never narrower than one step).
    const float step = e.zoneStep > 0.0f ? e.zoneStep : 500.0f;
    float from = std::floor(limit / step) * step;
    from = std::max(std::min(from, maxRpm - step), 0.0f);
    const ScaleSteps steps = StepsForRange(maxRpm);
    const ScaleMap map = MapOf(e, maxRpm);
    float a0, a1;
    SectorOf(0.0f, maxRpm, e.minAngle, e.maxAngle, from, maxRpm, static_cast<float>(steps.minor), map, &a0, &a1);
    DrawSector(list, p, static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(made->redTicks)), side, side, e.x, e.y, e.centreX, e.centreY, a0, a1);
    SectorOf(0.0f, maxRpm, e.minAngle, e.maxAngle, from, maxRpm, static_cast<float>(steps.label), map, &a0, &a1);
    DrawSector(list, p, static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(made->redNumbers)), side, side, e.x, e.y, e.centreX, e.centreY, a0, a1);
}

// The four tyres as coloured squares: blue below the skin's cold limit, green up to the hot one, red above (the owner's 60 and 95 degrees); with `warm`
// given, yellow from warm up to hot and red from hot on (the owner, 2026-12-01: 50, 80 and 99).
// The reading holds rear left, rear right, front left, front right; the squares go front left, front right, rear left, rear right, in a row or two by two.
void DrawTyres(ImDrawList* list, const Placement& p, const SkinElement& e, const Reading& reading) {
    static const int kOrder[4] = {2, 3, 0, 1};
    const float rounding = e.radius > 0.0f ? e.radius * p.scale : 4.0f * p.scale;
    for (int slot = 0; slot < 4; ++slot) {
        const float degrees = reading.tyreC[kOrder[slot]];
        const uint8_t* colour;
        if (e.warmC > -999.0f) colour = degrees < e.coldC ? e.coldColour : (degrees < e.warmC ? e.okColour : (degrees < e.hotC ? e.warmColour : e.hotColour));
        else colour = degrees < e.coldC ? e.coldColour : (degrees <= e.hotC ? e.okColour : e.hotColour);
        const int column = e.tyresRow ? slot : slot % 2, row = e.tyresRow ? 0 : slot / 2;
        const float x = e.x + column * (e.cellWidth + e.spacingX), y = e.y + row * (e.cellHeight + e.spacingY);
        const ImVec2 a = At(p, x, y), b = At(p, x + e.cellWidth, y + e.cellHeight);
        list->AddRectFilled(a, b, IM_COL32(colour[0], colour[1], colour[2], 255), rounding);
        list->AddRect(a, b, IM_COL32(0, 0, 0, 110), rounding, 1.0f * p.scale, ImDrawFlags_None);
    }
}

// A ring with a dot that moves with the car's G-force: out to the side in a corner, forward when braking, back when accelerating (the force the driver
// feels). The ring is the skin's `max_g`; the dot never leaves it. Smoothed like a needle when the skin says so.
void DrawGDot(ImDrawList* list, const Placement& p, const SkinElement& e, size_t index, const Reading& reading, float dt) {
    float x = (e.flipX ? 1.0f : -1.0f) * reading.gLateral / e.maxG;
    float y = (e.flipY ? -1.0f : 1.0f) * reading.gForward / e.maxG;
    if (e.smoothMs > 0.0f && index < static_cast<size_t>(kMaxElements)) {
        g_smoothed[index] = g_smoothedValid[index] ? SmoothToward(g_smoothed[index], x, dt, e.smoothMs) : x;
        g_smoothed2[index] = g_smoothedValid[index] ? SmoothToward(g_smoothed2[index], y, dt, e.smoothMs) : y;
        g_smoothedValid[index] = true;
        x = g_smoothed[index];
        y = g_smoothed2[index];
    }
    const float length = std::sqrt(x * x + y * y);
    if (length > 1.0f) {
        x /= length;
        y /= length;
    }
    const ImVec2 centre = At(p, e.centreX, e.centreY);
    const float radius = e.radius * p.scale;
    const ImU32 ring = IM_COL32(e.ringColour[0], e.ringColour[1], e.ringColour[2], 255);
    const ImU32 faint = IM_COL32(e.ringColour[0], e.ringColour[1], e.ringColour[2], 110);
    list->AddCircle(centre, radius, ring, 48, 1.5f * p.scale);
    if (e.ringCount < 0) {
        list->AddCircle(centre, radius * 0.5f, faint, 36, 1.0f * p.scale);
    } else {
        for (int n = 0; n < e.ringCount; ++n) list->AddCircle(centre, radius * e.ringsG[n] / e.maxG, faint, 36, 1.0f * p.scale);
    }
    list->AddLine(ImVec2(centre.x - radius, centre.y), ImVec2(centre.x + radius, centre.y), faint, 1.0f * p.scale);
    list->AddLine(ImVec2(centre.x, centre.y - radius), ImVec2(centre.x, centre.y + radius), faint, 1.0f * p.scale);
    const ImVec2 dot(centre.x + x * radius, centre.y + y * radius);
    list->AddCircleFilled(dot, e.dotRadius * p.scale, IM_COL32(e.colourR, e.colourG, e.colourB, 255), 24);
    list->AddCircle(dot, e.dotRadius * p.scale, IM_COL32(0, 0, 0, 140), 24, 1.0f * p.scale);
}

Placement Place(float displayWidth, float displayHeight) {
    Placement p;
    p.scale = static_cast<float>(g_settings.scalePercent) / 100.0f;
    if (g_windowMode) {
        p.origin = ImVec2(0.0f, 0.0f);   // the window is placed in the corner, the skin fills it
        return p;
    }
    const float w = g_skin->def.width * p.scale, h = g_skin->def.height * p.scale;
    const float margin = static_cast<float>(g_settings.margin);
    const bool right = g_settings.corner == UiCornerTopRight || g_settings.corner == UiCornerBottomRight;
    const bool centre = g_settings.corner == UiCornerTopCentre || g_settings.corner == UiCornerBottomCentre;
    const bool bottom = g_settings.corner == UiCornerBottomLeft || g_settings.corner == UiCornerBottomRight ||
                        g_settings.corner == UiCornerBottomCentre;
    p.origin.x = centre ? (displayWidth - w) * 0.5f : (right ? displayWidth - margin - w : margin);
    p.origin.y = bottom ? displayHeight - margin - h : margin;
    return p;
}

}  // namespace

void DrawSetWindowMode(bool on) {
    g_windowMode = on;
}

bool DrawWindowPrepare(int* width, int* height) {
    if (!g_settings.enabled) {
        return false;
    }
    TakeMailbox();
    if (!g_skin) {
        return false;
    }
    const float scale = static_cast<float>(g_settings.scalePercent) / 100.0f;
    *width = static_cast<int>(std::ceil(g_skin->def.width * scale));
    *height = static_cast<int>(std::ceil(g_skin->def.height * scale));
    return *width > 0 && *height > 0;
}

void DrawConfigure(const MeterSettings& settings, const Channel* channel, double fixedDemoSeconds) {
    g_settings = settings;
    g_channel = channel;
    g_fixedDemoSeconds = fixedDemoSeconds;
}

unsigned long long DrawBusyReads() {
    return g_busyReads.load(std::memory_order_relaxed);
}

void DrawSetDemoTwin(int state) {
    g_demoTwin = state;
}

void DrawSetDemoRpm(float fraction) {
    g_demoRpm = fraction;
}

uint32_t DrawHiddenGroups() {
    return g_hiddenGroups;
}

void DrawSetHiddenGroups(uint32_t bits) {
    g_hiddenGroups = bits;
}

void DrawSetSkin(LoadedSkin* skin) {
    LoadedSkin* waiting = g_mailbox.exchange(skin, std::memory_order_release);
    delete waiting;   // one the frame thread never took
}

void DrawDeviceChanged(ID3D11Device* device) {
    ReleaseViews();
    g_device = device;   // null: the device is gone
    if (device) {
        MakeViews();
    }
}

bool DrawWantsFrame(unsigned long long) {
    if (!g_settings.enabled) {
        return false;
    }
    if (!g_skin && !g_mailbox.load(std::memory_order_relaxed)) {
        return false;
    }
    Reading reading;
    return CurrentReading(&reading);
}

void DrawFrame(float displayWidth, float displayHeight) {
    if (!g_settings.enabled) {
        return;
    }
    TakeMailbox();
    if (!g_skin || !g_viewsReady) {
        return;
    }
    Reading reading;
    if (!CurrentReading(&reading)) {
        std::memset(g_smoothedValid, 0, sizeof(g_smoothedValid));   // the next car's needles start where it is, not where the last one was
        return;   // the game's own meter is not on screen: nothing to show
    }
    // The time since the last drawn frame, for the needles' smoothing.
    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    float dt = g_lastDrawQpc != 0 ? static_cast<float>(static_cast<double>(now.QuadPart - g_lastDrawQpc) / static_cast<double>(frequency.QuadPart)) : 0.0f;
    g_lastDrawQpc = now.QuadPart;
    if (dt > 0.25f) dt = 0.25f;
    const Placement placement = Place(displayWidth, displayHeight);
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const float revLimit = EffectiveRevLimit(reading);
    const float topSpeed = EffectiveTopSpeed(reading);
    for (size_t index = 0; index < g_skin->def.elements.size(); ++index) {
        const SkinElement& e = g_skin->def.elements[index];
        if (!RevRangeAllows(e, revLimit) || !TopSpeedAllows(e, topSpeed)) {
            continue;   // for another kind of car (rev_limit_range, top_speed_range)
        }
        if ((reading.valid & e.requireBits) != e.requireBits) {
            continue;   // the car gives none of what this element needs (requires=boost on a car with no turbo)
        }
        if ((e.requireBits & g_hiddenGroups) != 0) {
            continue;   // the player hid this group with a hotkey
        }
        float value = 0.0f;
        switch (e.type) {
            case ElementType::Image:
                DrawImage(list, placement, e);
                break;
            case ElementType::Dial: {
                float lo = 0.0f, hi = 0.0f;
                if (!RangeOf(e, reading, revLimit, &lo, &hi)) break;
                if (ValueOf(reading, e, &value)) {
                    const bool twinNeedle = (e.source == Source::Boost && (reading.valid & kHasBoost2)) || e.source == Source::Boost2;
                    const float smoothMs = twinNeedle ? std::max(e.smoothMs, 250.0f) : e.smoothMs;   // the big turbo sweeps in, as it spools, rather than jumps
                    if (smoothMs > 0.0f && index < static_cast<size_t>(kMaxElements)) {
                        g_smoothed[index] = g_smoothedValid[index] ? SmoothToward(g_smoothed[index], value, dt, smoothMs) : value;
                        g_smoothedValid[index] = true;
                        value = g_smoothed[index];
                    }
                    DrawDial(list, placement, e, value, lo, hi);
                }
                break;
            }
            case ElementType::Digits:
                if (ValueOf(reading, e, &value)) DrawDigits(list, placement, e, value);
                break;
            case ElementType::Bar:
                if (e.autoRange && !(e.source == Source::Power && reading.maxPowerKw > e.minValue)) break;   // a power bar to the car's maximum, which is not known: no fill
                if (ValueOf(reading, e, &value)) DrawBar(list, placement, e, value, e.autoRange ? reading.maxPowerKw : e.maxValue);
                break;
            case ElementType::Zone:
                if ((reading.valid & kHasRpm) && (e.zoneFrom >= 0.0f || revLimit > 0.0f) && !(e.zoneStep > 0.0f && revLimit <= 0.0f) &&
                    !(e.autoRange && !(revLimit > 0.0f))) {
                    float rpm = -1.0f;
                    if (!ValueOf(reading, e, &rpm)) rpm = -1.0f;
                    DrawZone(list, placement, e, revLimit, e.autoRange ? AutoRpmMax(revLimit, e.autoRound, e.autoExtra) : e.maxValue, rpm);
                }
                break;
            case ElementType::Scale:
                if (e.source == Source::Boost) {
                    if (reading.valid & kHasBoost) DrawBoostScale(list, placement, e, static_cast<int>(index), reading);
                } else if (e.source == Source::Boost2) {
                    if (reading.valid & kHasBoost2) DrawSecondTurboScale(list, placement, e, static_cast<int>(index));
                } else if ((reading.valid & kHasRpm) && revLimit > 0.0f) {
                    DrawScale(list, placement, e, static_cast<int>(index), revLimit);
                }
                break;
            case ElementType::Tyres:
                DrawTyres(list, placement, e, reading);
                break;
            case ElementType::GDot:
                DrawGDot(list, placement, e, index, reading, dt);
                break;
            case ElementType::Arc: {
                float lo = 0.0f, hi = 0.0f;
                if (!RangeOf(e, reading, revLimit, &lo, &hi) || !ValueOf(reading, e, &value)) break;
                if (e.smoothMs > 0.0f && index < static_cast<size_t>(kMaxElements)) {
                    g_smoothed[index] = g_smoothedValid[index] ? SmoothToward(g_smoothed[index], value, dt, e.smoothMs) : value;
                    g_smoothedValid[index] = true;
                    value = g_smoothed[index];
                }
                DrawArc(list, placement, e, value, lo, hi);
                break;
            }
        }
    }
    if (!g_firstDrawLogged) {
        g_firstDrawLogged = true;
        Log("meters: the skin \"%s\" is on screen (%.0f%%, %zu elements)", g_skin->def.name.c_str(),
            static_cast<double>(g_settings.scalePercent), g_skin->def.elements.size());
    }
}

}  // namespace meters
