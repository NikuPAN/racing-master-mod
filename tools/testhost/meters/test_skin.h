#pragma once

// The pixel test skin (runs 49-52 of the suite): plain colours, so the test host can read the game's
// frame back and check exactly what the mod drew. meterstest.exe writes it
// (`meterstest.exe --write-test-skin <folder> good|bad`); testhost.exe reads the numbers below.
//
// Layout, in skin pixels (the skin is 400 x 300):
//   bg      0,0     400x300  dark blue          an image under everything
//   dial    face 0,0 200x200 grey; needle 8x90 red, pivot 4,90, centre 100,100, speed 0 to 240 km/h over
//           -120 to 120 degrees. The needle picture points straight up.
//   tacho   0,250   200x20   green bar growing right, rpm 0 to 1
//   vbar    360,150 20x100   yellow bar growing up, speed 0 to 240
//   speed   220,10  digits, 3 places, cells 10x16, spacing 2, speed
//   gear    220,60  digits, 1 place, same atlas, gear
//   rdial   a tachometer in rpm (unit=rpm, 0 to 9000 over -90 to 90 degrees), needle 6x40 magenta, pivot 3,40,
//           centre 290,170: its needle shows the bar's fill times the rev limit the run gives (8000)
//   rzone   the zone at the rev limit on that dial: cyan, radius 60, thickness 10, 1000 rpm long, ending at the limit
// The atlas has 12 cells (0 to 9, N, R); cell i is one flat colour, DigitColour(i), so a digit read
// from the frame is a colour, not a shape.

namespace testskin {

constexpr int kWidth = 400, kHeight = 300;
constexpr int kFaceSize = 200;
constexpr int kNeedleWidth = 8, kNeedleLength = 90;
constexpr int kCentreX = 100, kCentreY = 100;
constexpr int kTachoX = 0, kTachoY = 250, kTachoWidth = 200, kTachoHeight = 20;
constexpr int kVBarX = 360, kVBarY = 150, kVBarWidth = 20, kVBarHeight = 100;
constexpr int kSpeedX = 220, kSpeedY = 10, kGearX = 220, kGearY = 60;
constexpr int kCellWidth = 10, kCellHeight = 16, kCellSpacing = 2;
constexpr float kMaxSpeed = 240.0f;
constexpr float kMinAngle = -120.0f, kMaxAngle = 120.0f;
constexpr int kRDialX = 290, kRDialY = 170, kRNeedleWidth = 6, kRNeedleLength = 40;
constexpr float kRDialMax = 9000.0f, kRDialMinAngle = -90.0f, kRDialMaxAngle = 90.0f;
constexpr int kZoneRadius = 60, kZoneThickness = 10;
constexpr float kZoneWidth = 1000.0f;
constexpr unsigned kRevLimit = 8000;   // what the runs write as [meters] rev_limit

constexpr int kBgR = 20, kBgG = 30, kBgB = 60;
constexpr int kFaceR = 50, kFaceG = 50, kFaceB = 50;
constexpr int kNeedleR = 255, kNeedleG = 0, kNeedleB = 0;
constexpr int kTachoR = 0, kTachoG = 255, kTachoB = 0;
constexpr int kVBarR = 255, kVBarG = 255, kVBarB = 0;
constexpr int kRNeedleR = 255, kRNeedleG = 0, kRNeedleB = 255;
constexpr int kZoneR = 0, kZoneG = 255, kZoneB = 255;
// The bars are two-tone so that a test can tell the right part of the picture from the wrong one, and a
// clipped picture from a squashed one: the first 10 columns of the rpm bar and the last 10 rows of the
// speed bar (its bottom, where it starts to fill) have a colour of their own.
constexpr int kStrip = 10;
constexpr int kTachoStripR = 0, kTachoStripG = 128, kTachoStripB = 255;
constexpr int kVBarStripR = 255, kVBarStripG = 128, kVBarStripB = 0;

inline void DigitColour(int i, int* r, int* g, int* b) {
    *r = 20 + i * 20;
    *g = 255 - i * 15;
    *b = 40;
}

}  // namespace testskin
