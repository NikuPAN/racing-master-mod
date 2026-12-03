#pragma once

// What the game's tables say about the event being driven: a probe that only writes to the log, to learn how a rally stage can be told
// apart from the other events (the owner, 2026-12-03: "show real push numbers in rally mode, if you can ever detect rally mode, otherwise
// engine power"). Nothing here changes what the skin shows. Read only, like the rest of src/meters/gamemem; the car thread only (each call
// sweeps a whole table: a few milliseconds).
//
// docs/agent-notes/meters-rally.md says what the owner's run must show and what each answer would mean.

#include "ue_reader.h"

namespace meters {
namespace gamemem {

// Once per game run: every name in the name pool that holds one of the probe's words ("rally"; "lali", rally in pinyin, only where a word
// part starts; "wrc"; "drift"; "boost"), a few log lines per word with the count.
void LogProbeNames(const UeReader& ue);

// At the start of a drive: the worlds loaded (each with its package, the map's path), the game mode and game state objects with their class
// chains, and every object whose name or class holds a probe word, grouped by class. At most 16 times per game run.
void LogScene(const UeReader& ue);

// For the tests: does `text` hold probe word `word` (0 rally, 1 lali, 2 wrc, 3 drift, 4 boost) under the probe's matching rules?
bool ProbeWordIn(const char* text, int word);

}  // namespace gamemem
}  // namespace meters
