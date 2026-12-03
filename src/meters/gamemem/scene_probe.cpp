#include "scene_probe.h"

#include "memread.h"
#include "../../core/log.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace meters {
namespace gamemem {

namespace {

struct Word {
    const char* text;   // lower case
    bool wordStart;     // counts only where a word part starts (AtWordStart)
    int nameCap;        // names listed in the log at most (every one is counted)
};
constexpr int kWordCount = 5;
const Word kWords[kWordCount] = {
    {"rally", false, 200},
    {"lali", true, 100},   // 拉力 in pinyin; "HorizontalAlignment" holds "lali" too, hence word starts only
    {"wrc", false, 100},
    {"drift", false, 120},
    {"boost", false, 120},
};

constexpr size_t kLinePayload = 700;   // a log line holds about 1000 characters
constexpr int kMaxScenes = 16;
constexpr int kMaxGroups = 60;
constexpr int kMaxExamples = 3;
constexpr int kMaxListed = 8;          // worlds, and game mode / state objects

char Lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
bool IsLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// Position `i` of `text` starts a word part: the start, after something that is not a letter, or a capital letter
// ("TrackLaLi" yes; the "lAli" inside "HorizontalAlignment" no).
bool AtWordStart(const char* text, size_t i) {
    return i == 0 || !IsLetter(text[i - 1]) || (text[i] >= 'A' && text[i] <= 'Z');
}

double MsSince(const LARGE_INTEGER& start) {
    LARGE_INTEGER end, frequency;
    QueryPerformanceCounter(&end);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(end.QuadPart - start.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart);
}

// `label` and then `list` (names joined with ", "), in as many lines as it takes.
void LogList(const char* label, const std::string& list) {
    size_t at = 0;
    bool first = true;
    while (at < list.size()) {
        size_t end = at + kLinePayload;
        if (end >= list.size()) {
            end = list.size();
        } else {
            const size_t comma = list.rfind(", ", end);
            if (comma != std::string::npos && comma > at) end = comma;
        }
        Log("meters probe: %s%s: %.*s", label, first ? "" : " (continued)", static_cast<int>(end - at), list.c_str() + at);
        first = false;
        at = end;
        if (list.compare(at, 2, ", ") == 0) at += 2;
    }
}

std::string WordsOf(unsigned bits) {
    std::string s;
    for (int w = 0; w < kWordCount; ++w) {
        if (!(bits & (1u << w))) continue;
        if (!s.empty()) s += ", ";
        s += kWords[w].text;
    }
    return s;
}

// ---- the name pool -----------------------------------------------------------------------------------------------

struct NameCollect {
    std::string lists[kWordCount];
    int counts[kWordCount] = {};
    int listed[kWordCount] = {};
    int total = 0;
};

bool CollectName(void* context, uint32_t, const char* name) {
    NameCollect* c = static_cast<NameCollect*>(context);
    ++c->total;
    for (int w = 0; w < kWordCount; ++w) {
        if (!ProbeWordIn(name, w)) continue;
        ++c->counts[w];
        if (c->listed[w] >= kWords[w].nameCap) continue;
        if (!c->lists[w].empty()) c->lists[w] += ", ";
        c->lists[w] += name;
        ++c->listed[w];
    }
    return true;
}

// ---- the scene ---------------------------------------------------------------------------------------------------

enum : uint8_t { kWorld = 1, kLevel = 2, kModeOrState = 4 };

struct ClassFacts {
    uint8_t kind = 0;
    unsigned words = 0;   // bit w: the class's own name holds probe word w
    std::string name;
    std::string chain;    // game mode and game state classes: the class and its super classes, "A > B > C"
};

struct Group {
    std::string className;
    unsigned words = 0;
    int count = 0;
    std::string examples;
    int exampleCount = 0;
};

struct SceneScan {
    const UeReader* ue = nullptr;
    std::unordered_map<uintptr_t, ClassFacts> classes;
    int objects = 0, levels = 0, worlds = 0, modes = 0, matched = 0, ungrouped = 0;
    std::vector<std::string> worldLines, modeLines;
    std::vector<Group> groups;
};

std::string NameOrQuestion(const UeReader& ue, uintptr_t object) {
    char name[256];
    return object != 0 && ue.ObjectName(object, name, sizeof(name)) ? std::string(name) : std::string("?");
}

const ClassFacts& FactsOf(SceneScan* s, uintptr_t cls) {
    const auto known = s->classes.find(cls);
    if (known != s->classes.end()) return known->second;
    ClassFacts f;
    f.name = NameOrQuestion(*s->ue, cls);
    if (f.name == "World") f.kind |= kWorld;
    if (f.name == "Level") f.kind |= kLevel;
    for (int w = 0; w < kWordCount; ++w) {
        if (ProbeWordIn(f.name.c_str(), w)) f.words |= 1u << w;
    }
    // A game mode or a game state derives from the engine's GameModeBase or GameStateBase.
    std::string chain;
    uintptr_t c = cls;
    for (int depth = 0; c != 0 && depth < 24; ++depth) {
        char name[256];
        if (!s->ue->ObjectName(c, name, sizeof(name))) break;
        if (std::strcmp(name, "GameModeBase") == 0 || std::strcmp(name, "GameStateBase") == 0) f.kind |= kModeOrState;
        if (depth < 8) {
            if (!chain.empty()) chain += " > ";
            chain += name;
        }
        c = s->ue->SuperOf(c);
    }
    if (f.kind & kModeOrState) f.chain = chain;
    return s->classes.emplace(cls, std::move(f)).first->second;
}

bool SceneVisit(void* context, uintptr_t object, uint32_t) {
    SceneScan* s = static_cast<SceneScan*>(context);
    ++s->objects;
    char name[256];
    if (!s->ue->ObjectName(object, name, sizeof(name))) return true;
    if (std::strncmp(name, "Default__", 9) == 0) return true;   // a class's default object: not part of the scene
    const uintptr_t cls = s->ue->ClassOf(object);
    if (cls == 0) return true;
    const ClassFacts& f = FactsOf(s, cls);
    if (f.kind & kWorld) {
        ++s->worlds;
        if (static_cast<int>(s->worldLines.size()) < kMaxListed) {
            s->worldLines.push_back("world \"" + std::string(name) + "\" in the package \"" + NameOrQuestion(*s->ue, s->ue->OuterOf(object)) + "\"");
        }
    }
    if (f.kind & kLevel) ++s->levels;
    if (f.kind & kModeOrState) {
        ++s->modes;
        if (static_cast<int>(s->modeLines.size()) < kMaxListed) s->modeLines.push_back("\"" + std::string(name) + "\", class " + f.chain);
    }
    unsigned words = f.words;
    for (int w = 0; w < kWordCount; ++w) {
        if (ProbeWordIn(name, w)) words |= 1u << w;
    }
    if (words == 0) return true;
    ++s->matched;
    Group* group = nullptr;
    for (Group& g : s->groups) {
        if (g.className == f.name) {
            group = &g;
            break;
        }
    }
    if (!group) {
        if (static_cast<int>(s->groups.size()) >= kMaxGroups) {
            ++s->ungrouped;
            return true;
        }
        s->groups.emplace_back();
        group = &s->groups.back();
        group->className = f.name;
    }
    group->words |= words;
    ++group->count;
    if (group->exampleCount < kMaxExamples) {
        if (!group->examples.empty()) group->examples += ", ";
        group->examples += name;
        group->examples += " (in ";
        group->examples += NameOrQuestion(*s->ue, s->ue->OuterOf(object));
        group->examples += ")";
        ++group->exampleCount;
    }
    return true;
}

}  // namespace

bool ProbeWordIn(const char* text, int word) {
    if (word < 0 || word >= kWordCount || !text) return false;
    const Word& w = kWords[word];
    for (size_t i = 0; text[i]; ++i) {
        size_t k = 0;
        while (w.text[k] && text[i + k] && Lower(text[i + k]) == w.text[k]) ++k;
        if (!w.text[k] && (!w.wordStart || AtWordStart(text, i))) return true;
    }
    return false;
}

void LogProbeNames(const UeReader& ue) {
    static bool done = false;
    if (done || !ue.Ready()) return;
    done = true;
    LARGE_INTEGER start;
    QueryPerformanceCounter(&start);
    NameCollect c;
    ue.ForEachName(&CollectName, &c);
    Log("meters probe: the name table holds %d names (read in %.1f ms); the names with the probe's words follow (to learn how a rally stage can be told apart)",
        c.total, MsSince(start));
    for (int w = 0; w < kWordCount; ++w) {
        char label[160];
        snprintf(label, sizeof(label), "names with \"%s\": %d%s", kWords[w].text, c.counts[w],
                 c.counts[w] > c.listed[w] ? ", the first ones listed" : "");
        if (c.counts[w] == 0) {
            Log("meters probe: %s", label);
        } else {
            LogList(label, c.lists[w]);
        }
    }
}

void LogScene(const UeReader& ue) {
    static int scenes = 0;
    if (scenes >= kMaxScenes || !ue.Ready()) return;
    ++scenes;
    LARGE_INTEGER start;
    QueryPerformanceCounter(&start);
    SceneScan s;
    s.ue = &ue;
    ue.ForEachObject(&SceneVisit, &s);
    Log("meters probe: scene %d of at most %d: %d objects looked at in %.1f ms; %d world%s, %d level%s, %d game mode or state object%s, %d object%s with the probe's words",
        scenes, kMaxScenes, s.objects, MsSince(start), s.worlds, s.worlds == 1 ? "" : "s", s.levels, s.levels == 1 ? "" : "s", s.modes, s.modes == 1 ? "" : "s",
        s.matched, s.matched == 1 ? "" : "s");
    for (const std::string& line : s.worldLines) Log("meters probe: %s", line.c_str());
    for (const std::string& line : s.modeLines) Log("meters probe: game mode or state %s", line.c_str());
    for (const Group& g : s.groups) {
        const std::string words = WordsOf(g.words);
        Log("meters probe: class \"%s\" (%s): %d object%s, e.g. %s", g.className.c_str(), words.c_str(), g.count, g.count == 1 ? "" : "s", g.examples.c_str());
    }
    if (s.ungrouped > 0) Log("meters probe: %d more object%s with the probe's words in other classes (not listed)", s.ungrouped, s.ungrouped == 1 ? "" : "s");
}

}  // namespace gamemem
}  // namespace meters
