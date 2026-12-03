#pragma once

// The flight recorder: a diagnostic for learning what else the game's car object holds (boost, tyre temperatures, suspension, G-force), switched
// on by `[meters] capture=1` and off by default (the owner, 2026-11-30: "turn on a diagnostic mode so you can start capture data").
//
// While a car is driven it writes, four times a second, fixed windows of the player's car memory (read only, guarded; nothing is written to the
// game and no game code runs) into one file per game run under %LOCALAPPDATA%\RacingMasterMod\capture\. The windows are the places the game's own
// code reads those numbers from, found by reading its getters offline (docs/agent-notes/meters-capture.md): the state block's engine region (boost
// and turbo fields sit near the rev limit), its velocity and axis vectors (the game's own lateral G is a dot product of two of them), the tyre array
// of the car object (four 64-byte entries, with the tyre temperature among them) and the car object's own head and physics part.
//
// The file is self-describing (a header lists every block's id, place and size) and is read by tools/analyze-capture.py. It holds no player name,
// no account and no file path; the car's numbers and raw memory only. At most 96 MB per run.

#include <cstdint>

namespace meters {
namespace gamemem {

struct CarSample;

// Opens the run's file (once). False when the folder or file cannot be made; the log says why.
bool RecorderOpen();

// One record: the time, the decoded numbers the skin uses, and the raw windows of `car` (the car object) and `core` (its state block).
// `shift` is CarFinder::LayoutShift(): the windows in the part of the state a game update moved (the engine region and after) are read that much
// further on. The file's header, written with the first record, lists every window where it was really read and the shift itself.
void RecorderWrite(uint64_t nowMs, uintptr_t car, uintptr_t core, int32_t shift, const CarSample& sample);

}  // namespace gamemem
}  // namespace meters
