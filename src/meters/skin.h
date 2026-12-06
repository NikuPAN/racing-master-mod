#pragma once

// A meter skin: a folder with skin.ini and PNG pictures, made by a person with an image editor and a
// text editor. This file is the data model and the loader's interface; skin_parse.cpp reads the
// text, skin_load.cpp reads the folder and the pictures. Drawing a loaded skin is the renderer's job
// (a later commit): nothing here touches Direct3D, so all of it is tested without a GPU.
//
// The format, by example (every key is explained in docs/agent-notes/meters-skins.md):
//
//   [skin]
//   name=Night drive
//   author=Someone
//   size=420x300                 ; the area the skin fills, in pixels at 100 %
//
//   [element.speed_dial]
//   type=dial                    ; image, dial, digits or bar
//   source=speed                 ; speed, rpm or gear
//   face=speed_face.png
//   at=0,0                       ; top-left of the face
//   needle=needle.png
//   pivot=12,150                 ; where the needle turns, in the needle picture
//   centre=150,150               ; where that point sits on the skin (default: the middle of the face)
//   min_value=0
//   max_value=300                ; km/h (or mph with unit=mph)
//   min_angle=-135               ; degrees clockwise from straight up
//   max_angle=135
//
// A skin only re-draws what the game already shows: the sources are the game's own speed, the
// game's tachometer fraction and the game's gear, and nothing else.
//
// Messages are for the person who made the skin: they name the line, the key and an example. A
// message that is "fatal" stops the skin from loading; a warning (a key that is not used, a picture
// that sticks out of the skin's area) lets it load.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace meters {

constexpr int kMaxElements = 64;
constexpr int kMaxPictureSide = 4096;                // pixels, either way
constexpr size_t kMaxSkinIniBytes = 64 * 1024;
constexpr size_t kMaxPictureFileBytes = 16u * 1024 * 1024;
constexpr size_t kMaxSkinPixelBytes = 64u * 1024 * 1024;   // all pictures together, as 8-bit RGBA

enum class ElementType { Image, Dial, Digits, Bar, Zone, Scale, Tyres, GDot, Arc };
// boost: the turbo's boost as a share of the car's maximum (0 to about 1); power: the engine's live power in kilowatts; torque: its live torque in newton metres.
// glat and gfwd: the size of the sideways and the forward-or-back G-force (always positive: the dot shows the direction); tyre_rl, tyre_rr, tyre_fl, tyre_fr: one tyre's
// temperature in degrees Celsius (rear left, rear right, front left, front right).
// boost2: the second turbo (a car with one, the Supra A80): with max_value=auto on a dial or a scale, -0.5 bar while it is out and 2.0 while it is in (rpm_scale.h);
// otherwise 0 or 1.
enum class Source { None, Speed, Rpm, Gear, Boost, Power, Torque, GLat, GFwd, TyreRL, TyreRR, TyreFL, TyreFR, Boost2 };
enum class SpeedUnit { Kph, Mph };

struct SkinElement {
    std::string id;                       // from [element.<id>]
    int line = 0;                         // the section's line in skin.ini (for messages)
    ElementType type = ElementType::Image;
    Source source = Source::None;         // dial, digits, bar
    SpeedUnit unit = SpeedUnit::Kph;      // when the source is speed
    // unit=rpm (source rpm): the value is the game's rpm bar fill times the rev limit the player gave
    // ([meters] rev_limit), in revolutions per minute, so a dial can carry real numbers (0 to 9, x1000).
    // Without it the value is the bar's 0-to-1 fraction. With unit=rpm and no rev limit the element is hidden.
    bool rpmUnits = false;
    float x = 0.0f, y = 0.0f;             // `at`: top-left on the skin (image, bar, digits, a dial's face)
    bool hasAt = false;

    // Pictures by file name (plain names inside the skin's folder), and by index into
    // LoadedSkin::pictures once loaded (-1 = none).
    std::string picture;                  // image, bar; the dial's face; the digits' atlas
    int pictureIndex = -1;
    std::string pictureAlt;               // image: `picture_psi=`, shown instead of `picture` when [meters] boost_unit=psi
    int pictureAltIndex = -1;
    std::string pictureExtra;             // bar: `picture_extra=`, shown instead of `picture` while the car's extra output is on (the Supra A80's x1.4
                                          // switch, `boost2` in the reading; the owner, 2026-12-06: the pro skin's power bar turns blue then)
    int pictureExtraIndex = -1;
    std::string needle;                   // dial
    int needleIndex = -1;

    // Dial: `smooth=80` (milliseconds) lets the needle follow the value with that time constant instead of jumping to it, so a shaking rpm (burning
    // the tyres before a start, the engine at the limiter) does not shake the needle (the owner, 2026-11-29). 0 = no smoothing.
    float smoothMs = 0.0f;
    float pivotX = 0.0f, pivotY = 0.0f;   // in the needle picture (default: its middle)
    bool hasPivot = false;
    float centreX = 0.0f, centreY = 0.0f; // on the skin (default: the middle of the face)
    bool hasCentre = false;
    float minAngle = 0.0f, maxAngle = 0.0f;   // degrees clockwise from straight up

    // Dial and bar: the value range the needle or the fill covers (km/h or mph for speed, 0 to 1 for
    // the tachometer's fraction).
    float minValue = 0.0f, maxValue = 1.0f;

    // Digits: a row of equal cells, 0 to 9 (and N, R for gear), `digits` of them shown right-aligned.
    int cellWidth = 0, cellHeight = 0;
    int digits = 0;
    bool leadingZeros = false;
    // `align=centre`: the digits shown (without leading zeros) sit in the middle of the `digits` places instead of at the right
    // end (the owner, 2026-11-29: a speed of 7 or 154 centred in its readout box).
    bool alignCentre = false;
    // `decimals=1`: that many of the `digits` places come after a decimal point (digits=2, decimals=1 shows 0.8 or 2.4). The atlas then has the decimal point as an
    // 11th cell after the digits 0 to 9 (the owner, 2026-12-01: live G-force numbers). 0 = whole numbers.
    int decimals = 0;
    float spacing = 0.0f;                 // extra pixels between two digits

    // Bar: grows to the right, or upwards.
    bool vertical = false;

    // Zone (a coloured arc on a tachometer, drawn from `zoneWidth` rpm below the rev limit up to the limit,
    // on the scale of the dial it sits over: the same min/max value and angles, `centre`, `radius`): an arc
    // `thickness` wide whose middle is at `radius - thickness / 2`.
    float radius = 0.0f, thickness = 0.0f;
    float zoneWidth = 1000.0f;            // rpm
    // `zone_from=8000`: the zone is fixed on the scale, from that value up to the dial's end, whatever the car's rev
    // limit (a warning band for serious over-revving). Negative = not given: the zone sits at the rev limit instead.
    float zoneFrom = -1.0f;
    // `zone_step=500`: the zone starts at the multiple of that many rpm just below the car's rev limit and runs to the end
    // of the dial's scale (the owner, 2026-11-29: a 7300 rpm limit on a 0-9000 dial gives 7000 to 9000). 0 = not given.
    float zoneStep = 0.0f;
    uint8_t colourR = 235, colourG = 70, colourB = 60, colourA = 255;
    // `zone_snap=1000`: the picture's sector starts half a step before the first multiple of that many rpm at or above the zone's
    // start (7000 on a 9000 dial with a step of 1000 gives 6500), so a number or tick at the start lies wholly inside the sector,
    // never cut in two, and the one before it wholly outside. 0 = the sector starts exactly where the zone does.
    float zoneSnap = 0.0f;
    // `zone_arc=0`: draw only the picture, not the coloured arc (a second zone element for the numbers, with a step of its own).
    bool zoneArc = true;
    // `zone_before=1000` (the owner, 2026-12-04): the zone is the band of that many rpm just below where it would otherwise start: with the
    // red zone's own keys (zone_step) it is a warning band ending where the red zone begins. 0 = not given.
    float zoneBefore = 0.0f;
    // `dash=10,7`: the arc is dashed, dashes and gaps of that many skin pixels along the arc. 0 = a solid arc.
    float dashOn = 0.0f, dashOff = 0.0f;
    // `lit_colour=FFD23C` (the owner, 2026-12-04): while the car's rpm is inside the zone, a solid arc in this colour, `lit_thickness` pixels
    // wide (default: `thickness`), over the zone's angles with its outer edge at `lit_radius` (default: `radius`, over the zone itself; the
    // owner's second look wanted it inside the dial, as his sketch had it), flashing `lit_blink` times a second (0 = steady), with a halo
    // `lit_glow` pixels wide around it (0 = none). A zone that runs to the end of the scale, or one with `lit_above=1`, stays lit above it.
    bool hasLit = false;
    uint8_t litR = 0, litG = 0, litB = 0, litA = 255;
    float litThickness = 0.0f;
    float litBlinkHz = 0.0f;
    float litRadius = 0.0f;
    float litGlow = 0.0f;
    bool litAbove = false;
    // A zone may also name a `picture` (with `at`, the same place and size as the dial's face): it is drawn only inside the zone's
    // sector, so a picture of the face's numbers and ticks in the zone's colour turns the ones beyond the zone's start red
    // (the owner, 2026-11-29). The picture is drawn after the zone's arc.

    // `max_value=auto` (a dial or a zone in rpm): the end of the scale is not written but follows the car (the owner, 2026-11-30): its rev limit
    // rounded to the nearest multiple of `auto_round` rpm (default 1000), plus `auto_extra` rpm (default 1000), so a car limited at 7300 gets a
    // gauge to 8000 and one limited at 7500 a gauge to 9000. A scale element (below) with the same keys draws the ticks and numbers for
    // that range. Hidden while the car's rev limit is not known.
    bool autoRange = false;
    float autoRound = 1000.0f, autoExtra = 1000.0f;
    // `low_part=0.28,0.14` and `low_part_above=16000` (a dial, zone or scale with max_value=auto, all three the same): the first 28 % of a gauge
    // whose last mark is above 16000 rpm takes only 14 % of the dial's sweep, with smaller ticks and numbers, like a racing tachometer for an
    // electric motor that has no torque to speak of at low rpm (the owner, 2026-11-30). See src/meters/rpm_scale.h (MakeScaleMap).
    float lowFraction = 0.0f, lowShare = 0.0f, lowAbove = 0.0f;

    // Scale (`type=scale`): the dial's ticks and numbers for the range the car gets, drawn by the mod into a picture of `size` x `size` pixels
    // at `at` (made once per range and reused; src/meters/rpm_scale.h). The numbers come from `atlas` (the digits 0 to 9 in one row of
    // `cell` sized cells; only its transparency is used), `tick_colour` and `number_colour` colour the ticks and numbers, and `colour` the red
    // zone, which starts at the multiple of `zone_step` rpm below the car's rev limit (the same rule as a zone element). `radius` is where
    // the ticks end (default 0.46 of the size), `centre` the middle of the dial (default the middle of the picture).
    int size = 0;
    uint8_t tickR = 248, tickG = 249, tickB = 252;
    uint8_t numberR = 246, numberG = 247, numberB = 250;

    // Any element: `requires=boost` (or tyres, g, power, several separated by commas): drawn only while the car gives that data. So a boost gauge
    // appears only on a car with a turbo (the game's own charge type is not 0), and the whole pro skin quietly drops what the car cannot tell.
    // `boost2`: the car has a second turbo (seen coming in on this car model since the game started; the Supra A80, 2026-12-05): the pro skin's second
    // boost gauge (source=boost2) shows only then.
    //
    // Arc (`type=arc`): a solid arc in `colour`, `thickness` pixels wide with its outer edge at `radius` around `centre`, from `min_angle` to the angle of
    // the value on a scale from `min_value` to `max_value` (`max_value=auto` with source=boost: the boost gauge's own end, the car's maximum boost).
    // It grows with the value, like a bar bent round a dial, and draws nothing at or below min_value.
    uint32_t requireBits = 0;

    // Tyres (`type=tyres`): the four tyres' temperatures as small squares coloured blue below `cold` degrees Celsius, green up to `hot`, red above
    // (the owner, 2026-11-30: 60 and 95). `cell=WxH` is one square, `spacing` the gap, `radius` rounds the corners, `layout=row` puts them in a line
    // (front left, front right, rear left, rear right) and `layout=grid` as seen from above (front row first). `at` is the top-left.
    // `spacing_x` and `spacing_y` give the gaps between columns and rows separately (the owner, 2026-12-01: tall rectangles laid out like a car's four wheels,
    // a wide gap between left and right, a narrow one between front and rear); each falls back to `spacing` when not given (negative here).
    float spacingX = -1.0f, spacingY = -1.0f;
    // `warm` (optional, the owner 2026-12-01: blue below 50, green 50 to 79, yellow 80 to 98, red from 99): a fourth band between green and red. Negative = none.
    float coldC = 60.0f, hotC = 95.0f, warmC = -1000.0f;
    bool tyresRow = true;
    uint8_t coldColour[3] = {60, 120, 220}, okColour[3] = {60, 180, 100}, hotColour[3] = {235, 70, 60}, warmColour[3] = {240, 200, 60};

    // G dot (`type=gdot`): a ring of `radius` pixels at `centre` and a dot of `dot` pixels that moves with the car's G-force, `max_g` g to the ring.
    // The dot shows the force the driver feels: out to the side in a corner, forward when braking. `flip_x` and `flip_y` turn it round; `smooth` is
    // the time constant of its movement in milliseconds, as for a needle. `colour` is the dot's, `ring_colour` the ring's.
    // `rings=1,3` (the owner, 2026-12-01: a 5 g meter with rings at 1, 3 and 5 g): faint inner rings at those g values (up to 4, each above 0 and below max_g);
    // none given (-1) = one ring at half of max_g, as before. A skin writes the numbers on its face picture itself.
    float maxG = 2.0f, dotRadius = 6.0f;
    float ringsG[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int ringCount = -1;
    bool flipX = false, flipY = false;
    uint8_t ringColour[3] = {150, 154, 166};

    // Any element: `rev_limit_range=MIN-MAX` (rpm). The element is drawn only while the car's own rev limit lies in
    // that range (both ends included), so one skin can carry a tachometer scale for each kind of car (0-9, 0-14,
    // 0-24 thousand rpm) and show the one that fits. With no limit known the element stays hidden.
    bool hasRevRange = false;
    float revRangeMin = 0.0f, revRangeMax = 0.0f;

    // Any element: `top_speed_range=MIN-MAX` (km/h). The element is drawn only while the car's top speed lies in that
    // range, so a skin can carry a speedometer scale for each kind of car (0-240 for rally cars, 0-320, 0-420).
    // When the game's own top speed for the car is not known the mod assumes 320, and 420 after seeing more than that.
    bool hasTopSpeedRange = false;
    float topSpeedMin = 0.0f, topSpeedMax = 0.0f;
};

// One step of the needle's smoothing: `current` moves toward `target` as an exponential with time constant `tauMs`, whatever the frame time.
inline float SmoothToward(float current, float target, float dtSeconds, float tauMs) {
    if (!(tauMs > 0.0f) || !(dtSeconds > 0.0f)) return tauMs > 0.0f ? current : target;
    const float a = 1.0f - std::exp(-dtSeconds * 1000.0f / tauMs);
    return current + (target - current) * a;
}

// Whether an element is shown for a car with this rev limit (0 = unknown). Elements without a range always are.
inline bool RevRangeAllows(const SkinElement& e, float revLimitRpm) {
    return !e.hasRevRange || (revLimitRpm > 0.0f && revLimitRpm >= e.revRangeMin && revLimitRpm <= e.revRangeMax);
}

// Whether an element is shown for a car with this top speed in km/h (never unknown: the caller supplies its guess).
inline bool TopSpeedAllows(const SkinElement& e, float topSpeedKph) {
    return !e.hasTopSpeedRange || (topSpeedKph >= e.topSpeedMin && topSpeedKph <= e.topSpeedMax);
}

struct SkinDef {
    std::string name;
    std::string author;
    int width = 0, height = 0;            // the skin's area in pixels at 100 %
    std::vector<SkinElement> elements;
};

struct SkinMessage {
    int line = 0;                         // 0 = about the file or the folder as a whole
    bool fatal = true;
    std::string text;                     // already complete, e.g. `line 12: "max_angle=abc" is not ...`
};

// Reads skin.ini's text (UTF-8, with or without a byte order mark, any line ending). `folderName`
// is the skin's name when [skin] has none. True when the skin may load (no fatal message); the
// messages (warnings too) are appended to *messages. *out is only meaningful when true.
bool ParseSkinText(const char* text, size_t size, const std::string& folderName, SkinDef* out,
                   std::vector<SkinMessage>* messages);

struct Picture {
    std::string file;
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;            // width * height * 4, straight (not premultiplied) alpha
};

struct LoadedSkin {
    SkinDef def;
    std::vector<Picture> pictures;
};

// Reads <folder>\skin.ini and every picture it names, checks the two against each other (a needle's
// pivot inside its picture, an atlas that is a whole number of cells wide, sizes and memory within
// the limits above) and fills in the defaults a drawing needs. True when the skin may be drawn.
// Worker or loader thread only: it reads files and allocates.
bool LoadSkinFolder(const std::wstring& folder, LoadedSkin* out, std::vector<SkinMessage>* messages);

// The names of the folders under `root` that hold a skin.ini, sorted. Empty when the root is missing.
std::vector<std::wstring> ListSkinFolders(const std::wstring& root);

// The text of the messages, one per line, for the log and the settings window.
std::string JoinMessages(const std::vector<SkinMessage>& messages);

}  // namespace meters
