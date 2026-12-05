#include "rpm_scale.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace meters {

namespace {

constexpr float kPi = 3.14159265358979f;

// The sizes of the marks, as shares of the picture's side (the sport face's: 320 px gave 13.6, 7.4 and 4.8 px long ticks).
constexpr float kMajorLen = 0.0425f, kMajorWidth = 0.011f;
constexpr float kMidLen = 0.023f, kMidWidth = 0.0065f;
constexpr float kMinorLen = 0.015f, kMinorWidth = 0.005f;
constexpr float kNumberGap = 0.012f;
constexpr float kDefaultRadius = 0.46f;
constexpr float kRedExtraWidth = 0.9f;    // pixels: the red copy of a tick is a little wider than the white one under it
constexpr float kLowTickScale = 0.6f;     // ticks in the squeezed first part are this much shorter and thinner
constexpr float kLowNumberScale = 0.55f;  // and their numbers this much smaller

// A picture being drawn: premultiplied RGBA as floats, so marks can be laid over each other in any order.
struct Canvas {
    int size = 0;
    std::vector<float> px;
    void Init(int s) {
        size = s;
        px.assign(static_cast<size_t>(s) * static_cast<size_t>(s) * 4, 0.0f);
    }
    void Over(int x, int y, float r, float g, float b, float a) {
        if (x < 0 || y < 0 || x >= size || y >= size || a <= 0.0f) return;
        float* d = &px[(static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4];
        const float k = 1.0f - a;
        d[0] = r * a + d[0] * k;
        d[1] = g * a + d[1] * k;
        d[2] = b * a + d[2] * k;
        d[3] = a + d[3] * k;
    }
};

struct Colour {
    float r, g, b;
};
Colour Make(uint8_t r, uint8_t g, uint8_t b) {
    return Colour{r / 255.0f, g / 255.0f, b / 255.0f};
}
Colour Scaled(Colour c, float k) {
    return Colour{c.r * k, c.g * k, c.b * k};
}

// A tick: a rectangle from `r0` to `r1` away from the centre along (dx, dy), `halfWidth` to either side, with 4x4 samples a pixel.
void DrawTick(Canvas* canvas, float cx, float cy, float dx, float dy, float r0, float r1, float halfWidth, Colour colour) {
    const float nx = -dy, ny = dx;
    float minX = 1.0e9f, minY = 1.0e9f, maxX = -1.0e9f, maxY = -1.0e9f;
    const float ts[2] = {r0, r1};
    const float ss[2] = {-halfWidth, halfWidth};
    for (const float t : ts) {
        for (const float s : ss) {
            const float x = cx + dx * t + nx * s, y = cy + dy * t + ny * s;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    }
    const int x0 = std::max(0, static_cast<int>(std::floor(minX))), x1 = std::min(canvas->size - 1, static_cast<int>(std::ceil(maxX)));
    const int y0 = std::max(0, static_cast<int>(std::floor(minY))), y1 = std::min(canvas->size - 1, static_cast<int>(std::ceil(maxY)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            int inside = 0;
            for (int j = 0; j < 4; ++j) {
                for (int i = 0; i < 4; ++i) {
                    const float vx = static_cast<float>(x) + (static_cast<float>(i) + 0.5f) * 0.25f - cx;
                    const float vy = static_cast<float>(y) + (static_cast<float>(j) + 0.5f) * 0.25f - cy;
                    const float t = vx * dx + vy * dy;
                    const float s = vx * nx + vy * ny;
                    if (t >= r0 && t <= r1 && s >= -halfWidth && s <= halfWidth) ++inside;
                }
            }
            if (inside > 0) canvas->Over(x, y, colour.r, colour.g, colour.b, static_cast<float>(inside) / 16.0f);
        }
    }
}

// The glyphs' alpha, with the rows that hold ink (over every digit), found once.
struct Glyphs {
    const GlyphAtlas* atlas = nullptr;
    int inkTop = 0, inkBottom = -1;   // rows of a cell that hold ink in any digit

    bool Init(const GlyphAtlas& a) {
        atlas = &a;
        inkTop = a.cellHeight;
        inkBottom = -1;
        for (int digit = 0; digit < 10; ++digit) {
            for (int y = 0; y < a.cellHeight; ++y) {
                for (int x = 0; x < a.cellWidth; ++x) {
                    if (Alpha(digit, x, y) > 16) {
                        inkTop = std::min(inkTop, y);
                        inkBottom = std::max(inkBottom, y);
                    }
                }
            }
        }
        return inkBottom >= inkTop;
    }
    int Alpha(int digit, int x, int y) const {
        if (x < 0 || y < 0 || x >= atlas->cellWidth || y >= atlas->cellHeight) return 0;
        return atlas->rgba[(static_cast<size_t>(y) * static_cast<size_t>(atlas->width) + static_cast<size_t>(digit * atlas->cellWidth + x)) * 4 + 3];
    }
    // Bilinear, so a glyph can be laid down a fraction of a pixel to the side (the red numbers' slightly bolder copy).
    float AlphaAt(int digit, float x, float y) const {
        const float sx = x - 0.5f, sy = y - 0.5f;
        const int x0 = static_cast<int>(std::floor(sx)), y0 = static_cast<int>(std::floor(sy));
        const float fx = sx - static_cast<float>(x0), fy = sy - static_cast<float>(y0);
        const float a = static_cast<float>(Alpha(digit, x0, y0)), b = static_cast<float>(Alpha(digit, x0 + 1, y0));
        const float c = static_cast<float>(Alpha(digit, x0, y0 + 1)), d = static_cast<float>(Alpha(digit, x0 + 1, y0 + 1));
        return ((a * (1.0f - fx) + b * fx) * (1.0f - fy) + (c * (1.0f - fx) + d * fx) * fy) / 255.0f;
    }
    int InkHeight() const { return inkBottom - inkTop + 1; }
};

// One number: its digits side by side, `centreX/Y` the middle of the ink. `shiftX/Y` moves the whole number by a fraction of a pixel.
constexpr float kDotAdvance = 0.45f;   // the decimal point takes this share of a digit's width

// The glyph cell of a character (0 to 9, or 10 for a decimal point), -1 for any other.
int CellOf(char c, const GlyphAtlas& a) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c == '.' && a.width >= a.cellWidth * 11) return 10;
    return -1;
}

constexpr float kMinusAdvance = 0.7f;   // a minus sign takes this share of a digit's width (drawn by the mod: the atlas has no minus)

float TextWidth(const char* text, const GlyphAtlas& a, float scale) {
    float width = 0.0f;
    for (const char* c = text; *c; ++c) {
        if (*c == '-') {
            width += static_cast<float>(a.cellWidth) * scale * kMinusAdvance;
            continue;
        }
        if (CellOf(*c, a) < 0) continue;
        width += static_cast<float>(a.cellWidth) * scale * (*c == '.' ? kDotAdvance : 1.0f);
    }
    return width;
}

// One string of digits (and a decimal point), the middle of its ink at (centreX, centreY); a decimal point is narrow, so "1.5" reads as one number.
void DrawText(Canvas* canvas, const Glyphs& glyphs, const char* text, float centreX, float centreY, float shiftX, float shiftY, Colour colour,
              float scale = 1.0f) {
    const GlyphAtlas& a = *glyphs.atlas;
    const float cellW = static_cast<float>(a.cellWidth) * scale, cellH = static_cast<float>(a.cellHeight) * scale;
    const float totalWidth = TextWidth(text, a, scale);
    const int originX = static_cast<int>(std::lround(centreX - totalWidth * 0.5f));
    const int originY = static_cast<int>(std::lround(centreY - (static_cast<float>(glyphs.inkTop + glyphs.inkBottom) + 1.0f) * 0.5f * scale));
    float cursor = 0.0f;
    for (const char* c = text; *c; ++c) {
        if (*c == '-') {
            // A bar as wide as half a digit at the middle of the ink, about as thick as a digit's stroke; its edges are blended.
            const float advance = cellW * kMinusAdvance;
            const float x0 = static_cast<float>(originX) + cursor + advance * 0.15f + shiftX, x1 = x0 + advance * 0.6f;
            const float middle = static_cast<float>(originY) + (static_cast<float>(glyphs.inkTop + glyphs.inkBottom) + 1.0f) * 0.5f * scale + shiftY;
            const float half = std::max(0.75f, static_cast<float>(glyphs.InkHeight()) * scale * 0.07f);
            const float y0 = middle - half, y1 = middle + half;
            for (int y = static_cast<int>(std::floor(y0)); y <= static_cast<int>(std::floor(y1)); ++y) {
                const float cy = std::min(y1, static_cast<float>(y + 1)) - std::max(y0, static_cast<float>(y));
                for (int x = static_cast<int>(std::floor(x0)); x <= static_cast<int>(std::floor(x1)); ++x) {
                    const float cx = std::min(x1, static_cast<float>(x + 1)) - std::max(x0, static_cast<float>(x));
                    if (cx > 0.0f && cy > 0.0f) canvas->Over(x, y, colour.r, colour.g, colour.b, cx * cy);
                }
            }
            cursor += advance;
            continue;
        }
        const int digit = CellOf(*c, a);
        if (digit < 0) continue;
        const bool dot = *c == '.';
        const float advance = cellW * (dot ? kDotAdvance : 1.0f);
        const int left = originX + static_cast<int>(std::lround(cursor - (dot ? (cellW - advance) * 0.5f : 0.0f)));
        cursor += advance;
        const int w = static_cast<int>(std::ceil(cellW)), h = static_cast<int>(std::ceil(cellH));
        for (int y = originY - 1; y <= originY + h; ++y) {
            for (int x = left - 1; x <= left + w; ++x) {
                float alpha;
                if (scale >= 0.99f) {
                    alpha = glyphs.AlphaAt(digit, static_cast<float>(x - left) + 0.5f - shiftX, static_cast<float>(y - originY) + 0.5f - shiftY);
                } else {
                    // Smaller than the atlas: four samples a pixel, so the strokes stay even.
                    alpha = 0.0f;
                    for (int j = 0; j < 2; ++j) {
                        for (int k = 0; k < 2; ++k) {
                            const float u = (static_cast<float>(x - left) + 0.25f + 0.5f * static_cast<float>(k) - shiftX) / scale;
                            const float v = (static_cast<float>(y - originY) + 0.25f + 0.5f * static_cast<float>(j) - shiftY) / scale;
                            alpha += glyphs.AlphaAt(digit, u, v);
                        }
                    }
                    alpha *= 0.25f;
                }
                if (alpha > 0.0f) canvas->Over(x, y, colour.r, colour.g, colour.b, alpha);
            }
        }
    }
}

void DrawNumber(Canvas* canvas, const Glyphs& glyphs, int value, float centreX, float centreY, float shiftX, float shiftY, Colour colour,
                float scale = 1.0f) {
    char text[16];
    if (snprintf(text, sizeof(text), "%d", value) <= 0) return;
    DrawText(canvas, glyphs, text, centreX, centreY, shiftX, shiftY, colour, scale);
}

}  // namespace

float AutoRpmMax(float revLimitRpm, float round, float extra) {
    if (!(revLimitRpm > 0.0f) || !(round >= 1.0f)) return 0.0f;
    const float steps = std::floor(revLimitRpm / round + 0.5f);
    return std::max(steps, 1.0f) * round + extra;
}

ScaleMap MakeScaleMap(float maxRpm, float lowFraction, float lowShare, float above, int labelStep) {
    ScaleMap map;
    if (!(lowFraction > 0.0f && lowFraction < 1.0f) || !(lowShare > 0.0f && lowShare < 1.0f) || !(maxRpm > above) || labelStep < 1) return map;
    const float step = static_cast<float>(labelStep);
    float breakRpm = std::floor(lowFraction * maxRpm / step + 0.5f) * step;
    breakRpm = std::max(breakRpm, step);
    breakRpm = std::min(breakRpm, std::floor(maxRpm * 0.5f / step) * step);
    if (!(breakRpm >= step)) return map;
    map.breakRpm = breakRpm;
    map.lowShare = lowShare;
    return map;
}

float AngleForRpm(const ScaleMap& map, float rpm, float maxRpm, float minAngle, float maxAngle) {
    float t;
    if (map.breakRpm > 0.0f && map.breakRpm < maxRpm) {
        const float lowFraction = map.breakRpm / maxRpm;
        const float f = rpm / maxRpm;
        t = f <= lowFraction ? map.lowShare * f / lowFraction : map.lowShare + (1.0f - map.lowShare) * (f - lowFraction) / (1.0f - lowFraction);
    } else {
        t = rpm / maxRpm;
    }
    return minAngle + (maxAngle - minAngle) * t;
}

BoostMarks BoostMarksFor(float maxBoost) {
    BoostMarks m;
    if (!(maxBoost > 0.05f)) return m;
    m.end = maxBoost > 10.0f ? 10.0f : maxBoost;
    m.step = m.end / 4.0f;
    return m;
}

BoostMarks BoostMarksSecond(bool psi) {
    BoostMarks m;
    m.start = kSecondTurboOutBar;
    m.end = kSecondTurboInBar;
    m.step = 0.5f;
    if (psi) {
        m.start *= kPsiPerBar;
        m.end *= kPsiPerBar;
        m.step *= kPsiPerBar;
    }
    return m;
}

BoostMarks BoostMarksPsi(float maxBoost) {
    BoostMarks m = BoostMarksFor(maxBoost);
    m.end *= kPsiPerBar;
    m.step *= kPsiPerBar;
    return m;
}

float BoostEndBar(float maxBoost, bool /*psi*/) {
    return BoostMarksFor(maxBoost).end;
}

int FormatBoost(float value, char* out, size_t size, bool psi) {
    if (psi) return snprintf(out, size, "%.0f", std::floor(static_cast<double>(value) + 0.5));
    const double tenths = std::floor(static_cast<double>(value) * 10.0 + 0.5 + 1.0e-6);   // half up: 0.75 gives 0.8, 2.25 gives 2.3
    if (tenths == 0.0) return snprintf(out, size, "0");
    return snprintf(out, size, "%.1f", tenths / 10.0);
}

ScaleSteps StepsForRange(float maxRpm) {
    if (maxRpm <= 16000.0f) return ScaleSteps{1000, 500, 250};
    return ScaleSteps{2000, 1000, 500};
}

bool RenderScale(const ScaleStyle& style, float maxRpm, const GlyphAtlas& atlas, ScaleLayer layer, std::vector<uint8_t>* rgba) {
    if (style.size < 32 || style.size > 2048 || !(maxRpm >= 1000.0f) || maxRpm > 100000.0f || style.minAngle == style.maxAngle) return false;
    if (!atlas.rgba || atlas.cellWidth < 1 || atlas.cellHeight < 1 || atlas.width < atlas.cellWidth * 10 || atlas.height < atlas.cellHeight) return false;
    Glyphs glyphs;
    if (!glyphs.Init(atlas)) return false;

    Canvas canvas;
    canvas.Init(style.size);
    const float size = static_cast<float>(style.size);
    const float radius = style.radius > 0.0f ? style.radius : size * kDefaultRadius;
    const ScaleSteps steps = StepsForRange(maxRpm);
    const ScaleMap map = MakeScaleMap(maxRpm, style.lowFraction, style.lowShare, style.lowAbove, steps.label);
    const Colour tick = Make(style.tickR, style.tickG, style.tickB);
    const Colour red = Make(style.redR, style.redG, style.redB);
    const Colour number = Make(style.numberR, style.numberG, style.numberB);
    const bool ticks = layer != ScaleLayer::RedNumbers;
    const bool numbers = layer != ScaleLayer::RedTicks;
    const float extraWidth = layer == ScaleLayer::RedTicks ? kRedExtraWidth : 0.0f;

    const int last = static_cast<int>(std::floor(maxRpm / static_cast<float>(steps.minor) + 1.0e-4f));
    for (int i = 0; i <= last; ++i) {
        const int rpm = i * steps.minor;
        // The squeezed first part: only the long and middle ticks, shorter and thinner, with smaller numbers.
        const bool low = map.breakRpm > 0.0f && static_cast<float>(rpm) < map.breakRpm;
        if (low && rpm % steps.mid != 0) continue;
        const float angle = AngleForRpm(map, static_cast<float>(rpm), maxRpm, style.minAngle, style.maxAngle) * kPi / 180.0f;
        const float dx = std::sin(angle), dy = -std::cos(angle);
        float len, width;
        Colour colour;
        const bool major = rpm % steps.label == 0;
        if (major) {
            len = kMajorLen * size; width = kMajorWidth * size; colour = tick;
        } else if (rpm % steps.mid == 0) {
            len = kMidLen * size; width = kMidWidth * size; colour = Scaled(tick, 0.77f);
        } else {
            len = kMinorLen * size; width = kMinorWidth * size; colour = Scaled(tick, 0.60f);
        }
        if (low) {
            len *= kLowTickScale;
            width *= kLowTickScale;
        }
        if (ticks) {
            DrawTick(&canvas, style.centreX, style.centreY, dx, dy, radius - len, radius, (width + extraWidth) * 0.5f,
                     layer == ScaleLayer::Normal ? colour : red);
        }
        if (numbers && major) {
            // The number's middle sits inside the long tick, with a small gap, so that the number's edge facing the tick is `gap` from it.
            const int value = rpm / 1000;
            char text[16];
            const int digits = snprintf(text, sizeof(text), "%d", value);
            const float k = low ? kLowNumberScale : 1.0f;
            const float halfW = static_cast<float>(digits * atlas.cellWidth) * 0.5f * k, halfH = static_cast<float>(glyphs.InkHeight()) * 0.5f * k;
            const float reach = std::fabs(dx) * halfW + std::fabs(dy) * halfH;
            const float r = radius - (low ? kLowTickScale : 1.0f) * kMajorLen * size - kNumberGap * size - reach;
            const float cx = style.centreX + dx * r, cy = style.centreY + dy * r;
            if (layer == ScaleLayer::Normal) {
                DrawNumber(&canvas, glyphs, value, cx, cy, 0.0f, 0.0f, number, k);
            } else {
                // A little bolder than the white number under it, so no white edge shows round the red one.
                static const float kShifts[5][2] = {{0.0f, 0.0f}, {0.6f, 0.0f}, {-0.6f, 0.0f}, {0.0f, 0.6f}, {0.0f, -0.6f}};
                for (const auto& s : kShifts) DrawNumber(&canvas, glyphs, value, cx, cy, s[0], s[1], red, k);
            }
        }
    }

    rgba->assign(canvas.px.size(), 0);
    for (size_t i = 0; i + 3 < canvas.px.size(); i += 4) {
        const float a = std::min(1.0f, canvas.px[i + 3]);
        if (a <= 0.0f) continue;
        for (size_t k = 0; k < 3; ++k) {
            (*rgba)[i + k] = static_cast<uint8_t>(std::lround(std::min(1.0f, canvas.px[i + k] / a) * 255.0f));
        }
        (*rgba)[i + 3] = static_cast<uint8_t>(std::lround(a * 255.0f));
    }
    return true;
}

bool RenderBoostScale(const ScaleStyle& style, float maxBoost, const GlyphAtlas& atlas, std::vector<uint8_t>* rgba, bool psi) {
    return RenderBoostScale(style, psi ? BoostMarksPsi(maxBoost) : BoostMarksFor(maxBoost), atlas, rgba, psi);
}

bool RenderBoostScale(const ScaleStyle& style, const BoostMarks& marks, const GlyphAtlas& atlas, std::vector<uint8_t>* rgba, bool psi) {
    if (style.size < 32 || style.size > 2048 || !(marks.end > marks.start) || !(marks.step > 0.0f) || (marks.end - marks.start) / marks.step > 40.0f ||
        style.minAngle == style.maxAngle) {
        return false;
    }
    if (!atlas.rgba || atlas.cellWidth < 1 || atlas.cellHeight < 1 || atlas.width < atlas.cellWidth * 11 || atlas.height < atlas.cellHeight) return false;
    Glyphs glyphs;
    if (!glyphs.Init(atlas)) return false;

    Canvas canvas;
    canvas.Init(style.size);
    const float size = static_cast<float>(style.size);
    const float radius = style.radius > 0.0f ? style.radius : size * kDefaultRadius;
    const Colour tick = Make(style.tickR, style.tickG, style.tickB);
    const Colour number = Make(style.numberR, style.numberG, style.numberB);
    const float span = marks.end - marks.start;
    const int majors = static_cast<int>(std::lround(span / marks.step));
    auto angleOf = [&](float value) { return (style.minAngle + (style.maxAngle - style.minAngle) * (value - marks.start) / span) * kPi / 180.0f; };
    for (int i = 0; i <= majors; ++i) {
        const float value = marks.start + static_cast<float>(i) * marks.step;
        // The short ticks first (four between this number and the next), then the long tick and its number over them.
        if (i < majors) {
            for (int j = 1; j <= 4; ++j) {
                const float a = angleOf(value + marks.step * static_cast<float>(j) / 5.0f);
                DrawTick(&canvas, style.centreX, style.centreY, std::sin(a), -std::cos(a), radius - kMinorLen * size, radius, kMinorWidth * size * 0.5f, Scaled(tick, 0.60f));
            }
        }
        const float a = angleOf(value);
        const float dx = std::sin(a), dy = -std::cos(a);
        DrawTick(&canvas, style.centreX, style.centreY, dx, dy, radius - kMajorLen * size, radius, kMajorWidth * size * 0.5f, tick);
        char text[16];
        FormatBoost(value, text, sizeof(text), psi);
        const float halfW = TextWidth(text, atlas, 1.0f) * 0.5f, halfH = static_cast<float>(glyphs.InkHeight()) * 0.5f;
        const float reach = std::fabs(dx) * halfW + std::fabs(dy) * halfH;
        const float r = radius - kMajorLen * size - kNumberGap * size - reach;
        DrawText(&canvas, glyphs, text, style.centreX + dx * r, style.centreY + dy * r, 0.0f, 0.0f, number);
    }

    rgba->assign(canvas.px.size(), 0);
    for (size_t i = 0; i + 3 < canvas.px.size(); i += 4) {
        const float a = std::min(1.0f, canvas.px[i + 3]);
        if (a <= 0.0f) continue;
        for (size_t k = 0; k < 3; ++k) {
            (*rgba)[i + k] = static_cast<uint8_t>(std::lround(std::min(1.0f, canvas.px[i + k] / a) * 255.0f));
        }
        (*rgba)[i + 3] = static_cast<uint8_t>(std::lround(a * 255.0f));
    }
    return true;
}

}  // namespace meters
