// skin.ini: text in, SkinDef and messages out (skin.h has the format and the rules for messages).

#include "skin.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace meters {

namespace {

// ---- messages -----------------------------------------------------------------------------------

struct Sink {
    std::vector<SkinMessage>* messages = nullptr;
    bool fatal = false;

    void Add(int line, bool isFatal, const char* format, ...) {
        char body[640];
        va_list args;
        va_start(args, format);
        vsnprintf(body, sizeof(body), format, args);
        va_end(args);
        SkinMessage message;
        message.line = line;
        message.fatal = isFatal;
        char full[700];
        if (line > 0) {
            snprintf(full, sizeof(full), "skin.ini line %d: %s", line, body);
        } else {
            snprintf(full, sizeof(full), "skin.ini: %s", body);
        }
        message.text = full;
        if (messages) messages->push_back(message);
        if (isFatal) fatal = true;
    }
    void Fatal(int line, const char* format, ...) {
        char body[640];
        va_list args;
        va_start(args, format);
        vsnprintf(body, sizeof(body), format, args);
        va_end(args);
        Add(line, true, "%s", body);
    }
    void Warn(int line, const char* format, ...) {
        char body[640];
        va_list args;
        va_start(args, format);
        vsnprintf(body, sizeof(body), format, args);
        va_end(args);
        Add(line, false, "%s", body);
    }
};

// A value as it should appear in a message: short, and never longer than a line.
std::string Shown(const std::string& value) {
    if (value.size() <= 48) return value;
    return value.substr(0, 45) + "...";
}

// ---- small text helpers ---------------------------------------------------------------------------

std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

bool EqualsNoCase(const std::string& a, const char* b) {
    return Lower(a) == b;
}

// Only digits, one sign, one dot and an exponent: no "inf", "nan" or hexadecimal, which strtod
// would accept.
bool ParseFloat(const std::string& text, float* out) {
    if (text.empty() || text.size() > 24) return false;
    for (char c : text) {
        const bool ok = (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.' || c == 'e' || c == 'E';
        if (!ok) return false;
    }
    char* end = nullptr;
    const double value = strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(value) || std::fabs(value) > 1.0e6) return false;
    *out = static_cast<float>(value);
    return true;
}

bool ParseInt(const std::string& text, int* out) {
    float f = 0.0f;
    if (!ParseFloat(text, &f) || f != std::floor(f) || std::fabs(f) > 100000.0f) return false;
    *out = static_cast<int>(f);
    return true;
}

// "12,34" or "12, 34".
bool ParsePair(const std::string& text, float* a, float* b) {
    const size_t comma = text.find(',');
    if (comma == std::string::npos) return false;
    return ParseFloat(Trim(text.substr(0, comma)), a) && ParseFloat(Trim(text.substr(comma + 1)), b);
}

// "420x300".
bool ParseSize(const std::string& text, int* w, int* h) {
    size_t x = text.find('x');
    if (x == std::string::npos) x = text.find('X');
    if (x == std::string::npos) return false;
    return ParseInt(Trim(text.substr(0, x)), w) && ParseInt(Trim(text.substr(x + 1)), h);
}

// A picture is a plain file name inside the skin's folder: no folders, no drive, no "..", and PNG.
bool PlainPngName(const std::string& name) {
    if (name.empty() || name.size() > 96 || name[0] == '.') return false;
    for (char c : name) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' ||
            static_cast<unsigned char>(c) < 32) {
            return false;
        }
    }
    const std::string lower = Lower(name);
    return lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".png") == 0;
}

// ---- the file as sections of key=value lines --------------------------------------------------------

struct RawKey {
    std::string key;     // lower case
    std::string value;
    int line = 0;
};

struct RawSection {
    std::string name;    // as written, trimmed
    int line = 0;
    std::vector<RawKey> keys;
};

// A comment starts with ; or # at the start of a line, or after a space or tab inside it.
std::string StripComment(const std::string& line) {
    if (!line.empty() && (line[0] == ';' || line[0] == '#')) return std::string();
    for (size_t i = 1; i < line.size(); ++i) {
        if ((line[i] == ';' || line[i] == '#') && (line[i - 1] == ' ' || line[i - 1] == '\t')) {
            return line.substr(0, i);
        }
    }
    return line;
}

void SplitSections(const char* text, size_t size, std::vector<RawSection>* sections, Sink* sink) {
    size_t start = 0;
    if (size >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        start = 3;   // a byte order mark
    }
    int lineNumber = 0;
    bool beforeAnySectionWarned = false;
    size_t pos = start;
    while (pos <= size) {
        size_t end = pos;
        while (end < size && text[end] != '\n') ++end;
        ++lineNumber;
        std::string line = Trim(StripComment(Trim(std::string(text + pos, end - pos))));
        pos = end + 1;
        if (line.empty()) {
            if (end >= size) break;
            continue;
        }
        if (line[0] == '[') {
            const size_t close = line.find(']');
            if (close == std::string::npos) {
                sink->Fatal(lineNumber, "\"%s\" starts a section but has no closing ]. Write it like [skin] or "
                            "[element.speed_dial].", Shown(line).c_str());
            } else {
                RawSection section;
                section.name = Trim(line.substr(1, close - 1));
                section.line = lineNumber;
                sections->push_back(section);
            }
        } else {
            const size_t equals = line.find('=');
            if (equals == std::string::npos) {
                sink->Warn(lineNumber, "\"%s\" is not a key=value line and is ignored.", Shown(line).c_str());
            } else if (sections->empty()) {
                if (!beforeAnySectionWarned) {
                    beforeAnySectionWarned = true;
                    sink->Warn(lineNumber, "keys before the first [section] are ignored. Start with [skin].");
                }
            } else {
                RawKey key;
                key.key = Lower(Trim(line.substr(0, equals)));
                key.value = Trim(line.substr(equals + 1));
                key.line = lineNumber;
                sections->back().keys.push_back(key);
            }
        }
        if (end >= size) break;
    }
}

// ---- the [skin] section -----------------------------------------------------------------------------------

void InterpretSkin(const RawSection& section, SkinDef* def, bool* sizeSeen, Sink* sink) {
    for (const RawKey& k : section.keys) {
        if (k.key == "name") {
            def->name = k.value.substr(0, 60);
        } else if (k.key == "author") {
            def->author = k.value.substr(0, 60);
        } else if (k.key == "description") {
            // kept for people reading the file; nothing uses it
        } else if (k.key == "size") {
            int w = 0, h = 0;
            if (!ParseSize(k.value, &w, &h) || w < 16 || h < 16 || w > kMaxPictureSide || h > kMaxPictureSide) {
                sink->Fatal(k.line, "\"size=%s\" is not a width and height in pixels, each from 16 to %d. Write for "
                            "example size=420x300.", Shown(k.value).c_str(), kMaxPictureSide);
            } else {
                def->width = w;
                def->height = h;
                *sizeSeen = true;
            }
        } else {
            sink->Warn(k.line, "\"%s\" is not a key of [skin] and is ignored (the keys are name, author, description "
                       "and size).", Shown(k.key).c_str());
        }
    }
}

// ---- an [element.<id>] section ------------------------------------------------------------------------------

const char* const kImageKeys[] = {"type", "at", "picture", "picture_psi"};
const char* const kDialKeys[] = {"type", "source", "unit", "at", "face", "needle", "pivot", "centre", "center",
                                 "min_value", "max_value", "min_angle", "max_angle", "smooth", "auto_round", "auto_extra", "low_part", "low_part_above"};
const char* const kDigitsKeys[] = {"type", "source", "unit", "at", "atlas", "cell", "digits", "decimals", "leading_zeros", "spacing", "align"};
const char* const kBarKeys[] = {"type", "source", "unit", "at", "picture", "picture_extra", "min_value", "max_value", "direction"};
const char* const kZoneKeys[] = {"type", "source", "unit", "centre", "center", "radius", "thickness", "min_value", "max_value",
                                 "min_angle", "max_angle", "colour", "color", "zone_width", "zone_from", "zone_step", "zone_snap", "zone_arc", "picture", "at",
                                 "auto_round", "auto_extra", "low_part", "low_part_above", "zone_before", "dash", "lit_colour", "lit_color",
                                 "lit_thickness", "lit_blink", "lit_radius", "lit_glow", "lit_above"};
const char* const kTyresKeys[] = {"type", "at", "cell", "spacing", "spacing_x", "spacing_y", "layout", "cold", "warm", "hot", "cold_colour", "ok_colour", "warm_colour", "hot_colour", "radius"};
const char* const kGDotKeys[] = {"type", "centre", "center", "radius", "max_g", "rings", "dot", "colour", "color", "ring_colour", "flip_x", "flip_y", "smooth"};
const char* const kArcKeys[] = {"type", "source", "unit", "centre", "center", "radius", "thickness", "min_value", "max_value", "min_angle",
                                "max_angle", "colour", "color", "smooth"};
const char* const kScaleKeys[] = {"type", "source", "unit", "at", "size", "centre", "center", "atlas", "cell", "min_angle", "max_angle", "radius",
                                  "colour", "color", "tick_colour", "number_colour", "zone_step", "auto_round", "auto_extra", "low_part", "low_part_above"};

template <size_t N>
bool Contains(const char* const (&keys)[N], const std::string& key) {
    for (const char* k : keys) {
        if (key == k) return true;
    }
    return false;
}

bool KeyBelongsTo(ElementType type, const std::string& key) {
    if (key == "rev_limit_range" || key == "top_speed_range" || key == "requires") return true;   // any element
    switch (type) {
        case ElementType::Image: return Contains(kImageKeys, key);
        case ElementType::Dial: return Contains(kDialKeys, key);
        case ElementType::Digits: return Contains(kDigitsKeys, key);
        case ElementType::Bar: return Contains(kBarKeys, key);
        case ElementType::Zone: return Contains(kZoneKeys, key);
        case ElementType::Scale: return Contains(kScaleKeys, key);
        case ElementType::Tyres: return Contains(kTyresKeys, key);
        case ElementType::GDot: return Contains(kGDotKeys, key);
        case ElementType::Arc: return Contains(kArcKeys, key);
    }
    return false;
}

const char* TypeName(ElementType type) {
    switch (type) {
        case ElementType::Image: return "image";
        case ElementType::Dial: return "dial";
        case ElementType::Digits: return "digits";
        case ElementType::Bar: return "bar";
        case ElementType::Zone: return "zone";
        case ElementType::Scale: return "scale";
        case ElementType::Tyres: return "tyres";
        case ElementType::GDot: return "gdot";
        case ElementType::Arc: return "arc";
    }
    return "?";
}

// "EB463C" or "#EB463C", with two more digits for the alpha ("EB463CC0"). False when it is not that.
bool ParseColour(const std::string& text, uint8_t* r, uint8_t* g, uint8_t* b, uint8_t* a) {
    std::string hex = !text.empty() && text[0] == '#' ? text.substr(1) : text;
    if (hex.size() != 6 && hex.size() != 8) return false;
    unsigned value[4] = {0, 0, 0, 255};
    for (size_t i = 0; i < hex.size(); ++i) {
        const char c = hex[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
        else return false;
        value[i / 2] = (i % 2 == 0) ? digit * 16 : value[i / 2] + digit;
    }
    *r = static_cast<uint8_t>(value[0]);
    *g = static_cast<uint8_t>(value[1]);
    *b = static_cast<uint8_t>(value[2]);
    *a = static_cast<uint8_t>(value[3]);
    return true;
}

bool PlainId(const std::string& id) {
    if (id.empty() || id.size() > 40) return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

// One key whose value must be a picture file name; false (and a message) when it is not.
bool TakePicture(const RawKey& k, std::string* out, Sink* sink) {
    if (!PlainPngName(k.value)) {
        sink->Fatal(k.line, "\"%s=%s\" is not a picture file name. It must be a .png file in the skin's own folder, "
                    "written without any folder, for example %s=face.png.", k.key.c_str(), Shown(k.value).c_str(),
                    k.key.c_str());
        return false;
    }
    *out = k.value;
    return true;
}

bool TakeNumber(const RawKey& k, float* out, const char* example, Sink* sink) {
    if (!ParseFloat(k.value, out)) {
        sink->Fatal(k.line, "\"%s=%s\" is not a number. Write for example %s=%s.", k.key.c_str(), Shown(k.value).c_str(),
                    k.key.c_str(), example);
        return false;
    }
    return true;
}

bool TakePoint(const RawKey& k, float* x, float* y, Sink* sink) {
    if (!ParsePair(k.value, x, y)) {
        sink->Fatal(k.line, "\"%s=%s\" is not two numbers (across, down) in pixels. Write for example %s=150,150.",
                    k.key.c_str(), Shown(k.value).c_str(), k.key.c_str());
        return false;
    }
    return true;
}

void InterpretElement(const RawSection& section, const std::string& id, std::vector<SkinElement>* elements, Sink* sink) {
    // The type first: it says which keys belong.
    const RawKey* typeKey = nullptr;
    for (const RawKey& k : section.keys) {
        if (k.key == "type") typeKey = &k;
    }
    if (!typeKey) {
        sink->Fatal(section.line, "[element.%s] has no type. Add a line type=image, type=dial, type=digits, type=bar, "
                    "type=zone, type=scale, type=tyres or type=gdot.", id.c_str());
        return;
    }
    SkinElement e;
    e.id = id;
    e.line = section.line;
    if (EqualsNoCase(typeKey->value, "image")) e.type = ElementType::Image;
    else if (EqualsNoCase(typeKey->value, "dial")) e.type = ElementType::Dial;
    else if (EqualsNoCase(typeKey->value, "digits")) e.type = ElementType::Digits;
    else if (EqualsNoCase(typeKey->value, "bar")) e.type = ElementType::Bar;
    else if (EqualsNoCase(typeKey->value, "zone")) e.type = ElementType::Zone;
    else if (EqualsNoCase(typeKey->value, "scale")) e.type = ElementType::Scale;
    else if (EqualsNoCase(typeKey->value, "tyres") || EqualsNoCase(typeKey->value, "tires")) e.type = ElementType::Tyres;
    else if (EqualsNoCase(typeKey->value, "gdot")) e.type = ElementType::GDot;
    else if (EqualsNoCase(typeKey->value, "arc")) e.type = ElementType::Arc;
    else {
        sink->Fatal(typeKey->line, "\"type=%s\" is not a kind of element. Use image, dial, digits, bar, zone, scale, tyres, gdot or arc.",
                    Shown(typeKey->value).c_str());
        return;
    }

    bool sourceSeen = false, minAngleSeen = false, maxAngleSeen = false, maxValueSeen = false, digitsSeen = false;
    bool cellSeen = false, radiusSeen = false, thicknessSeen = false, sizeSeen = false;
    std::string unitText;   // read after the loop: what it may be depends on the source, which can come later
    int unitLine = 0;
    const bool before = sink->fatal;
    sink->fatal = false;   // this element's own flag; merged back at the end
    for (const RawKey& k : section.keys) {
        if (k.key == "type") continue;
        if (!KeyBelongsTo(e.type, k.key)) {
            sink->Warn(k.line, "\"%s\" is not used by %s %s element and is ignored.", Shown(k.key).c_str(),
                       (e.type == ElementType::Image || e.type == ElementType::Arc) ? "an" : "a", TypeName(e.type));
            continue;
        }
        if (k.key == "source") {
            sourceSeen = true;
            if (EqualsNoCase(k.value, "speed")) e.source = Source::Speed;
            else if (EqualsNoCase(k.value, "rpm")) e.source = Source::Rpm;
            else if (EqualsNoCase(k.value, "gear")) e.source = Source::Gear;
            else if (EqualsNoCase(k.value, "boost")) e.source = Source::Boost;
            else if (EqualsNoCase(k.value, "boost2")) e.source = Source::Boost2;
            else if (EqualsNoCase(k.value, "power")) e.source = Source::Power;
            else if (EqualsNoCase(k.value, "torque")) e.source = Source::Torque;
            else if (EqualsNoCase(k.value, "glat")) e.source = Source::GLat;
            else if (EqualsNoCase(k.value, "gfwd")) e.source = Source::GFwd;
            else if (EqualsNoCase(k.value, "tyre_rl") || EqualsNoCase(k.value, "tire_rl")) e.source = Source::TyreRL;
            else if (EqualsNoCase(k.value, "tyre_rr") || EqualsNoCase(k.value, "tire_rr")) e.source = Source::TyreRR;
            else if (EqualsNoCase(k.value, "tyre_fl") || EqualsNoCase(k.value, "tire_fl")) e.source = Source::TyreFL;
            else if (EqualsNoCase(k.value, "tyre_fr") || EqualsNoCase(k.value, "tire_fr")) e.source = Source::TyreFR;
            else sink->Fatal(k.line, "\"source=%s\" is not something the meters can show. Use speed, rpm, gear, boost, boost2, power, torque, glat, gfwd, tyre_rl, tyre_rr, tyre_fl or tyre_fr.", Shown(k.value).c_str());
        } else if (k.key == "unit") {
            unitText = k.value;
            unitLine = k.line;
        } else if (k.key == "radius") {
            if (TakeNumber(k, &e.radius, "70", sink)) radiusSeen = true;
        } else if (k.key == "thickness") {
            if (TakeNumber(k, &e.thickness, "6", sink)) thicknessSeen = true;
        } else if (k.key == "rev_limit_range") {
            // "9001-15000": the car's rev limit in rpm, lowest and highest (both included).
            const size_t dash = k.value.find('-', 1);
            float lo = 0.0f, hi = 0.0f;
            if (dash != std::string::npos && ParseFloat(Trim(k.value.substr(0, dash)), &lo) && ParseFloat(Trim(k.value.substr(dash + 1)), &hi) &&
                lo >= 0.0f && hi >= lo && hi <= 1000000.0f) {
                e.hasRevRange = true;
                e.revRangeMin = lo;
                e.revRangeMax = hi;
            } else {
                sink->Fatal(k.line, "\"rev_limit_range=%s\" is not a range of rev limits in rpm, lowest then highest. Write for "
                            "example rev_limit_range=9001-15000 (the element then shows only for cars whose rev limit is in it).",
                            Shown(k.value).c_str());
            }
        } else if (k.key == "top_speed_range") {
            // "1-250": the car's top speed in km/h, lowest and highest (both included).
            const size_t dash = k.value.find('-', 1);
            float lo = 0.0f, hi = 0.0f;
            if (dash != std::string::npos && ParseFloat(Trim(k.value.substr(0, dash)), &lo) && ParseFloat(Trim(k.value.substr(dash + 1)), &hi) &&
                lo >= 0.0f && hi >= lo && hi <= 100000.0f) {
                e.hasTopSpeedRange = true;
                e.topSpeedMin = lo;
                e.topSpeedMax = hi;
            } else {
                sink->Fatal(k.line, "\"top_speed_range=%s\" is not a range of top speeds in km/h, lowest then highest. Write for "
                            "example top_speed_range=251-335 (the element then shows only for cars whose top speed is in it).",
                            Shown(k.value).c_str());
            }
        } else if (k.key == "zone_from") {
            TakeNumber(k, &e.zoneFrom, "8000", sink);
        } else if (k.key == "smooth") {
            TakeNumber(k, &e.smoothMs, "80", sink);
            if (e.smoothMs < 0.0f || e.smoothMs > 1000.0f) {
                sink->Fatal(k.line, "\"smooth=%s\" is not a number of milliseconds from 0 to 1000. It is how slowly the needle follows the value, for "
                            "example smooth=80; 0 means no smoothing.", Shown(k.value).c_str());
                e.smoothMs = 0.0f;
            }
        } else if (k.key == "zone_step") {
            TakeNumber(k, &e.zoneStep, "500", sink);
        } else if (k.key == "zone_snap") {
            TakeNumber(k, &e.zoneSnap, "1000", sink);
        } else if (k.key == "zone_arc") {
            if (k.value == "0" || k.value == "1") e.zoneArc = k.value == "1";
            else sink->Fatal(k.line, "\"zone_arc=%s\" is not 0 or 1. Write zone_arc=0 to draw only the zone's picture.", Shown(k.value).c_str());
        } else if (k.key == "zone_width") {
            TakeNumber(k, &e.zoneWidth, "1000", sink);
        } else if (k.key == "zone_before") {
            TakeNumber(k, &e.zoneBefore, "1000", sink);
        } else if (k.key == "dash") {
            if (!ParsePair(k.value, &e.dashOn, &e.dashOff) || !(e.dashOn >= 1.0f) || !(e.dashOff >= 1.0f) || e.dashOn > 200.0f || e.dashOff > 200.0f) {
                sink->Fatal(k.line, "\"dash=%s\" is not two lengths in pixels from 1 to 200: the dash, then the gap. Write for example dash=10,7.",
                            Shown(k.value).c_str());
                e.dashOn = e.dashOff = 0.0f;
            }
        } else if (k.key == "lit_colour" || k.key == "lit_color") {
            if (ParseColour(k.value, &e.litR, &e.litG, &e.litB, &e.litA)) {
                e.hasLit = true;
            } else {
                sink->Fatal(k.line, "\"%s=%s\" is not a colour. Write six hexadecimal digits, for example %s=FFD23C (red, green, blue), or eight "
                            "with the see-through amount last.", k.key.c_str(), Shown(k.value).c_str(), k.key.c_str());
            }
        } else if (k.key == "lit_thickness") {
            TakeNumber(k, &e.litThickness, "10", sink);
        } else if (k.key == "lit_blink") {
            TakeNumber(k, &e.litBlinkHz, "8", sink);
        } else if (k.key == "lit_radius") {
            TakeNumber(k, &e.litRadius, "95", sink);
        } else if (k.key == "lit_glow") {
            TakeNumber(k, &e.litGlow, "6", sink);
        } else if (k.key == "lit_above") {
            if (k.value == "0" || k.value == "1") e.litAbove = k.value == "1";
            else sink->Fatal(k.line, "\"lit_above=%s\" is not 0 or 1. Write lit_above=1 to keep the arc lit when the rpm is above the zone too.", Shown(k.value).c_str());
        } else if (k.key == "colour" || k.key == "color") {
            if (!ParseColour(k.value, &e.colourR, &e.colourG, &e.colourB, &e.colourA)) {
                sink->Fatal(k.line, "\"%s=%s\" is not a colour. Write six hexadecimal digits, for example %s=EB463C (red, "
                            "green, blue), or eight with the see-through amount last.", k.key.c_str(), Shown(k.value).c_str(),
                            k.key.c_str());
            }
        } else if (k.key == "at") {
            if (TakePoint(k, &e.x, &e.y, sink)) e.hasAt = true;
        } else if (k.key == "picture") {
            TakePicture(k, &e.picture, sink);
        } else if (k.key == "picture_psi") {
            TakePicture(k, &e.pictureAlt, sink);
        } else if (k.key == "picture_extra") {
            TakePicture(k, &e.pictureExtra, sink);
        } else if (k.key == "face") {
            TakePicture(k, &e.picture, sink);
        } else if (k.key == "atlas") {
            TakePicture(k, &e.picture, sink);
        } else if (k.key == "needle") {
            TakePicture(k, &e.needle, sink);
        } else if (k.key == "pivot") {
            if (TakePoint(k, &e.pivotX, &e.pivotY, sink)) e.hasPivot = true;
        } else if (k.key == "centre" || k.key == "center") {
            if (TakePoint(k, &e.centreX, &e.centreY, sink)) e.hasCentre = true;
        } else if (k.key == "min_value") {
            TakeNumber(k, &e.minValue, "0", sink);
        } else if (k.key == "max_value") {
            if (EqualsNoCase(k.value, "auto")) {
                e.autoRange = true;
                maxValueSeen = true;
            } else if (TakeNumber(k, &e.maxValue, "300", sink)) {
                maxValueSeen = true;
            }
        } else if (k.key == "requires") {
            // "boost", "boost2", "tyres", "g", "power": what the car must give for the element to show; several with commas.
            size_t from = 0;
            bool bad = false;
            uint32_t bits = 0;
            while (from <= k.value.size()) {
                size_t comma = k.value.find(',', from);
                if (comma == std::string::npos) comma = k.value.size();
                const std::string word = Trim(k.value.substr(from, comma - from));
                if (EqualsNoCase(word, "boost")) bits |= 32u;
                else if (EqualsNoCase(word, "tyres") || EqualsNoCase(word, "tires")) bits |= 64u;
                else if (EqualsNoCase(word, "g")) bits |= 128u;
                else if (EqualsNoCase(word, "power")) bits |= 256u;
                else if (EqualsNoCase(word, "boost2")) bits |= 32u | 512u;   // a second turbo is always a turbo too
                else bad = true;
                from = comma + 1;
            }
            if (bad || bits == 0) {
                sink->Fatal(k.line, "\"requires=%s\" is not what a car can give. Use boost, boost2, tyres, g or power, or several separated by "
                            "commas, for example requires=boost (the element then shows only on a car with a turbo; boost2 only on one with a second turbo).", Shown(k.value).c_str());
            } else {
                e.requireBits = bits;
            }
        } else if (k.key == "cold" || k.key == "hot" || k.key == "warm") {
            float degrees = 0.0f;
            if (TakeNumber(k, &degrees, k.key == "cold" ? "60" : (k.key == "warm" ? "80" : "95"), sink)) (k.key == "cold" ? e.coldC : (k.key == "warm" ? e.warmC : e.hotC)) = degrees;
        } else if (k.key == "cold_colour" || k.key == "ok_colour" || k.key == "warm_colour" || k.key == "hot_colour" || k.key == "ring_colour") {
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (ParseColour(k.value, &r, &g, &b, &a)) {
                uint8_t* target = k.key == "cold_colour" ? e.coldColour : (k.key == "ok_colour" ? e.okColour : (k.key == "warm_colour" ? e.warmColour : (k.key == "hot_colour" ? e.hotColour : e.ringColour)));
                target[0] = r; target[1] = g; target[2] = b;
            } else {
                sink->Fatal(k.line, "\"%s=%s\" is not a colour. Write six hexadecimal digits, for example %s=3C78DC (red, green, blue).",
                            k.key.c_str(), Shown(k.value).c_str(), k.key.c_str());
            }
        } else if (k.key == "layout") {
            if (EqualsNoCase(k.value, "row")) e.tyresRow = true;
            else if (EqualsNoCase(k.value, "grid")) e.tyresRow = false;
            else sink->Fatal(k.line, "\"layout=%s\" is not row or grid. Write layout=row for four squares in a line, layout=grid for two by two.", Shown(k.value).c_str());
        } else if (k.key == "spacing_x" || k.key == "spacing_y") {
            float gap = 0.0f;
            if (TakeNumber(k, &gap, "40", sink)) (k.key == "spacing_x" ? e.spacingX : e.spacingY) = gap;
        } else if (k.key == "max_g") {
            TakeNumber(k, &e.maxG, "2", sink);
        } else if (k.key == "rings") {
            // Up to four numbers, g values, separated by commas.
            int count = 0;
            bool bad = false;
            const char* cursor = k.value.c_str();
            while (*cursor != '\0' && !bad) {
                char* end = nullptr;
                const float g = std::strtof(cursor, &end);
                if (end == cursor || count >= 4 || !(g > 0.0f)) {
                    bad = true;
                    break;
                }
                e.ringsG[count++] = g;
                cursor = end;
                while (*cursor == ' ' || *cursor == '\t') ++cursor;
                if (*cursor == ',') ++cursor;
                else if (*cursor != '\0') bad = true;
                while (*cursor == ' ' || *cursor == '\t') ++cursor;
            }
            if (bad || count == 0) {
                sink->Fatal(k.line, "\"rings=%s\" is not a list of g values. Write up to four numbers above 0 with commas between, for example rings=1,3.", Shown(k.value).c_str());
            } else {
                e.ringCount = count;
            }
        } else if (k.key == "dot") {
            TakeNumber(k, &e.dotRadius, "6", sink);
        } else if (k.key == "flip_x" || k.key == "flip_y") {
            if (k.value == "0" || k.value == "1") (k.key == "flip_x" ? e.flipX : e.flipY) = k.value == "1";
            else sink->Fatal(k.line, "\"%s=%s\" is not 0 or 1.", k.key.c_str(), Shown(k.value).c_str());
        } else if (k.key == "auto_round") {
            TakeNumber(k, &e.autoRound, "1000", sink);
        } else if (k.key == "auto_extra") {
            TakeNumber(k, &e.autoExtra, "1000", sink);
        } else if (k.key == "low_part") {
            float fraction = 0.0f, share = 0.0f;
            if (ParsePair(k.value, &fraction, &share) && fraction > 0.0f && fraction < 1.0f && share > 0.0f && share < 1.0f) {
                e.lowFraction = fraction;
                e.lowShare = share;
            } else {
                sink->Fatal(k.line, "\"low_part=%s\" is not two numbers between 0 and 1: the share of the range that is squeezed and the share of the dial's "
                            "sweep it gets. Write for example low_part=0.28,0.14.", Shown(k.value).c_str());
            }
        } else if (k.key == "low_part_above") {
            TakeNumber(k, &e.lowAbove, "16000", sink);
        } else if (k.key == "size") {
            if (ParseInt(k.value, &e.size) && e.size >= 32 && e.size <= 1024) {
                sizeSeen = true;
            } else {
                sink->Fatal(k.line, "\"size=%s\" is not the side of the scale's picture in pixels, from 32 to 1024. Write for example size=320.",
                            Shown(k.value).c_str());
            }
        } else if (k.key == "tick_colour" || k.key == "number_colour") {
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (ParseColour(k.value, &r, &g, &b, &a)) {
                if (k.key == "tick_colour") { e.tickR = r; e.tickG = g; e.tickB = b; } else { e.numberR = r; e.numberG = g; e.numberB = b; }
            } else {
                sink->Fatal(k.line, "\"%s=%s\" is not a colour. Write six hexadecimal digits, for example %s=F8F9FC (red, green, blue).",
                            k.key.c_str(), Shown(k.value).c_str(), k.key.c_str());
            }
        } else if (k.key == "min_angle") {
            if (TakeNumber(k, &e.minAngle, "-135", sink)) minAngleSeen = true;
        } else if (k.key == "max_angle") {
            if (TakeNumber(k, &e.maxAngle, "135", sink)) maxAngleSeen = true;
        } else if (k.key == "cell") {
            if (ParseSize(k.value, &e.cellWidth, &e.cellHeight) && e.cellWidth >= 1 && e.cellHeight >= 1 &&
                e.cellWidth <= 1024 && e.cellHeight <= 1024) {
                cellSeen = true;
            } else {
                sink->Fatal(k.line, "\"cell=%s\" is not the size of one digit in pixels. Write for example cell=32x48.",
                            Shown(k.value).c_str());
            }
        } else if (k.key == "digits") {
            if (ParseInt(k.value, &e.digits) && e.digits >= 1 && e.digits <= 6) {
                digitsSeen = true;
            } else {
                sink->Fatal(k.line, "\"digits=%s\" is not how many digit places to show, from 1 to 6. Write for example "
                            "digits=3.", Shown(k.value).c_str());
            }
        } else if (k.key == "align") {
            if (EqualsNoCase(k.value, "centre") || EqualsNoCase(k.value, "center")) e.alignCentre = true;
            else if (EqualsNoCase(k.value, "right")) e.alignCentre = false;
            else sink->Fatal(k.line, "\"align=%s\" is not centre or right. Write align=centre to put the number in the middle of its places.",
                             Shown(k.value).c_str());
        } else if (k.key == "decimals") {
            if (ParseInt(k.value, &e.decimals) && e.decimals >= 0 && e.decimals <= 3) {
                // checked against the number of places below
            } else {
                sink->Fatal(k.line, "\"decimals=%s\" is not how many places come after the decimal point, from 0 to 3. Write for example decimals=1 (with digits=2 "
                            "that shows 0.8 or 2.4).", Shown(k.value).c_str());
                e.decimals = 0;
            }
        } else if (k.key == "leading_zeros") {
            if (k.value == "0" || k.value == "1") e.leadingZeros = k.value == "1";
            else sink->Fatal(k.line, "\"leading_zeros=%s\" is not 0 or 1.", Shown(k.value).c_str());
        } else if (k.key == "spacing") {
            TakeNumber(k, &e.spacing, "2", sink);
        } else if (k.key == "direction") {
            if (EqualsNoCase(k.value, "right")) e.vertical = false;
            else if (EqualsNoCase(k.value, "up")) e.vertical = true;
            else sink->Fatal(k.line, "\"direction=%s\" is not a way a bar grows. Use right or up.", Shown(k.value).c_str());
        }
    }

    // The unit, now that the source is known: speed in kph or mph; the tachometer as the bar's fraction
    // (the default) or in rpm (the fill times the rev limit the player gave).
    if (!unitText.empty()) {
        if (e.source == Source::Speed) {
            if (EqualsNoCase(unitText, "kph")) e.unit = SpeedUnit::Kph;
            else if (EqualsNoCase(unitText, "mph")) e.unit = SpeedUnit::Mph;
            else sink->Fatal(unitLine, "\"unit=%s\" is not a speed unit. Use kph or mph.", Shown(unitText).c_str());
        } else if (e.source == Source::Rpm) {
            if (EqualsNoCase(unitText, "rpm")) e.rpmUnits = true;
            else if (EqualsNoCase(unitText, "fraction")) e.rpmUnits = false;
            else sink->Fatal(unitLine, "\"unit=%s\" is not a unit of the tachometer. Use rpm for real revolutions per minute "
                             "(the bar's fill times the rev limit), or leave unit out for the bar's 0-to-1 fraction.",
                             Shown(unitText).c_str());
        } else if (sourceSeen) {
            sink->Warn(unitLine, "unit only matters when the source is speed or rpm; it is ignored here.");
        }
    }

    // What each kind needs. Every message names the element, so a long skin.ini is easy to search.
    const char* typeName = TypeName(e.type);
    const char* id8 = id.c_str();
    const int line = section.line;
    auto need = [&](bool have, const char* what) {
        if (!have) sink->Fatal(line, "[element.%s] is a %s and needs %s.", id8, typeName, what);
    };
    switch (e.type) {
        case ElementType::Image:
            need(!e.picture.empty(), "a picture, for example picture=logo.png");
            need(e.hasAt, "a place, for example at=10,10");
            break;
        case ElementType::Dial:
            need(sourceSeen, "a source: source=speed or source=rpm");
            if (sourceSeen && e.source == Source::Gear) {
                sink->Fatal(line, "[element.%s] is a dial and cannot show the gear. Dials show speed or rpm; use "
                            "type=digits for the gear.", id8);
            }
            need(!e.needle.empty(), "a needle picture, for example needle=needle.png");
            need(minAngleSeen && maxAngleSeen, "both angles, for example min_angle=-135 and max_angle=135 "
                 "(degrees clockwise from straight up)");
            if (e.source == Source::Speed) need(maxValueSeen, "the speed at the end of the scale, for example max_value=300");
            if (e.source == Source::Power || e.source == Source::Torque) need(maxValueSeen, "the power in kilowatts (or the torque in newton metres) at the end of the scale, for example max_value=800");
            if (e.source == Source::Rpm && e.rpmUnits) {
                need(maxValueSeen, "the rpm at the end of the scale, for example max_value=9000 (it is in rpm because of unit=rpm)");
            }
            if (!e.picture.empty()) need(e.hasAt, "a place for its face, for example at=0,0");
            if (e.picture.empty() && !e.hasCentre) {
                sink->Fatal(line, "[element.%s] is a dial without a face, so it needs centre=x,y: where the needle turns "
                            "on the skin, for example centre=150,150.", id8);
            }
            if (minAngleSeen && maxAngleSeen && (e.minAngle == e.maxAngle || std::fabs(e.minAngle) > 720.0f ||
                                                 std::fabs(e.maxAngle) > 720.0f)) {
                sink->Fatal(line, "[element.%s] has min_angle=%g and max_angle=%g. They must differ and each be within "
                            "720 degrees.", id8, e.minAngle, e.maxAngle);
            }
            break;
        case ElementType::Digits:
            need(sourceSeen, "a source: source=speed or source=gear");
            if (sourceSeen && e.source == Source::Rpm) {
                sink->Fatal(line, "[element.%s] is digits and cannot show the rpm: the game's tachometer has no number. "
                            "Use a dial or a bar for the rpm (a dial with unit=rpm can carry the numbers on its scale).", id8);
            }
            need(!e.picture.empty(), "an atlas picture, for example atlas=digits.png");
            need(cellSeen, "the size of one digit, for example cell=32x48");
            need(e.hasAt, "a place, for example at=10,10");
            if (!digitsSeen) e.digits = e.source == Source::Gear ? 1 : 3;
            if (e.decimals > 0 && e.decimals >= e.digits) {
                sink->Fatal(line, "[element.%s] has digits=%d and decimals=%d. There must be at least one place before the decimal point, so decimals must be below digits "
                            "(for example digits=2 and decimals=1).", id8, e.digits, e.decimals);
            }
            break;
        case ElementType::Bar:
            need(sourceSeen, "a source: source=speed or source=rpm");
            if (sourceSeen && e.source == Source::Gear) {
                sink->Fatal(line, "[element.%s] is a bar and cannot show the gear. Bars show speed or rpm.", id8);
            }
            need(!e.picture.empty(), "a picture, for example picture=bar.png");
            need(e.hasAt, "a place, for example at=10,10");
            if (e.source == Source::Speed) need(maxValueSeen, "the speed at the end of the bar, for example max_value=300");
            if (e.source == Source::Power || e.source == Source::Torque) need(maxValueSeen, "the power in kilowatts (or the torque in newton metres) at the end of the bar, for example max_value=800");
            if (e.source == Source::Rpm && e.rpmUnits) {
                need(maxValueSeen, "the rpm at the end of the bar, for example max_value=9000 (it is in rpm because of unit=rpm)");
            }
            break;
        case ElementType::Tyres:
            need(cellSeen, "the size of one square, for example cell=36x30");
            need(e.hasAt, "a place, for example at=10,10");
            if (!(e.coldC < e.hotC) || e.coldC < -100.0f || e.hotC > 1000.0f) {
                sink->Fatal(line, "[element.%s] has cold=%g and hot=%g. The cold limit must be below the hot one, in degrees Celsius, for example cold=60 "
                            "and hot=95.", id8, e.coldC, e.hotC);
            }
            if (e.warmC > -999.0f && !(e.coldC < e.warmC && e.warmC < e.hotC)) {
                sink->Fatal(line, "[element.%s] has cold=%g, warm=%g and hot=%g. The yellow band starts at warm, so cold < warm < hot, in degrees Celsius, for example cold=50, "
                            "warm=80 and hot=99.", id8, e.coldC, e.warmC, e.hotC);
            }
            if (e.spacing < 0.0f || e.spacing > 200.0f || e.spacingX > 400.0f || e.spacingY > 400.0f) {
                sink->Fatal(line, "[element.%s] has spacing=%g, spacing_x=%g and spacing_y=%g. They are gaps between squares in pixels, from 0 to 200 (400 for "
                            "spacing_x and spacing_y).", id8, e.spacing, e.spacingX, e.spacingY);
            }
            if (e.spacingX < 0.0f) e.spacingX = e.spacing;
            if (e.spacingY < 0.0f) e.spacingY = e.spacing;
            e.requireBits |= 64u;   // tyres always need their temperatures
            break;
        case ElementType::GDot:
            need(e.hasCentre, "the middle of its ring, for example centre=500,200");
            need(radiusSeen, "the ring's radius in pixels, for example radius=60");
            if (radiusSeen && !(e.radius >= 4.0f && e.radius <= 400.0f)) {
                sink->Fatal(line, "[element.%s] has radius=%g. The ring's radius must be from 4 to 400 pixels.", id8, e.radius);
            }
            if (!(e.maxG >= 0.2f && e.maxG <= 20.0f)) {
                sink->Fatal(line, "[element.%s] has max_g=%g. It is how many g reach the ring, from 0.2 to 20, for example max_g=2.", id8, e.maxG);
            }
            for (int ring = 0; ring < e.ringCount; ++ring) {
                if (!(e.ringsG[ring] < e.maxG)) {
                    sink->Fatal(line, "[element.%s] has a ring at %g g but max_g=%g. Rings sit inside the outer ring, so each must be below max_g, for example rings=1,3 with max_g=5.",
                                id8, static_cast<double>(e.ringsG[ring]), static_cast<double>(e.maxG));
                    break;
                }
            }
            if (!(e.dotRadius >= 1.0f && e.dotRadius <= 100.0f)) {
                sink->Fatal(line, "[element.%s] has dot=%g. The dot's radius must be from 1 to 100 pixels.", id8, e.dotRadius);
            }
            e.requireBits |= 128u;   // a G dot always needs the G-force
            break;
        case ElementType::Arc:
            need(sourceSeen, "a source, for example source=boost (the arc grows with the turbo's boost)");
            need(e.hasCentre, "the dial's centre, for example centre=75,225 (the same as the dial it sits in)");
            need(radiusSeen && thicknessSeen, "radius and thickness in pixels, for example radius=50 and thickness=8");
            need(minAngleSeen && maxAngleSeen, "both angles, the same as the dial it sits in, for example min_angle=-135 and max_angle=135");
            need(maxValueSeen, "the value at the end of the scale, for example max_value=auto for the boost gauge's own end");
            if (radiusSeen && thicknessSeen && (!(e.radius > 0.0f) || !(e.thickness > 0.0f) || e.thickness > e.radius * 2.0f)) {
                sink->Fatal(line, "[element.%s] has radius=%g and thickness=%g. Both must be above 0, and the arc cannot be "
                            "thicker than twice its radius.", id8, e.radius, e.thickness);
            }
            if (minAngleSeen && maxAngleSeen && (e.minAngle == e.maxAngle || std::fabs(e.minAngle) > 720.0f ||
                                                 std::fabs(e.maxAngle) > 720.0f)) {
                sink->Fatal(line, "[element.%s] has min_angle=%g and max_angle=%g. They must differ and each be within "
                            "720 degrees.", id8, e.minAngle, e.maxAngle);
            }
            break;
        case ElementType::Scale:
            need(sourceSeen && (e.source == Source::Rpm || e.source == Source::Boost || e.source == Source::Boost2),
                 "source=rpm: a scale is the tachometer's ticks and numbers (or source=boost for a boost gauge's, source=boost2 for a second turbo's)");
            if (e.source != Source::Boost && e.source != Source::Boost2) need(e.rpmUnits, "unit=rpm: its numbers are in rpm");
            need(!e.picture.empty(), "an atlas of the digits 0 to 9 (and a decimal point as an 11th cell for a boost gauge), for example atlas=digits.png");
            need(cellSeen, "the size of one digit in the atlas, for example cell=17x24");
            need(e.hasAt, "a place, for example at=0,0");
            need(sizeSeen, "the side of its picture in pixels, for example size=320");
            need(minAngleSeen && maxAngleSeen, "both angles, the same as the dial it sits under, for example min_angle=-135 and "
                 "max_angle=135");
            if (minAngleSeen && maxAngleSeen && (e.minAngle == e.maxAngle || std::fabs(e.minAngle) > 720.0f ||
                                                 std::fabs(e.maxAngle) > 720.0f)) {
                sink->Fatal(line, "[element.%s] has min_angle=%g and max_angle=%g. They must differ and each be within "
                            "720 degrees.", id8, e.minAngle, e.maxAngle);
            }
            if (radiusSeen && !(e.radius > 0.0f)) {
                sink->Fatal(line, "[element.%s] has radius=%g. It is where the ticks end, in pixels from the centre, above 0, for example "
                            "radius=147.", id8, e.radius);
            }
            if (e.zoneStep != 0.0f && (!(e.zoneStep >= 1.0f) || e.zoneStep > 10000.0f)) {
                sink->Fatal(line, "[element.%s] has zone_step=%g. It is the step in rpm the red zone's start is rounded down to, from 1 to "
                            "10000, for example zone_step=500.", id8, e.zoneStep);
            }
            e.autoRange = true;   // a scale always follows the car's rev limit
            maxValueSeen = true;
            break;
        case ElementType::Zone:
            need(sourceSeen && e.source == Source::Rpm, "source=rpm: a zone marks the end of the tachometer, at the rev limit");
            need(e.rpmUnits, "unit=rpm: it is placed in rpm, from below the rev limit up to it");
            need(e.hasCentre, "the dial's centre, for example centre=150,150 (the same as the dial it sits over)");
            need(radiusSeen && thicknessSeen, "radius and thickness in pixels, for example radius=76 and thickness=6");
            need(minAngleSeen && maxAngleSeen, "both angles, the same as the dial it sits over, for example min_angle=-135 "
                 "and max_angle=135");
            need(maxValueSeen, "the rpm at the end of the dial's scale, for example max_value=9000");
            if (!e.picture.empty()) need(e.hasAt, "a place for its picture, for example at=0,5 (the same as the face it sits over)");
            if (!e.zoneArc && e.picture.empty()) {
                sink->Fatal(line, "[element.%s] has zone_arc=0 and no picture, so it would draw nothing. Give it a picture or remove zone_arc=0.", id8);
            }
            if (e.zoneSnap != 0.0f && (!(e.zoneSnap >= 1.0f) || e.zoneSnap > 10000.0f)) {
                sink->Fatal(line, "[element.%s] has zone_snap=%g. It is the step in rpm between the numbers or ticks of the picture, from 1 to "
                            "10000, for example zone_snap=1000.", id8, e.zoneSnap);
            }
            if (radiusSeen && thicknessSeen && (!(e.radius > 0.0f) || !(e.thickness > 0.0f) || e.thickness > e.radius * 2.0f)) {
                sink->Fatal(line, "[element.%s] has radius=%g and thickness=%g. Both must be above 0, and the arc cannot be "
                            "thicker than twice its radius.", id8, e.radius, e.thickness);
            }
            if (e.zoneFrom >= 0.0f && !e.autoRange && e.zoneFrom >= e.maxValue) {
                sink->Fatal(line, "[element.%s] has zone_from=%g, which is not below the end of the scale (max_value=%g). The zone "
                            "runs from zone_from up to the end of the scale, for example zone_from=8000 on a 9000 scale.", id8,
                            e.zoneFrom, e.maxValue);
            }
            if (e.zoneStep != 0.0f && (!(e.zoneStep >= 1.0f) || e.zoneStep > 10000.0f)) {
                sink->Fatal(line, "[element.%s] has zone_step=%g. It is the step in rpm the zone's start is rounded down to, from 1 to "
                            "10000, for example zone_step=500.", id8, e.zoneStep);
            }
            if (!(e.zoneWidth > 0.0f) || e.zoneWidth > 10000.0f) {
                sink->Fatal(line, "[element.%s] has zone_width=%g. It is the length of the zone in rpm, from 1 to 10000, for "
                            "example zone_width=1000.", id8, e.zoneWidth);
            }
            if (e.zoneBefore != 0.0f && (!(e.zoneBefore >= 1.0f) || e.zoneBefore > 10000.0f)) {
                sink->Fatal(line, "[element.%s] has zone_before=%g. It is the length in rpm of the band just below where the zone would start, from 1 "
                            "to 10000, for example zone_before=1000.", id8, e.zoneBefore);
            }
            if (e.litThickness == 0.0f) e.litThickness = e.thickness;
            if ((e.litThickness != e.thickness || e.litBlinkHz != 0.0f || e.litRadius != 0.0f || e.litGlow != 0.0f || e.litAbove) && !e.hasLit) {
                sink->Fatal(line, "[element.%s] has lit_thickness, lit_blink, lit_radius, lit_glow or lit_above but no lit_colour, so nothing would light "
                            "up. Add for example lit_colour=FFD23C.", id8);
            }
            if (e.litRadius == 0.0f) e.litRadius = e.radius;
            if (e.hasLit && (!(e.litRadius > 0.0f) || e.litRadius > 2000.0f)) {
                sink->Fatal(line, "[element.%s] has lit_radius=%g. It is where the lit arc's outer edge is, in pixels from the centre, above 0 and at most "
                            "2000, for example lit_radius=95.", id8, e.litRadius);
            }
            if (e.hasLit && radiusSeen && (!(e.litThickness > 0.0f) || e.litThickness > e.litRadius * 2.0f)) {
                sink->Fatal(line, "[element.%s] has lit_thickness=%g. It must be above 0 and no more than twice the lit arc's radius, for example "
                            "lit_thickness=10.", id8, e.litThickness);
            }
            if (!(e.litGlow >= 0.0f) || e.litGlow > 50.0f) {
                sink->Fatal(line, "[element.%s] has lit_glow=%g. It is how wide the halo around the lit arc is, in pixels from 0 (none) to 50, for "
                            "example lit_glow=6.", id8, e.litGlow);
            }
            if (!(e.litBlinkHz >= 0.0f) || e.litBlinkHz > 30.0f) {
                sink->Fatal(line, "[element.%s] has lit_blink=%g. It is how many times a second the lit arc flashes, from 0 (steady) to 30, for "
                            "example lit_blink=8.", id8, e.litBlinkHz);
            }
            if (minAngleSeen && maxAngleSeen && (e.minAngle == e.maxAngle || std::fabs(e.minAngle) > 720.0f ||
                                                 std::fabs(e.maxAngle) > 720.0f)) {
                sink->Fatal(line, "[element.%s] has min_angle=%g and max_angle=%g. They must differ and each be within "
                            "720 degrees.", id8, e.minAngle, e.maxAngle);
            }
            break;
    }
    if (e.autoRange && e.type != ElementType::Scale && !(e.source == Source::Rpm && e.rpmUnits) && e.source != Source::Boost && e.source != Source::Boost2 && !(e.type == ElementType::Bar && e.source == Source::Power)) {
        sink->Fatal(line, "[element.%s] has max_value=auto, which only works for the tachometer in rpm (source=rpm and unit=rpm) and for the boost gauge "
                    "(source=boost): the end of the scale then follows the car's rev limit or its maximum boost. A bar on the power (type=bar, source=power) may also say it: "
                    "it then fills to the car's own maximum power.", id8);
    }
    if (e.autoRange && (!(e.autoRound >= 1.0f) || e.autoRound > 10000.0f || e.autoExtra < 0.0f || e.autoExtra > 100000.0f)) {
        sink->Fatal(line, "[element.%s] has auto_round=%g and auto_extra=%g. auto_round is the step in rpm the rev limit is rounded to "
                    "(1 to 10000, for example 1000) and auto_extra the rpm added to it (0 to 100000, for example 1000).", id8, e.autoRound,
                    e.autoExtra);
    }
    if ((e.type == ElementType::Dial || e.type == ElementType::Bar || e.type == ElementType::Zone || e.type == ElementType::Arc) && !e.autoRange &&
        !(e.minValue < e.maxValue)) {
        sink->Fatal(line, "[element.%s] has min_value=%g and max_value=%g. The minimum must be below the maximum.", id8,
                    e.minValue, e.maxValue);
    }

    const bool thisFatal = sink->fatal;
    sink->fatal = before || thisFatal;
    if (!thisFatal) elements->push_back(e);
}

}  // namespace

bool ParseSkinText(const char* text, size_t size, const std::string& folderName, SkinDef* out,
                   std::vector<SkinMessage>* messages) {
    Sink sink;
    sink.messages = messages;
    SkinDef def;
    if (size > kMaxSkinIniBytes) {
        sink.Fatal(0, "the file is %zu bytes; the most a skin.ini may be is %zu.", size, kMaxSkinIniBytes);
        return false;
    }
    std::vector<RawSection> sections;
    SplitSections(text, size, &sections, &sink);

    bool skinSeen = false, sizeSeen = false;
    std::vector<std::string> ids;
    for (const RawSection& section : sections) {
        const std::string lower = Lower(section.name);
        if (lower == "skin") {
            if (skinSeen) {
                sink.Fatal(section.line, "a second [skin] section. There is only one, and it comes first.");
                continue;
            }
            skinSeen = true;
            InterpretSkin(section, &def, &sizeSeen, &sink);
        } else if (lower.compare(0, 8, "element.") == 0) {
            const std::string id = section.name.substr(8);
            if (!PlainId(id)) {
                sink.Fatal(section.line, "\"[%s]\" has no usable name after element. Use letters, digits, _ and -, up to "
                           "40 of them, for example [element.speed_dial].", Shown(section.name).c_str());
                continue;
            }
            bool duplicate = false;
            for (const std::string& seen : ids) {
                if (Lower(seen) == Lower(id)) duplicate = true;
            }
            if (duplicate) {
                sink.Fatal(section.line, "[element.%s] appears twice. Each element needs its own name.", id.c_str());
                continue;
            }
            ids.push_back(id);
            if (static_cast<int>(def.elements.size()) >= kMaxElements) {
                sink.Fatal(section.line, "more than %d elements; a skin may have at most %d.", kMaxElements, kMaxElements);
                continue;
            }
            InterpretElement(section, id, &def.elements, &sink);
        } else {
            sink.Warn(section.line, "\"[%s]\" is not a section the meters know ([skin] and [element.<name>]); the lines "
                      "under it are ignored.", Shown(section.name).c_str());
        }
    }
    if (!skinSeen) {
        sink.Fatal(0, "there is no [skin] section. Start the file with [skin] and a line size=420x300.");
    } else if (!sizeSeen && !sink.fatal) {
        sink.Fatal(0, "[skin] has no size. Add a line such as size=420x300: the area the skin fills, in pixels.");
    }
    if (def.elements.empty() && !sink.fatal) {
        sink.Fatal(0, "the skin has no elements. Add at least one section such as [element.speed_dial].");
    }
    if (def.name.empty()) def.name = folderName.substr(0, 60);
    if (sink.fatal) return false;
    *out = def;
    return true;
}

std::string JoinMessages(const std::vector<SkinMessage>& messages) {
    std::string text;
    for (const SkinMessage& m : messages) {
        text += m.fatal ? "problem: " : "note: ";
        text += m.text;
        text += '\n';
    }
    return text;
}

}  // namespace meters
