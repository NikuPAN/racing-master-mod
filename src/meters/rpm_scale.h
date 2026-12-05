#pragma once

// The tachometer's scale made for any range (the owner, 2026-11-30): the ticks and the numbers of a dial, drawn into a picture by the CPU
// when the car's rev limit is known, instead of one pre-made picture per range. Pure code: no Direct3D, no files; the caller uploads the
// picture to the GPU once per range and reuses it, so the per-frame cost is the same as a skin picture's. Tested without a GPU
// (tools/testhost/meters/meterstest_rpm_scale.cpp). The look follows the sport skin's face: the sizes below are shares of the picture's side.

#include <cstdint>
#include <vector>

namespace meters {

// The gauge's full range in rpm for a car with this rev limit: the limit rounded to the nearest multiple of `round` (a half goes up), plus `extra`
// (the owner's rule, 2026-11-30: round to the nearest 1000 and add 1000, so 7300 gives 8000, 7500 gives 9000, 8600 gives 10000, 9000 gives 10000).
// Always at least 500 rpm above the limit for a round of 1000. 0 for an unknown limit.
float AutoRpmMax(float revLimitRpm, float round, float extra);

// A scale whose first part is squeezed, like a racing tachometer that gives its first few thousand rpm a small stretch of the dial (the owner,
// 2026-11-30: an electric motor has no torque to speak of at low rpm, so the first numbers are small and close together). Below `breakRpm` the
// dial's sweep takes only `lowShare` of its angle; above it the rest. breakRpm 0 = an ordinary even scale.
struct ScaleMap {
    float breakRpm = 0.0f;
    float lowShare = 0.0f;
};
// The squeeze for a gauge of `maxRpm`: only when maxRpm is above `above` and lowFraction and lowShare are given (both between 0 and 1). The
// break is `lowFraction` of the range, rounded to a multiple of `labelStep` (never below one step, never above half the range).
ScaleMap MakeScaleMap(float maxRpm, float lowFraction, float lowShare, float above, int labelStep);
// The angle in degrees (clockwise from straight up) of `rpm` on a gauge from 0 to `maxRpm` over `minAngle` to `maxAngle`. Past either end the
// nearest part carries on in a straight line.
float AngleForRpm(const ScaleMap& map, float rpm, float maxRpm, float minAngle, float maxAngle);

// How a range is divided, in rpm: a number every `label`, a longer tick every `mid`, a short one every `minor`. Up to 16000 a number
// every 1000 (the 24 numbers of the largest range would not fit on a 320 px dial otherwise: above that every 2000).
struct ScaleSteps {
    int label;
    int mid;
    int minor;
};
ScaleSteps StepsForRange(float maxRpm);

// The numbers of a boost gauge (the owner, 2026-12-02): always five, 0 and four equal steps up to the car's own maximum boost, each with one place after the
// decimal point (a 2.0 bar car reads 0 0.5 1.0 1.5 2.0; a 3.0 car 0 0.8 1.5 2.3 3.0, the 0.75 and 2.25 rounded to the nearest tenth). The ticks sit at the exact
// positions, only the printed numbers are rounded. `end` is the maximum itself (at most 10 bar) and `step` a quarter of it; `end` is 0 when the car has no usable maximum.
struct BoostMarks {
    float start = 0.0f;   // the first number (0, or below 0 on the second turbo's gauge)
    float end = 0.0f;
    float step = 0.0f;
};
BoostMarks BoostMarksFor(float maxBoost);
// The second turbo's gauge (the owner, 2026-12-05, the Supra A80): -0.5 to 2.0 bar with a number every 0.5 (-0.5 0 0.5 1.0 1.5 2.0), in psi
// -7 0 7 15 22 29. The game holds no pressure for the second turbo, only whether it is in: out reads as -0.5 bar and in as 2.0, what the owner
// read in the game's own display.
constexpr float kSecondTurboOutBar = -0.5f;
constexpr float kSecondTurboInBar = 2.0f;
BoostMarks BoostMarksSecond(bool psi);
// The same in psi (an option, [meters] boost_unit=psi): `end` and `step` in psi, printed as whole numbers (a 2.0 bar car is 29 psi: 0 7 15 22 29). 1 bar is 14.5038 psi.
constexpr float kPsiPerBar = 14.5038f;
BoostMarks BoostMarksPsi(float maxBoost);
// Where the gauge ends, in bar, whichever unit it is numbered in (the needle's range): the car's maximum.
float BoostEndBar(float maxBoost, bool psi);
// The label of a boost value: "0" for nothing, else rounded to the nearest tenth with one decimal ("0.5", "1.0", "2.3"), or in psi to a whole number. Returns the length.
int FormatBoost(float value, char* out, size_t size, bool psi = false);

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
    float lowFraction = 0.0f, lowShare = 0.0f, lowAbove = 0.0f;   // the squeezed first part (see MakeScaleMap); 0 = none
    uint8_t tickR = 248, tickG = 249, tickB = 252;      // the long ticks; the middle ones are 77 % of it, the short ones 60 %
    uint8_t numberR = 246, numberG = 247, numberB = 250;
    uint8_t redR = 235, redG = 70, redB = 60;
};

// Which marks a picture holds: the ordinary scale (all ticks and numbers), or only the ticks or only the numbers in the red colour
// (a skin shows those inside the red zone's sector on top of the ordinary scale).
enum class ScaleLayer { Normal, RedTicks, RedNumbers };

// size * size * 4 bytes, straight alpha, transparent where nothing is drawn. False when the style or the atlas cannot be used.
bool RenderScale(const ScaleStyle& style, float maxRpm, const GlyphAtlas& glyphs, ScaleLayer layer, std::vector<uint8_t>* rgba);

// The ticks and numbers of a boost gauge for a car with this maximum boost (BoostMarksFor), in the same picture form as RenderScale, ticks and numbers in the
// style's colours only (no red layers). The atlas holds the digits 0 to 9 and, as an 11th cell, the decimal point.
bool RenderBoostScale(const ScaleStyle& style, float maxBoost, const GlyphAtlas& glyphs, std::vector<uint8_t>* rgba, bool psi = false);
// The same for any marks (the second turbo's, which start below 0: a negative number gets a minus sign drawn by the mod, the atlas has none).
bool RenderBoostScale(const ScaleStyle& style, const BoostMarks& marks, const GlyphAtlas& glyphs, std::vector<uint8_t>* rgba, bool psi);

}  // namespace meters
