#include "skin_draw.h"

#include "demo_source.h"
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
double g_fixedDemoSeconds = -1.0;              // the same
float g_smoothed[kMaxElements] = {};            // each smoothed dial's value as drawn (draw thread only)
bool g_smoothedValid[kMaxElements] = {};
long long g_lastDrawQpc = 0;
bool g_windowMode = false;                     // the skin has a window of its own: drawn at its top-left, no corner and margin

// ---- frame thread only ----------------------------------------------------------------------------------

LoadedSkin* g_skin = nullptr;                              // the skin on screen
ID3D11ShaderResourceView* g_views[kMaxPictures] = {};      // one per picture of g_skin, null when not made
ID3D11Device* g_device = nullptr;                          // the panel's device, not AddRef'd here
bool g_viewsReady = false;                                 // every picture of g_skin has its view
bool g_uploadFailedLogged = false;
bool g_firstDrawLogged = false;
ULONGLONG g_demoStart = 0;

void ReleaseViews() {
    for (int i = 0; i < kMaxPictures; ++i) {
        if (g_views[i]) {
            g_views[i]->Release();
            g_views[i] = nullptr;
        }
    }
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
        return true;
    }
    return g_channel && g_channel->Read(out);
}

// ---- drawing --------------------------------------------------------------------------------------------

ImTextureID TextureOf(int pictureIndex) {
    return static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(g_views[pictureIndex]));
}

float Clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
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
    const Picture& picture = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
    list->AddImage(TextureOf(e.pictureIndex), At(p, e.x, e.y), At(p, e.x + picture.width, e.y + picture.height));
}

void DrawDial(ImDrawList* list, const Placement& p, const SkinElement& e, float value) {
    if (e.pictureIndex >= 0) {
        DrawImage(list, p, e);
    }
    const Picture& needle = g_skin->pictures[static_cast<size_t>(e.needleIndex)];
    const float t = Clamp01((value - e.minValue) / (e.maxValue - e.minValue));
    const float angle = (e.minAngle + (e.maxAngle - e.minAngle) * t) * kPi / 180.0f;   // clockwise from up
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

void DrawBar(ImDrawList* list, const Placement& p, const SkinElement& e, float value) {
    const Picture& picture = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
    const float f = Clamp01((value - e.minValue) / (e.maxValue - e.minValue));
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

// The coloured end of a tachometer: an arc from `zoneWidth` rpm below the rev limit to the limit, on the scale of
// the dial it sits over (same value range and angles). Stroked along the middle of its thickness.
void DrawZone(ImDrawList* list, const Placement& p, const SkinElement& e, float limit) {
    // zone_step: from the multiple of that step just below the car's rev limit to the end of the scale (never narrower than one
    // step). zone_from: a fixed band up to the end of the scale. Otherwise the last zoneWidth rpm below the rev limit.
    float from, to;
    if (e.zoneStep > 0.0f) {
        from = std::floor(limit / e.zoneStep) * e.zoneStep;
        from = std::max(std::min(from, e.maxValue - e.zoneStep), e.minValue);
        to = e.maxValue;
    } else if (e.zoneFrom >= 0.0f) {
        from = std::max(e.zoneFrom, e.minValue);
        to = e.maxValue;
    } else {
        from = std::max(limit - e.zoneWidth, e.minValue);
        to = std::min(limit, e.maxValue);
    }
    if (!(to > from)) {
        return;
    }
    // Degrees clockwise from up, as the dial's; ImGui's arcs start from the right and grow clockwise on a screen
    // whose y points down, so up is -90 degrees. angleRaw goes on past the scale's ends (for a picture's sector).
    auto angleRaw = [&](float value) {
        const float t = (value - e.minValue) / (e.maxValue - e.minValue);
        return (e.minAngle + (e.maxAngle - e.minAngle) * t - 90.0f) * kPi / 180.0f;
    };
    auto angleOf = [&](float value) {
        const float t = Clamp01((value - e.minValue) / (e.maxValue - e.minValue));
        return (e.minAngle + (e.maxAngle - e.minAngle) * t - 90.0f) * kPi / 180.0f;
    };
    const float a0 = angleOf(from), a1 = angleOf(to);
    if (e.zoneArc) {
        const float middle = (e.radius - e.thickness * 0.5f) * p.scale;
        list->PathArcTo(At(p, e.centreX, e.centreY), middle, std::min(a0, a1), std::max(a0, a1), 48);
        list->PathStroke(IM_COL32(e.colourR, e.colourG, e.colourB, e.colourA), e.thickness * p.scale, ImDrawFlags_None);
    }
    if (e.pictureIndex >= 0) {
        // The picture's sector starts half a step before the first mark at or above the zone's start, so no number is cut in two.
        float pictureFrom = from;
        if (e.zoneSnap > 0.0f) {
            pictureFrom = std::max(std::ceil(from / e.zoneSnap - 0.001f) * e.zoneSnap - e.zoneSnap * 0.5f, e.minValue);
        }
        const float p0 = angleOf(pictureFrom);
        // And half a step past the zone's end (past the scale's own end for a zone that runs to it): the last number sits on the
        // scale's end angle, and would be cut in two there.
        const float pictureTo = e.zoneSnap > 0.0f ? to + e.zoneSnap * 0.5f : to;
        const float p1 = angleRaw(pictureTo);
        // The picture (numbers and ticks in the zone's colour) shows only inside the zone's sector: a fan of triangles from the dial's
        // centre, textured with the picture placed where the face is. The fan is longer than the picture; outside it the texture is clear.
        const Picture& art = g_skin->pictures[static_cast<size_t>(e.pictureIndex)];
        const ImVec2 origin = At(p, e.x, e.y);
        const float width = art.width * p.scale, height = art.height * p.scale;
        const ImVec2 centre = At(p, e.centreX, e.centreY);
        const float reach = std::sqrt(width * width + height * height);
        const float lo = std::min(p0, p1), hi = std::max(p0, p1);
        int segments = static_cast<int>(std::ceil((hi - lo) / (kPi / 36.0f)));
        if (segments < 1) segments = 1;
        const ImU32 white = IM_COL32(255, 255, 255, 255);
        auto uv = [&](const ImVec2& pos) { return ImVec2((pos.x - origin.x) / width, (pos.y - origin.y) / height); };
        list->PushTexture(TextureOf(e.pictureIndex));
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
        float value = 0.0f;
        switch (e.type) {
            case ElementType::Image:
                DrawImage(list, placement, e);
                break;
            case ElementType::Dial:
                if (ValueOf(reading, e, &value)) {
                    if (e.smoothMs > 0.0f && index < static_cast<size_t>(kMaxElements)) {
                        g_smoothed[index] = g_smoothedValid[index] ? SmoothToward(g_smoothed[index], value, dt, e.smoothMs) : value;
                        g_smoothedValid[index] = true;
                        value = g_smoothed[index];
                    }
                    DrawDial(list, placement, e, value);
                }
                break;
            case ElementType::Digits:
                if (ValueOf(reading, e, &value)) DrawDigits(list, placement, e, value);
                break;
            case ElementType::Bar:
                if (ValueOf(reading, e, &value)) DrawBar(list, placement, e, value);
                break;
            case ElementType::Zone:
                if ((reading.valid & kHasRpm) && (e.zoneFrom >= 0.0f || EffectiveRevLimit(reading) > 0.0f) &&
                    !(e.zoneStep > 0.0f && EffectiveRevLimit(reading) <= 0.0f)) {
                    DrawZone(list, placement, e, EffectiveRevLimit(reading));
                }
                break;
        }
    }
    if (!g_firstDrawLogged) {
        g_firstDrawLogged = true;
        Log("meters: the skin \"%s\" is on screen (%.0f%%, %zu elements)", g_skin->def.name.c_str(),
            static_cast<double>(g_settings.scalePercent), g_skin->def.elements.size());
    }
}

}  // namespace meters
