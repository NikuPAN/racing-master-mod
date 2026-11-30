// The tachometer scale made for any range (src\meters\scale.h).
#include "meterstest.h"

#include "meters/rpm_scale.h"

#include <cmath>
#include <vector>

namespace mtr {

namespace {

// Ten glyph cells of 12x20 pixels, each a solid white block of 10x16 in the middle (rows 2 to 17): enough to see where a number lands.
std::vector<uint8_t> BlockAtlas(int cellW, int cellH, bool withInk) {
    std::vector<uint8_t> rgba(static_cast<size_t>(cellW) * 10 * static_cast<size_t>(cellH) * 4, 0);
    if (!withInk) return rgba;
    for (int digit = 0; digit < 10; ++digit) {
        for (int y = 2; y < cellH - 2; ++y) {
            for (int x = 1; x < cellW - 1; ++x) {
                uint8_t* p = &rgba[(static_cast<size_t>(y) * static_cast<size_t>(cellW * 10) + static_cast<size_t>(digit * cellW + x)) * 4];
                p[0] = p[1] = p[2] = p[3] = 255;
            }
        }
    }
    return rgba;
}

struct Picture {
    std::vector<uint8_t> rgba;
    int size = 0;
    int A(int x, int y) const { return rgba[(static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4 + 3]; }
    int R(int x, int y) const { return rgba[(static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4]; }
    int G(int x, int y) const { return rgba[(static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4 + 1]; }
    // The most opaque pixel in a (2n+1) square round (x, y).
    int MaxAround(int x, int y, int n) const {
        int best = 0;
        for (int j = y - n; j <= y + n; ++j) {
            for (int i = x - n; i <= x + n; ++i) {
                if (i >= 0 && j >= 0 && i < size && j < size && A(i, j) > best) best = A(i, j);
            }
        }
        return best;
    }
    // How many pixels with some ink lie between two distances from the middle.
    int InkInRing(float r0, float r1) const {
        int count = 0;
        const float c = static_cast<float>(size) * 0.5f;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float d = std::hypot(static_cast<float>(x) + 0.5f - c, static_cast<float>(y) + 0.5f - c);
                if (d >= r0 && d < r1 && A(x, y) > 40) ++count;
            }
        }
        return count;
    }
};

bool Render(float maxRpm, meters::ScaleLayer layer, Picture* out) {
    const std::vector<uint8_t> atlasPixels = BlockAtlas(12, 20, true);
    meters::GlyphAtlas atlas;
    atlas.rgba = atlasPixels.data();
    atlas.width = 120;
    atlas.height = 20;
    atlas.cellWidth = 12;
    atlas.cellHeight = 20;
    meters::ScaleStyle style;   // 320 px, ticks out to 147.2, -135 to 135 degrees
    out->size = style.size;
    return meters::RenderScale(style, maxRpm, atlas, layer, &out->rgba);
}

}  // namespace

void TestScale() {
    // The gauge's range from the car's rev limit: round up to 1000 and add 1000 (the owner, 2026-11-30).
    Check(meters::AutoRpmMax(6500.0f, 1000.0f, 1000.0f) == 8000.0f && meters::AutoRpmMax(7500.0f, 1000.0f, 1000.0f) == 9000.0f &&
              meters::AutoRpmMax(8500.0f, 1000.0f, 1000.0f) == 10000.0f && meters::AutoRpmMax(9500.0f, 1000.0f, 1000.0f) == 11000.0f,
          "scale: a car limited at 6500, 7500, 8500 and 9500 rpm gets a gauge to 8000, 9000, 10000 and 11000",
          "%g %g %g %g", meters::AutoRpmMax(6500.0f, 1000.0f, 1000.0f), meters::AutoRpmMax(7500.0f, 1000.0f, 1000.0f),
          meters::AutoRpmMax(8500.0f, 1000.0f, 1000.0f), meters::AutoRpmMax(9500.0f, 1000.0f, 1000.0f));
    Check(meters::AutoRpmMax(7000.0f, 1000.0f, 1000.0f) == 8000.0f && meters::AutoRpmMax(9000.0f, 1000.0f, 1000.0f) == 10000.0f &&
              meters::AutoRpmMax(7006.0f, 1000.0f, 1000.0f) == 8000.0f && meters::AutoRpmMax(7020.0f, 1000.0f, 1000.0f) == 9000.0f,
          "scale: a limit that is exactly a multiple of 1000 (or up to 10 rpm over, the game's number is a float) gets one step above it",
          "%g %g %g %g", meters::AutoRpmMax(7000.0f, 1000.0f, 1000.0f), meters::AutoRpmMax(9000.0f, 1000.0f, 1000.0f),
          meters::AutoRpmMax(7006.0f, 1000.0f, 1000.0f), meters::AutoRpmMax(7020.0f, 1000.0f, 1000.0f));
    Check(meters::AutoRpmMax(0.0f, 1000.0f, 1000.0f) == 0.0f && meters::AutoRpmMax(-5.0f, 1000.0f, 1000.0f) == 0.0f &&
              meters::AutoRpmMax(500.0f, 1000.0f, 1000.0f) == 2000.0f && meters::AutoRpmMax(7500.0f, 500.0f, 500.0f) == 8000.0f,
          "scale: an unknown limit gives no range; the rounding and the extra can be set (500 and 500 gives 8000 for 7500)");

    // How a range is divided.
    const meters::ScaleSteps small = meters::StepsForRange(9000.0f), edge = meters::StepsForRange(16000.0f), big = meters::StepsForRange(17000.0f);
    Check(small.label == 1000 && small.mid == 500 && small.minor == 250 && edge.label == 1000 && big.label == 2000 && big.mid == 1000 &&
              big.minor == 500,
          "scale: a number every 1000 rpm up to a gauge of 16000, every 2000 above it", "%d/%d/%d %d %d", small.label, small.mid, small.minor,
          edge.label, big.label);

    // The ordinary scale of a 9000 gauge.
    Picture normal;
    const bool made = Render(9000.0f, meters::ScaleLayer::Normal, &normal);
    Check(made && normal.rgba.size() == 320u * 320u * 4u, "scale: a 9000 rpm scale is made, 320 x 320 pixels, 4 bytes each");
    if (!made) return;
    // 0 rpm: -135 degrees, down and to the left; a long tick lies between radius 133.6 and 147.2 from the middle (160, 160).
    Check(normal.MaxAround(static_cast<int>(160.0f - 0.7071f * 140.0f), static_cast<int>(160.0f + 0.7071f * 140.0f), 1) > 200,
          "scale: the 0 rpm tick is where -135 degrees points");
    // 4500 rpm: straight up, a middle tick (radius 139.8 to 147.2).
    Check(normal.MaxAround(160, 160 - 143, 1) > 150, "scale: the tick for 4500 rpm is straight up");
    // 9000 rpm: +135 degrees, down and to the right.
    Check(normal.MaxAround(static_cast<int>(160.0f + 0.7071f * 140.0f), static_cast<int>(160.0f + 0.7071f * 140.0f), 1) > 200,
          "scale: the tick for 9000 rpm is where +135 degrees points");
    // Nothing between the middle and the numbers, nor outside the ticks.
    Check(normal.InkInRing(0.0f, 90.0f) == 0 && normal.InkInRing(148.5f, 230.0f) == 0, "scale: nothing is drawn near the middle or beyond the ticks");
    // The numbers: the 0 sits inside the 0 rpm tick (the block glyph is 10 x 16 pixels), about 118 pixels out.
    Check(normal.InkInRing(100.0f, 133.0f) > 200, "scale: numbers are drawn in the ring inside the ticks", "%d pixels", normal.InkInRing(100.0f, 133.0f));
    Check(normal.MaxAround(static_cast<int>(160.0f - 0.7071f * 118.0f), static_cast<int>(160.0f + 0.7071f * 118.0f), 8) > 200,
          "scale: the number 0 sits inside the 0 rpm tick");
    // Ticks are white-ish, numbers too.
    Check(normal.R(160, 160 - 143) > 100, "scale: the ticks are light");

    // The red layers.
    Picture redTicks, redNumbers;
    const bool madeRed = Render(9000.0f, meters::ScaleLayer::RedTicks, &redTicks) && Render(9000.0f, meters::ScaleLayer::RedNumbers, &redNumbers);
    Check(madeRed, "scale: the red layers are made");
    if (madeRed) {
        Check(redTicks.InkInRing(0.0f, 132.0f) == 0 && redTicks.InkInRing(132.0f, 148.5f) > 300,
              "scale: the red tick layer holds the ticks only, and no numbers", "inside %d, ticks %d", redTicks.InkInRing(0.0f, 132.0f),
              redTicks.InkInRing(132.0f, 148.5f));
        Check(redNumbers.InkInRing(133.0f, 230.0f) == 0 && redNumbers.InkInRing(100.0f, 133.0f) > 200,
              "scale: the red number layer holds the numbers only, and no ticks");
        const int x = static_cast<int>(160.0f + 0.7071f * 140.0f), y = static_cast<int>(160.0f + 0.7071f * 140.0f);
        Check(redTicks.A(x, y) > 200 && redTicks.R(x, y) > 200 && redTicks.G(x, y) < 110, "scale: the red layer is red (235, 70, 60)");
    }

    // A range above 16000 has numbers every 2000: fewer numbers, so less ink in the ring than the 9000 scale with ten.
    Picture wide;
    Check(Render(20000.0f, meters::ScaleLayer::RedNumbers, &wide) && wide.InkInRing(100.0f, 133.0f) > 100,
          "scale: a 20000 rpm scale is made, with its numbers every 2000");

    // What cannot be made.
    {
        const std::vector<uint8_t> pixels = BlockAtlas(12, 20, true);
        meters::GlyphAtlas atlas;
        atlas.rgba = pixels.data(); atlas.width = 120; atlas.height = 20; atlas.cellWidth = 12; atlas.cellHeight = 20;
        std::vector<uint8_t> out;
        meters::ScaleStyle style;
        const bool okNormal = meters::RenderScale(style, 9000.0f, atlas, meters::ScaleLayer::Normal, &out);
        meters::ScaleStyle tiny = style;
        tiny.size = 8;
        meters::ScaleStyle flat = style;
        flat.maxAngle = flat.minAngle;
        meters::GlyphAtlas narrow = atlas;
        narrow.width = 100;
        meters::GlyphAtlas none = atlas;
        none.rgba = nullptr;
        const std::vector<uint8_t> blank = BlockAtlas(12, 20, false);
        meters::GlyphAtlas empty = atlas;
        empty.rgba = blank.data();
        Check(okNormal && !meters::RenderScale(tiny, 9000.0f, atlas, meters::ScaleLayer::Normal, &out) &&
                  !meters::RenderScale(flat, 9000.0f, atlas, meters::ScaleLayer::Normal, &out) &&
                  !meters::RenderScale(style, 0.0f, atlas, meters::ScaleLayer::Normal, &out) &&
                  !meters::RenderScale(style, 9000.0f, narrow, meters::ScaleLayer::Normal, &out) &&
                  !meters::RenderScale(style, 9000.0f, none, meters::ScaleLayer::Normal, &out) &&
                  !meters::RenderScale(style, 9000.0f, empty, meters::ScaleLayer::Normal, &out),
              "scale: a tiny picture, equal angles, no range, a short atlas, no atlas and a glyph atlas without ink are refused");
    }
}

}  // namespace mtr
