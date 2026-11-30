#pragma once

// The tachometer's scale made for any range (the owner, 2026-11-30): the ticks and the numbers of a dial, drawn into a picture by the CPU
// when the car's rev limit is known, instead of one pre-made picture per range. Pure code: no Direct3D, no files; the caller uploads the
// picture to the GPU once per range and reuses it, so the per-frame cost is the same as a skin picture's. Tested without a GPU
// (tools/testhost/meters/meterstest_rpm_scale.cpp). The look follows the sport skin's face: the sizes below are shares of the picture's side.

#include <cstdint>
#include <vector>

namespace meters {

// The gauge's full range in rpm for a car with this rev limit: the limit rounded up to a multiple of `round`, plus `extra`
// (the owner's rule, 2026-11-30: round up to 1000 and add 1000, so 6500 gives 8000, 7500 gives 9000, 8500 gives 10000).
// A limit up to 10 rpm above a multiple counts as that multiple (the game's own number is a float). 0 for an unknown limit.
float AutoRpmMax(float revLimitRpm, float round, float extra);

// How a range is divided, in rpm: a number every `label`, a longer tick every `mid`, a short one every `minor`. Up to 16000 a number
// every 1000 (the 24 numbers of the largest range would not fit on a 320 px dial otherwise: above that every 2000).
struct ScaleSteps {
    int label;
    int mid;
    int minor;
};
ScaleSteps StepsForRange(float maxRpm);

// The digits 0 to 9 in one row of equal cells (RGBA, straight alpha; only the alpha is used, the colour comes from the style).
struct GlyphAtlas {
    const uint8_t* rgba = nullptr;
    int width = 0, height = 0;
    int cellWidth = 0, cellHeight = 0;
};

struct ScaleStyle {
    int size = 320;                       // the picture is size x size pixels
    float centreX = 160.0f, centreY = 160.0f;
    float radius = 0.0f;                  // where the ticks end, outwards; 0 = 0.46 of the size
    float minAngle = -135.0f, maxAngle = 135.0f;   // degrees clockwise from straight up
    uint8_t tickR = 248, tickG = 249, tickB = 252;      // the long ticks; the middle ones are 77 % of it, the short ones 60 %
    uint8_t numberR = 246, numberG = 247, numberB = 250;
    uint8_t redR = 235, redG = 70, redB = 60;
};

// Which marks a picture holds: the ordinary scale (all ticks and numbers), or only the ticks or only the numbers in the red colour
// (a skin shows those inside the red zone's sector on top of the ordinary scale).
enum class ScaleLayer { Normal, RedTicks, RedNumbers };

// size * size * 4 bytes, straight alpha, transparent where nothing is drawn. False when the style or the atlas cannot be used.
bool RenderScale(const ScaleStyle& style, float maxRpm, const GlyphAtlas& glyphs, ScaleLayer layer, std::vector<uint8_t>* rgba);

}  // namespace meters
