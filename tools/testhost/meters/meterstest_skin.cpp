// skin.ini parsing (src\meters\skin_parse.cpp): what is accepted, and what each mistake says.
#include "meterstest.h"

#include "meters/skin.h"

#include <cstdio>
#include <cstring>

namespace mtr {

namespace {

using meters::SkinDef;
using meters::SkinElement;
using meters::SkinMessage;

struct Parsed {
    bool ok = false;
    SkinDef def;
    std::vector<SkinMessage> messages;
};

Parsed Parse(const std::string& text, const char* folder = "folder-name") {
    Parsed p;
    p.ok = meters::ParseSkinText(text.data(), text.size(), folder, &p.def, &p.messages);
    return p;
}

// True when some message contains `part`.
bool Says(const Parsed& p, const char* part, int fatal = -1) {
    for (const SkinMessage& m : p.messages) {
        if (m.text.find(part) != std::string::npos && (fatal < 0 || m.fatal == (fatal != 0))) return true;
    }
    return false;
}

std::string Dump(const Parsed& p) {
    return meters::JoinMessages(p.messages);
}

const char* const kFullSkin =
    "[skin]\n"
    "name=Night drive\n"
    "author=Someone\n"
    "size=420x300\n"
    "\n"
    "[element.speed_dial]\n"
    "type=dial\n"
    "source=speed\n"
    "unit=mph\n"
    "face=speed_face.png\n"
    "at=0,0\n"
    "needle=needle.png\n"
    "pivot=12,150\n"
    "centre=150,150\n"
    "min_value=0\n"
    "max_value=200\n"
    "min_angle=-135\n"
    "max_angle=135\n"
    "\n"
    "[element.rpm_dial]\n"
    "type=dial\n"
    "source=rpm\n"
    "needle=needle.png\n"
    "centre=330,100\n"
    "min_angle=-120\n"
    "max_angle=100\n"
    "\n"
    "[element.speed_digits]\n"
    "type=digits\n"
    "source=speed\n"
    "atlas=digits.png\n"
    "cell=32x48\n"
    "at=100,200\n"
    "leading_zeros=1\n"
    "spacing=2\n"
    "\n"
    "[element.gear]\n"
    "type=digits\n"
    "source=gear\n"
    "atlas=digits.png\n"
    "cell=32x48\n"
    "at=300,200\n"
    "\n"
    "[element.rpm_bar]\n"
    "type=bar\n"
    "source=rpm\n"
    "picture=bar.png\n"
    "at=10,260\n"
    "direction=up\n"
    "\n"
    "[element.logo]\n"
    "type=image\n"
    "picture=logo.png\n"
    "at=350,10\n";

}  // namespace

void TestSkinParse() {
    // A whole skin with every kind of element.
    {
        const Parsed p = Parse(kFullSkin);
        const bool shape = p.ok && p.def.name == "Night drive" && p.def.author == "Someone" && p.def.width == 420 &&
                           p.def.height == 300 && p.def.elements.size() == 6;
        Check(shape, "skin parse: a skin with a dial, a second dial, digits, a gear, a bar and an image reads whole",
              "ok=%d elements=%zu\n%s", p.ok, p.def.elements.size(), Dump(p).c_str());
        if (p.def.elements.size() == 6) {
            const SkinElement& d = p.def.elements[0];
            Check(d.id == "speed_dial" && d.type == meters::ElementType::Dial && d.source == meters::Source::Speed &&
                      d.unit == meters::SpeedUnit::Mph && d.picture == "speed_face.png" && d.needle == "needle.png" &&
                      d.hasPivot && d.pivotX == 12.0f && d.pivotY == 150.0f && d.hasCentre && d.centreX == 150.0f &&
                      d.minValue == 0.0f && d.maxValue == 200.0f && d.minAngle == -135.0f && d.maxAngle == 135.0f &&
                      d.line == 6,
                  "skin parse: a speed dial's every field arrives (unit, pictures, pivot, centre, range, angles, line)");
            const SkinElement& r = p.def.elements[1];
            Check(r.source == meters::Source::Rpm && r.minValue == 0.0f && r.maxValue == 1.0f && !r.hasPivot &&
                      r.picture.empty(),
                  "skin parse: an rpm dial needs no max_value (the fraction is 0 to 1) and no face or pivot");
            const SkinElement& s = p.def.elements[2];
            const SkinElement& g = p.def.elements[3];
            Check(s.digits == 3 && s.leadingZeros && s.spacing == 2.0f && s.cellWidth == 32 && s.cellHeight == 48 &&
                      g.digits == 1 && !g.leadingZeros,
                  "skin parse: digits default to 3 places for speed and 1 for the gear");
            Check(p.def.elements[4].vertical && p.def.elements[4].type == meters::ElementType::Bar &&
                      !p.def.elements[5].vertical && p.def.elements[5].type == meters::ElementType::Image,
                  "skin parse: a bar can grow upwards; an image is a plain picture");
        }
    }

    // Byte order mark, CR LF, comments, any letter case, spaces.
    {
        const std::string text = std::string("\xEF\xBB\xBF") +
                                 "; a comment first\r\n"
                                 "[Skin]   # a comment after the heading\r\n"
                                 "  Size = 100 x 80  \r\n"
                                 "# another\r\n"
                                 "[ELEMENT.Logo]\r\n"
                                 "TYPE=Image\r\n"
                                 "Picture=logo.png ; trailing comment\r\n"
                                 "At = 5 , 6\r\n";
        const Parsed p = Parse(text);
        Check(p.ok && p.def.width == 100 && p.def.height == 80 && p.def.elements.size() == 1 &&
                  p.def.elements[0].picture == "logo.png" && p.def.elements[0].x == 5.0f && p.def.elements[0].y == 6.0f,
              "skin parse: a byte order mark, CR LF, comments, upper case and spaces are all fine", "%s", Dump(p).c_str());
        Check(p.def.name == "folder-name", "skin parse: a skin without a name is called by its folder");
    }

    // The two things every skin.ini needs first.
    {
        const Parsed none = Parse("[element.a]\ntype=image\npicture=a.png\nat=0,0\n");
        Check(!none.ok && Says(none, "there is no [skin] section", 1), "skin parse: no [skin] section is refused and says so",
              "%s", Dump(none).c_str());
        const Parsed noSize = Parse("[skin]\nname=x\n[element.a]\ntype=image\npicture=a.png\nat=0,0\n");
        Check(!noSize.ok && Says(noSize, "[skin] has no size", 1) && Says(noSize, "size=420x300"),
              "skin parse: no size is refused, with an example", "%s", Dump(noSize).c_str());
        const Parsed empty = Parse("[skin]\nsize=100x100\n");
        Check(!empty.ok && Says(empty, "no elements", 1), "skin parse: a skin with no elements is refused");
        const Parsed badSize = Parse("[skin]\nname=x\nsize=big\n");
        Check(!badSize.ok && Says(badSize, "skin.ini line 3: \"size=big\" is not a width and height"),
              "skin parse: a bad size names its line and value", "%s", Dump(badSize).c_str());
        const Parsed hugeSize = Parse("[skin]\nsize=99999x100\n");
        Check(!hugeSize.ok && Says(hugeSize, "\"size=99999x100\""), "skin parse: a size beyond the limit is refused");
    }

    // Mistakes in an element: each message names the element and what to write.
    {
        const std::string head = "[skin]\nsize=300x300\n";
        const Parsed noType = Parse(head + "[element.x]\npicture=a.png\n");
        Check(!noType.ok && Says(noType, "[element.x] has no type") && Says(noType, "type=dial"),
              "skin parse: an element without a type is refused and told the choices", "%s", Dump(noType).c_str());
        const Parsed badType = Parse(head + "[element.x]\ntype=gauge\n");
        Check(!badType.ok && Says(badType, "\"type=gauge\" is not a kind of element"),
              "skin parse: an unknown type is refused");
        const Parsed dial = Parse(head + "[element.d]\ntype=dial\nsource=speed\n");
        Check(!dial.ok && Says(dial, "[element.d] is a dial and needs a needle picture") &&
                  Says(dial, "both angles") && Says(dial, "max_value=300") && Says(dial, "centre=x,y"),
              "skin parse: a dial missing its needle, angles, scale end and centre gets one message for each",
              "%s", Dump(dial).c_str());
        const Parsed gearDial = Parse(head + "[element.d]\ntype=dial\nsource=gear\nneedle=n.png\ncentre=1,1\n"
                                             "min_angle=0\nmax_angle=90\n");
        Check(!gearDial.ok && Says(gearDial, "cannot show the gear") && Says(gearDial, "type=digits"),
              "skin parse: a dial for the gear is refused and pointed to digits");
        const Parsed rpmDigits = Parse(head + "[element.d]\ntype=digits\nsource=rpm\natlas=d.png\ncell=8x8\nat=0,0\n");
        Check(!rpmDigits.ok && Says(rpmDigits, "cannot show the rpm") && Says(rpmDigits, "tachometer has no number"),
              "skin parse: digits for the rpm are refused (the game's tachometer shows no number)");
        const Parsed bar = Parse(head + "[element.b]\ntype=bar\nsource=speed\npicture=b.png\nat=0,0\n");
        Check(!bar.ok && Says(bar, "max_value=300"), "skin parse: a speed bar needs the speed at its end");
        const Parsed image = Parse(head + "[element.i]\ntype=image\n");
        Check(!image.ok && Says(image, "picture=logo.png") && Says(image, "at=10,10"),
              "skin parse: an image needs a picture and a place");
        const Parsed faceNoAt = Parse(head + "[element.d]\ntype=dial\nsource=rpm\nface=f.png\nneedle=n.png\n"
                                             "min_angle=0\nmax_angle=90\n");
        Check(!faceNoAt.ok && Says(faceNoAt, "a place for its face"), "skin parse: a dial face needs its place");
    }

    // Values: numbers, points, switches, names.
    {
        const std::string head = "[skin]\nsize=300x300\n[element.d]\ntype=dial\nsource=rpm\nneedle=n.png\ncentre=1,1\n";
        const Parsed text = Parse(head + "min_angle=0\nmax_angle=abc\n");
        Check(!text.ok && Says(text, "skin.ini line 9: \"max_angle=abc\" is not a number. Write for example max_angle=135"),
              "skin parse: a word where a number belongs names the line, the value and an example", "%s", Dump(text).c_str());
        for (const char* bad : {"inf", "nan", "0x10", "1e999", "--5", "1,5", ""}) {
            const Parsed p = Parse(head + "min_angle=0\nmax_angle=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: max_angle=%s is not accepted as a number", bad);
            Check(!p.ok && Says(p, "is not a number"), name, "%s", Dump(p).c_str());
        }
        const Parsed point = Parse("[skin]\nsize=300x300\n[element.i]\ntype=image\npicture=a.png\nat=12\n");
        Check(!point.ok && Says(point, "\"at=12\" is not two numbers"), "skin parse: a single number where a point belongs");
        const Parsed same = Parse(head + "min_angle=45\nmax_angle=45\n");
        Check(!same.ok && Says(same, "must differ"), "skin parse: equal angles are refused");
        const Parsed range = Parse("[skin]\nsize=300x300\n[element.d]\ntype=dial\nsource=speed\nneedle=n.png\ncentre=1,1\n"
                                   "min_angle=0\nmax_angle=90\nmin_value=300\nmax_value=300\n");
        Check(!range.ok && Says(range, "minimum must be below the maximum"), "skin parse: an empty value range is refused");
        const Parsed switchValue = Parse("[skin]\nsize=300x300\n[element.d]\ntype=digits\nsource=speed\natlas=a.png\n"
                                         "cell=8x8\nat=0,0\nleading_zeros=yes\n");
        Check(!switchValue.ok && Says(switchValue, "\"leading_zeros=yes\" is not 0 or 1"), "skin parse: a switch is 0 or 1");
        const Parsed places = Parse("[skin]\nsize=300x300\n[element.d]\ntype=digits\nsource=speed\natlas=a.png\n"
                                    "cell=8x8\nat=0,0\ndigits=9\n");
        Check(!places.ok && Says(places, "from 1 to 6"), "skin parse: digits=9 is outside 1 to 6");
        const Parsed unit = Parse("[skin]\nsize=300x300\n[element.d]\ntype=dial\nsource=speed\nneedle=n.png\ncentre=1,1\n"
                                  "min_angle=0\nmax_angle=90\nmax_value=300\nunit=knots\n");
        Check(!unit.ok && Says(unit, "\"unit=knots\" is not a speed unit"), "skin parse: an unknown speed unit is refused");
        const Parsed source = Parse("[skin]\nsize=300x300\n[element.d]\ntype=dial\nsource=fuel\nneedle=n.png\ncentre=1,1\n"
                                    "min_angle=0\nmax_angle=90\n");
        Check(!source.ok && Says(source, "\"source=fuel\" is not something the meters can show") && Says(source, "gear, boost, boost2, power, torque, glat, gfwd"),
              "skin parse: a source the game does not show is refused");
    }

    // Picture names stay inside the skin's folder.
    {
        const std::string head = "[skin]\nsize=300x300\n[element.i]\ntype=image\nat=0,0\n";
        for (const char* bad : {"..\\x.png", "../x.png", "C:\\x.png", "sub\\x.png", "x.jpg", "x", ".png", ".hidden.png", "a|b.png"}) {
            const Parsed p = Parse(head + "picture=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: the picture name \"%s\" is refused", bad);
            Check(!p.ok && Says(p, "is not a picture file name") && Says(p, "without any folder"), name, "%s", Dump(p).c_str());
        }
        const Parsed ok = Parse(head + "picture=\xE6\xB8\xAC\xE8\xA9\xA6.png\n");   // 測試.png
        Check(ok.ok, "skin parse: a picture named in Chinese is fine", "%s", Dump(ok).c_str());
    }

    // Typos that do not stop the skin: said, but the skin loads.
    {
        const Parsed p = Parse("[skin]\nsize=300x300\ncolour=red\n[element.d]\ntype=dial\nsource=rpm\nneedle=n.png\n"
                               "centre=1,1\nmin_angle=0\nmax_angel=90\nmax_angle=90\npicture=zz.png\n[extra]\nx=1\nstray\n");
        Check(p.ok, "skin parse: unknown keys and sections do not stop a skin that is otherwise complete", "%s", Dump(p).c_str());
        Check(Says(p, "\"colour\" is not a key of [skin]", 0) && Says(p, "\"max_angel\" is not used by a dial element", 0) &&
                  Says(p, "\"picture\" is not used by a dial element", 0) && Says(p, "\"[extra]\" is not a section", 0) &&
                  Says(p, "\"stray\" is not a key=value line", 0),
              "skin parse: each typo is named as a note, with its place", "%s", Dump(p).c_str());
        const Parsed unitGear = Parse("[skin]\nsize=300x300\n[element.g]\ntype=digits\nsource=gear\nunit=mph\natlas=a.png\n"
                                      "cell=8x8\nat=0,0\n");
        Check(unitGear.ok && Says(unitGear, "unit only matters when the source is speed or rpm", 0),
              "skin parse: a unit on the gear is a note, not an error");
    }

    // The tachometer in real rpm: unit=rpm, read after the source whichever comes first.
    {
        const std::string dial = "[skin]\nsize=300x300\n[element.t]\ntype=dial\nsource=rpm\nneedle=n.png\ncentre=1,1\n"
                                 "min_angle=-135\nmax_angle=135\n";
        const Parsed fraction = Parse(dial);
        Check(fraction.ok && !fraction.def.elements[0].rpmUnits && fraction.def.elements[0].maxValue == 1.0f,
              "skin parse: an rpm dial without a unit stays the bar's 0-to-1 fraction");
        const Parsed rpm = Parse(dial + "unit=rpm\nmax_value=9000\n");
        Check(rpm.ok && rpm.def.elements[0].rpmUnits && rpm.def.elements[0].maxValue == 9000.0f,
              "skin parse: unit=rpm with the rpm at the end of the scale reads whole", "%s", Dump(rpm).c_str());
        const Parsed first = Parse("[skin]\nsize=300x300\n[element.t]\ntype=dial\nunit=rpm\nsource=rpm\nneedle=n.png\n"
                                   "centre=1,1\nmin_angle=-135\nmax_angle=135\nmax_value=9000\n");
        Check(first.ok && first.def.elements[0].rpmUnits, "skin parse: unit may come before source in the file");
        const Parsed noMax = Parse(dial + "unit=rpm\n");
        Check(!noMax.ok && Says(noMax, "the rpm at the end of the scale, for example max_value=9000"),
              "skin parse: a dial in rpm must say the rpm at the end of its scale");
        const Parsed bar = Parse("[skin]\nsize=300x300\n[element.b]\ntype=bar\nsource=rpm\nunit=rpm\npicture=b.png\nat=0,0\n");
        Check(!bar.ok && Says(bar, "the rpm at the end of the bar, for example max_value=9000"),
              "skin parse: a bar in rpm must say the rpm at its end");
        const Parsed explicitFraction = Parse(dial + "unit=fraction\n");
        Check(explicitFraction.ok && !explicitFraction.def.elements[0].rpmUnits, "skin parse: unit=fraction is the default said out loud");
        const Parsed mph = Parse(dial + "unit=mph\n");
        Check(!mph.ok && Says(mph, "\"unit=mph\" is not a unit of the tachometer. Use rpm"),
              "skin parse: a speed unit on the tachometer is refused, and rpm is offered", "%s", Dump(mph).c_str());
    }

    // rev_limit_range: an element for one kind of car, any element type.
    {
        const std::string image = "[skin]\nsize=300x300\n[element.a]\ntype=image\npicture=a.png\nat=0,0\n";
        const Parsed good = Parse(image + "rev_limit_range=9001-15000\n");
        const meters::SkinElement* a = good.ok ? &good.def.elements[0] : nullptr;
        Check(a && a->hasRevRange && a->revRangeMin == 9001.0f && a->revRangeMax == 15000.0f && !Says(good, "rev_limit_range", 0),
              "skin parse: rev_limit_range=9001-15000 is read on an image with no note", "%s", Dump(good).c_str());
        const Parsed spaced = Parse(image + "rev_limit_range= 0 - 9000 \n");
        Check(spaced.ok && spaced.def.elements[0].revRangeMin == 0.0f && spaced.def.elements[0].revRangeMax == 9000.0f,
              "skin parse: spaces around the numbers of a range are fine");
        const Parsed none = Parse(image);
        Check(none.ok && !none.def.elements[0].hasRevRange, "skin parse: no range means every car");
        for (const char* bad : {"9000", "15000-9001", "a-b", "-5-10", "1000-", "-", "", "5-2000000"}) {
            const Parsed p = Parse(image + "rev_limit_range=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: the range \"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not a range of rev limits in rpm, lowest then highest. Write for example rev_limit_range=9001-15000"),
                  name, "%s", Dump(p).c_str());
        }
        meters::SkinElement e;
        Check(meters::RevRangeAllows(e, 0.0f) && meters::RevRangeAllows(e, 9000.0f), "rev range: an element without a range is for every car, known limit or not");
        e.hasRevRange = true; e.revRangeMin = 9001.0f; e.revRangeMax = 15000.0f;
        Check(!meters::RevRangeAllows(e, 9000.0f) && meters::RevRangeAllows(e, 9001.0f) && meters::RevRangeAllows(e, 13000.0f) &&
                  meters::RevRangeAllows(e, 15000.0f) && !meters::RevRangeAllows(e, 15001.0f),
              "rev range: both ends are included and the next car's limit is outside");
        Check(!meters::RevRangeAllows(e, 0.0f), "rev range: with no limit known an element with a range stays hidden");
    }

    // align: where the shown digits sit among their places.
    {
        const std::string digits = "[skin]\nsize=300x300\n[element.n]\ntype=digits\nsource=speed\natlas=a.png\ncell=8x12\nat=0,0\ndigits=3\n";
        const Parsed plain = Parse(digits);
        Check(plain.ok && !plain.def.elements[0].alignCentre, "skin parse: digits sit at the right end unless told otherwise");
        const Parsed centred = Parse(digits + "align=Centre\n");
        const Parsed american = Parse(digits + "align=center\n");
        Check(centred.ok && centred.def.elements[0].alignCentre && american.ok && american.def.elements[0].alignCentre,
              "skin parse: align=centre (any case, or center) centres the digits");
        const Parsed bad = Parse(digits + "align=left\n");
        Check(!bad.ok && Says(bad, "\"align=left\" is not centre or right"), "skin parse: an unknown alignment is refused with the way to write it");
    }

    // smooth: a dial's needle follows its value with a time constant, so a shaking value does not shake the needle.
    {
        const std::string dial = "[skin]\nsize=300x300\n[element.t]\ntype=dial\nsource=speed\nneedle=n.png\ncentre=1,1\nmin_angle=-135\nmax_angle=135\nmax_value=300\n";
        const Parsed none = Parse(dial);
        const Parsed smooth = Parse(dial + "smooth=80\n");
        const Parsed bad = Parse(dial + "smooth=5000\n");
        Check(none.ok && none.def.elements[0].smoothMs == 0.0f && smooth.ok && smooth.def.elements[0].smoothMs == 80.0f && !bad.ok &&
                  Says(bad, "\"smooth=5000\" is not a number of milliseconds from 0 to 1000"),
              "skin parse: smooth=80 is read on a dial, none means no smoothing, and a value beyond 1000 is refused with an example", "%s", Dump(bad).c_str());
        const float one = meters::SmoothToward(0.0f, 100.0f, 0.08f, 80.0f);    // one time constant: about 63 percent of the way
        const float far = meters::SmoothToward(0.0f, 100.0f, 5.0f, 80.0f);     // a long frame: all the way
        const float still = meters::SmoothToward(30.0f, 100.0f, 0.0f, 80.0f);  // no time passed: where it was
        const float off = meters::SmoothToward(30.0f, 100.0f, 0.01f, 0.0f);    // no smoothing: the value
        Check(std::fabs(one - 63.2f) < 0.5f && far > 99.9f && still == 30.0f && off == 100.0f,
              "smoothing: a time constant of 80 ms covers 63 percent in 80 ms, a long frame reaches the value, no time or no smoothing behave", "%g %g %g %g",
              static_cast<double>(one), static_cast<double>(far), static_cast<double>(still), static_cast<double>(off));
    }

    // top_speed_range: an element for one class of car, any element type.
    {
        const std::string image = "[skin]\nsize=300x300\n[element.a]\ntype=image\npicture=a.png\nat=0,0\n";
        const Parsed good = Parse(image + "top_speed_range=251-335\n");
        const meters::SkinElement* a = good.ok ? &good.def.elements[0] : nullptr;
        Check(a && a->hasTopSpeedRange && a->topSpeedMin == 251.0f && a->topSpeedMax == 335.0f,
              "skin parse: top_speed_range=251-335 is read on an image", "%s", Dump(good).c_str());
        for (const char* bad : {"320", "335-251", "x-y", "1-", ""}) {
            const Parsed p = Parse(image + "top_speed_range=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: the top speed range \"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not a range of top speeds in km/h, lowest then highest. Write for example top_speed_range=251-335"),
                  name, "%s", Dump(p).c_str());
        }
        meters::SkinElement e;
        Check(meters::TopSpeedAllows(e, 100.0f) && meters::TopSpeedAllows(e, 900.0f), "top speed range: an element without a range is for every car");
        e.hasTopSpeedRange = true; e.topSpeedMin = 251.0f; e.topSpeedMax = 335.0f;
        Check(!meters::TopSpeedAllows(e, 250.0f) && meters::TopSpeedAllows(e, 251.0f) && meters::TopSpeedAllows(e, 320.0f) &&
                  meters::TopSpeedAllows(e, 335.0f) && !meters::TopSpeedAllows(e, 336.0f),
              "top speed range: both ends are included");
    }

    // The scale (ticks and numbers made by the mod for the car's range) and max_value=auto.
    {
        const std::string scale = "[skin]\nsize=600x400\n[element.s]\ntype=scale\nsource=rpm\nunit=rpm\natlas=digits.png\ncell=17x24\n"
                                  "at=234,15\nsize=320\nmin_angle=-135\nmax_angle=135\n";
        const Parsed good = Parse(scale);
        const meters::SkinElement* s = good.ok ? &good.def.elements[0] : nullptr;
        Check(s && s->type == meters::ElementType::Scale && s->picture == "digits.png" && s->cellWidth == 17 && s->cellHeight == 24 && s->size == 320 &&
                  s->x == 234.0f && s->autoRange && s->autoRound == 1000.0f && s->autoExtra == 1000.0f && s->radius == 0.0f,
              "skin parse: a scale reads whole and always follows the rev limit (round to 1000, add 1000)", "%s", Dump(good).c_str());
        const Parsed styled = Parse(scale + "radius=147\ntick_colour=102030\nnumber_colour=#405060\ncolour=AA0000\nzone_step=500\nauto_round=500\nauto_extra=500\ncentre=394,175\n");
        const meters::SkinElement* d = styled.ok ? &styled.def.elements[0] : nullptr;
        Check(d && d->radius == 147.0f && d->tickR == 0x10 && d->tickG == 0x20 && d->tickB == 0x30 && d->numberR == 0x40 && d->numberB == 0x60 &&
                  d->colourR == 0xAA && d->zoneStep == 500.0f && d->autoRound == 500.0f && d->autoExtra == 500.0f && d->hasCentre && d->centreX == 394.0f,
              "skin parse: a scale's radius, colours, red zone start, rounding and extra are read", "%s", Dump(styled).c_str());
        const Parsed bare = Parse("[skin]\nsize=600x400\n[element.s]\ntype=scale\n");
        Check(!bare.ok && Says(bare, "source=rpm: a scale is the tachometer's ticks and numbers") && Says(bare, "an atlas of the digits 0 to 9") &&
                  Says(bare, "the size of one digit in the atlas") && Says(bare, "the side of its picture in pixels") && Says(bare, "both angles"),
              "skin parse: a scale missing everything gets one message for each thing it needs", "%s", Dump(bare).c_str());
        for (const char* bad : {"8", "2000", "abc", ""}) {
            const Parsed p = Parse(scale + "size=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: the scale size \"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not the side of the scale's picture in pixels, from 32 to 1024. Write for example size=320"), name, "%s", Dump(p).c_str());
        }
        const Parsed badColour = Parse(scale + "tick_colour=white\n");
        Check(!badColour.ok && Says(badColour, "\"tick_colour=white\" is not a colour"), "skin parse: a scale colour that is not hexadecimal is refused");
        const Parsed badRadius = Parse(scale + "radius=-4\n");
        Check(!badRadius.ok && Says(badRadius, "radius=-4"), "skin parse: a negative scale radius is refused");

        // max_value=auto on a dial and a zone.
        const std::string dial = "[skin]\nsize=600x400\n[element.d]\ntype=dial\nsource=rpm\nunit=rpm\nneedle=n.png\ncentre=100,100\nmin_angle=-135\nmax_angle=135\n";
        const Parsed autoDial = Parse(dial + "max_value=auto\nauto_extra=2000\n");
        Check(autoDial.ok && autoDial.def.elements[0].autoRange && autoDial.def.elements[0].autoExtra == 2000.0f && autoDial.def.elements[0].autoRound == 1000.0f,
              "skin parse: a dial in rpm may say max_value=auto, with its own rounding and extra", "%s", Dump(autoDial).c_str());
        const Parsed autoZone = Parse("[skin]\nsize=300x300\n[element.z]\ntype=zone\nsource=rpm\nunit=rpm\ncentre=150,150\nradius=76\nthickness=6\n"
                                      "max_value=auto\nmin_angle=-135\nmax_angle=135\nzone_from=20000\n");
        Check(autoZone.ok && autoZone.def.elements[0].autoRange, "skin parse: a zone may say max_value=auto (and then zone_from is not checked against a fixed end)",
              "%s", Dump(autoZone).c_str());
        const Parsed autoSpeed = Parse("[skin]\nsize=600x400\n[element.d]\ntype=dial\nsource=speed\nneedle=n.png\ncentre=100,100\nmin_angle=-135\nmax_angle=135\nmax_value=auto\n");
        Check(!autoSpeed.ok && Says(autoSpeed, "max_value=auto, which only works for the tachometer in rpm"),
              "skin parse: max_value=auto is refused on the speedometer");
        const Parsed autoPowerBar = Parse("[skin]\nsize=600x400\n[element.b]\ntype=bar\nsource=power\npicture=a.png\nat=0,0\nmax_value=auto\n");
        Check(autoPowerBar.ok && autoPowerBar.def.elements[0].autoRange, "skin parse: a power bar may say max_value=auto (it fills to the car's maximum power)", "%s", Dump(autoPowerBar).c_str());
        const Parsed autoSpeedBar = Parse("[skin]\nsize=600x400\n[element.b]\ntype=bar\nsource=speed\npicture=a.png\nat=0,0\nmax_value=auto\n");
        Check(!autoSpeedBar.ok && Says(autoSpeedBar, "max_value=auto"), "skin parse: a bar on the speed may not say max_value=auto");
        const Parsed squeezed = Parse(dial + "max_value=auto\nlow_part=0.28,0.14\nlow_part_above=16000\n");
        Check(squeezed.ok && squeezed.def.elements[0].lowFraction == 0.28f && squeezed.def.elements[0].lowShare == 0.14f && squeezed.def.elements[0].lowAbove == 16000.0f &&
                  Parse(scale + "low_part=0.3,0.1\n").ok,
              "skin parse: low_part and low_part_above are read on a dial and on a scale", "%s", Dump(squeezed).c_str());
        for (const char* bad : {"0.3", "0,0.1", "0.3,1", "x,y", "1.2,0.1", ""}) {
            const Parsed p = Parse(dial + "max_value=auto\nlow_part=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: low_part=\"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not two numbers between 0 and 1") && Says(p, "low_part=0.28,0.14"), name, "%s", Dump(p).c_str());
        }
        const Parsed badRound = Parse(dial + "max_value=auto\nauto_round=0\n");
        Check(!badRound.ok && Says(badRound, "auto_round=0"), "skin parse: an auto_round of 0 is refused with an example");
    }

    // The pro skin's elements: a boost dial, the tyre squares and the G dot, and `requires`.
    {
        const std::string tyres = "[skin]\nsize=600x400\n[element.t]\ntype=tyres\ncell=40x34\nat=200,350\nspacing=8\n";
        const Parsed good = Parse(tyres);
        const meters::SkinElement* e = good.ok ? &good.def.elements[0] : nullptr;
        Check(e && e->type == meters::ElementType::Tyres && e->cellWidth == 40 && e->cellHeight == 34 && e->spacing == 8.0f && e->tyresRow && e->coldC == 60.0f &&
                  e->hotC == 95.0f && e->requireBits == 64u,
              "skin parse: tyres read whole, in a row, with 60 and 95 degrees, and always need the tyre temperatures", "%s", Dump(good).c_str());
        const Parsed styled = Parse(tyres + "layout=grid\ncold=50\nhot=100\ncold_colour=102030\nok_colour=#405060\nhot_colour=AA0000\nradius=6\n");
        const meters::SkinElement* s = styled.ok ? &styled.def.elements[0] : nullptr;
        Check(s && !s->tyresRow && s->coldC == 50.0f && s->hotC == 100.0f && s->coldColour[0] == 0x10 && s->okColour[2] == 0x60 && s->hotColour[0] == 0xAA && s->radius == 6.0f,
              "skin parse: a tyre layout, limits, colours and corner radius are read", "%s", Dump(styled).c_str());
        const Parsed warm = Parse(tyres + "cold=50\nwarm=80\nhot=99\nwarm_colour=F0C83C\n");
        const meters::SkinElement* w = warm.ok ? &warm.def.elements[0] : nullptr;
        Check(w && w->coldC == 50.0f && w->warmC == 80.0f && w->hotC == 99.0f && w->warmColour[0] == 0xF0 && e->warmC < -999.0f,
              "skin parse: a yellow band (warm=80) between green and red is read; without it there is none", "%s", Dump(warm).c_str());
        const Parsed warmWrong = Parse(tyres + "cold=50\nwarm=40\nhot=99\n");
        Check(!warmWrong.ok && Says(warmWrong, "cold < warm < hot"), "skin parse: a warm limit outside cold and hot is refused with an example");
        const Parsed alt = Parse("[skin]\nsize=600x400\n[element.f]\ntype=image\nat=0,0\npicture=a.png\npicture_psi=b.png\n");
        Check(alt.ok && alt.def.elements[0].picture == "a.png" && alt.def.elements[0].pictureAlt == "b.png", "skin parse: an image may name a second picture for psi (picture_psi=)", "%s", Dump(alt).c_str());
        const Parsed extraBar = Parse("[skin]\nsize=600x400\n[element.p]\ntype=bar\nsource=power\nat=0,0\npicture=a.png\npicture_extra=b.png\nmax_value=auto\n");
        Check(extraBar.ok && extraBar.def.elements[0].picture == "a.png" && extraBar.def.elements[0].pictureExtra == "b.png" && extraBar.messages.empty(),
              "skin parse: a bar may name a second picture for the car's extra output (picture_extra=)", "%s", Dump(extraBar).c_str());
        const Parsed extraImage = Parse("[skin]\nsize=600x400\n[element.f]\ntype=image\nat=0,0\npicture=a.png\npicture_extra=b.png\n");
        Check(!extraImage.ok || !extraImage.messages.empty(), "skin parse: picture_extra on an image is not taken silently (bars only)", "%s", Dump(extraImage).c_str());
        const Parsed apart = Parse(tyres + "layout=grid\nspacing_x=56\nspacing_y=12\n");
        const meters::SkinElement* ap = apart.ok ? &apart.def.elements[0] : nullptr;
        Check(ap && ap->spacingX == 56.0f && ap->spacingY == 12.0f && e->spacingX == 8.0f && e->spacingY == 8.0f,
              "skin parse: tyre squares may have different gaps between columns and rows; each falls back to spacing", "%s", Dump(apart).c_str());
        const Parsed backwards = Parse(tyres + "cold=95\nhot=60\n");
        Check(!backwards.ok && Says(backwards, "The cold limit must be below the hot one"), "skin parse: tyre limits the wrong way round are refused with an example");
        const Parsed bareTyres = Parse("[skin]\nsize=600x400\n[element.t]\ntype=tyres\n");
        Check(!bareTyres.ok && Says(bareTyres, "the size of one square") && Says(bareTyres, "a place"), "skin parse: tyres missing their size and place get one message each");

        const std::string dot = "[skin]\nsize=600x400\n[element.g]\ntype=gdot\ncentre=500,200\nradius=60\n";
        const Parsed ringsOk = Parse(dot + "max_g=5\nrings=1, 3\n");
        const meters::SkinElement* ro = ringsOk.ok ? &ringsOk.def.elements[0] : nullptr;
        Check(ro && ro->ringCount == 2 && ro->ringsG[0] == 1.0f && ro->ringsG[1] == 3.0f, "skin parse: a G dot's rings=1, 3 gives faint rings at 1 and 3 g", "%s", Dump(ringsOk).c_str());
        const Parsed ringsBad = Parse(dot + "max_g=5\nrings=1,x\n");
        const Parsed ringsHigh = Parse(dot + "max_g=5\nrings=1,6\n");
        Check(!ringsBad.ok && Says(ringsBad, "rings=1,3") && !ringsHigh.ok && Says(ringsHigh, "each must be below max_g"),
              "skin parse: rings that are not numbers, or not inside max_g, are refused with an example");
        const Parsed gd = Parse(dot);
        const meters::SkinElement* g = gd.ok ? &gd.def.elements[0] : nullptr;
        Check(g && g->type == meters::ElementType::GDot && g->radius == 60.0f && g->maxG == 2.0f && g->dotRadius == 6.0f && !g->flipX && !g->flipY && g->requireBits == 128u,
              "skin parse: a G dot reads whole, with 2 g to the ring and a 6 pixel dot, and always needs G-force", "%s", Dump(gd).c_str());
        const Parsed gs = Parse(dot + "max_g=3\ndot=8\nflip_x=1\nflip_y=1\nsmooth=60\ncolour=FFFFFF\nring_colour=808080\n");
        const meters::SkinElement* h = gs.ok ? &gs.def.elements[0] : nullptr;
        Check(h && h->maxG == 3.0f && h->dotRadius == 8.0f && h->flipX && h->flipY && h->smoothMs == 60.0f && h->ringColour[0] == 0x80,
              "skin parse: a G dot's range, size, flips, smoothing and colours are read", "%s", Dump(gs).c_str());
        const Parsed noRing = Parse("[skin]\nsize=600x400\n[element.g]\ntype=gdot\n");
        Check(!noRing.ok && Says(noRing, "the middle of its ring") && Says(noRing, "the ring's radius"), "skin parse: a G dot without a centre and radius gets one message each");
        const Parsed bigDot = Parse(dot + "max_g=0\n");
        Check(!bigDot.ok && Says(bigDot, "max_g=0"), "skin parse: a G dot with no range is refused");

        const std::string boost = "[skin]\nsize=600x400\n[element.b]\ntype=dial\nsource=boost\nneedle=n.png\ncentre=80,200\nmin_angle=-120\nmax_angle=120\n";
        const Parsed bd = Parse(boost + "requires=boost\n");
        Check(bd.ok && bd.def.elements[0].source == meters::Source::Boost && bd.def.elements[0].requireBits == 32u,
              "skin parse: a dial may show the boost and be required to have a turbo", "%s", Dump(bd).c_str());
        const Parsed many = Parse(boost + "requires=boost, g ,tyres,power\n");
        Check(many.ok && many.def.elements[0].requireBits == (32u | 64u | 128u | 256u), "skin parse: requires takes several things separated by commas");
        for (const char* bad : {"turbo", "boost,", "", "boost;g"}) {
            const Parsed p = Parse(boost + "requires=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: requires=\"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not what a car can give") && Says(p, "requires=boost"), name, "%s", Dump(p).c_str());
        }
        const Parsed bar = Parse("[skin]\nsize=600x400\n[element.p]\ntype=bar\nsource=power\npicture=p.png\nat=0,0\n");
        Check(!bar.ok && Says(bar, "the power in kilowatts"), "skin parse: a power bar must say the power at its end");
        const Parsed bar2 = Parse("[skin]\nsize=600x400\n[element.p]\ntype=bar\nsource=power\npicture=p.png\nat=0,0\nmax_value=800\n");
        Check(bar2.ok && bar2.def.elements[0].source == meters::Source::Power, "skin parse: a bar may show the engine's power");
        const Parsed boostScale = Parse("[skin]\nsize=600x400\n[element.s]\ntype=scale\nsource=boost\natlas=d.png\ncell=9x14\nat=0,0\nsize=150\nmin_angle=-135\nmax_angle=135\n");
        Check(boostScale.ok && boostScale.def.elements[0].source == meters::Source::Boost && boostScale.def.elements[0].type == meters::ElementType::Scale,
              "skin parse: a scale may be a boost gauge's (source=boost), with no unit=rpm", "%s", Dump(boostScale).c_str());
        const Parsed twin = Parse(boost + "requires=boost2\n");
        Check(twin.ok && twin.def.elements[0].requireBits == (32u | 512u), "skin parse: requires=boost2 needs a second turbo, and so a turbo too", "%s", Dump(twin).c_str());

        const std::string arc = "[skin]\nsize=600x400\n[element.a]\ntype=arc\nsource=boost\ncentre=75,225\nradius=50\nthickness=8\nmin_angle=-135\nmax_angle=135\n";
        const Parsed ar = Parse(arc + "max_value=auto\ncolour=E03030\nsmooth=150\nrequires=boost2\n");
        const meters::SkinElement* a = ar.ok ? &ar.def.elements[0] : nullptr;
        Check(a && a->type == meters::ElementType::Arc && a->source == meters::Source::Boost && a->autoRange && a->radius == 50.0f && a->thickness == 8.0f &&
                  a->colourR == 0xE0 && a->smoothMs == 150.0f && a->requireBits == (32u | 512u),
              "skin parse: an arc reads whole: source, centre, radius, thickness, angles, max_value=auto, colour, smooth, requires", "%s", Dump(ar).c_str());
        const Parsed arFixed = Parse(arc + "max_value=2\n");
        Check(arFixed.ok && !arFixed.def.elements[0].autoRange && arFixed.def.elements[0].maxValue == 2.0f, "skin parse: an arc may end at a fixed value", "%s", Dump(arFixed).c_str());
        const Parsed arBare = Parse("[skin]\nsize=600x400\n[element.a]\ntype=arc\n");
        Check(!arBare.ok && Says(arBare, "a source, for example source=boost") && Says(arBare, "the dial's centre") && Says(arBare, "radius and thickness") &&
                  Says(arBare, "both angles") && Says(arBare, "the value at the end of the scale"),
              "skin parse: an arc missing everything gets one message for each missing key", "%s", Dump(arBare).c_str());
        const Parsed arThick = Parse(arc + "max_value=2\nthickness=120\n");
        Check(!arThick.ok && Says(arThick, "cannot be thicker"), "skin parse: an arc thicker than twice its radius is refused", "%s", Dump(arThick).c_str());
        const Parsed arAngles = Parse(arc + "max_value=2\nmax_angle=-135\n");
        Check(!arAngles.ok && Says(arAngles, "They must differ"), "skin parse: an arc whose two angles are the same is refused", "%s", Dump(arAngles).c_str());
        const Parsed arBackwards = Parse(arc + "min_value=3\nmax_value=2\n");
        Check(!arBackwards.ok && Says(arBackwards, "The minimum must be below the maximum"), "skin parse: an arc whose range runs backwards is refused", "%s", Dump(arBackwards).c_str());
        const Parsed arKey = Parse(arc + "max_value=2\nneedle=n.png\n");
        Check(arKey.ok && Says(arKey, "is not used by an arc element", 0), "skin parse: a key an arc does not have is named, as an arc's", "%s", Dump(arKey).c_str());
        const Parsed arWrongType = Parse("[skin]\nsize=600x400\n[element.a]\ntype=ring\n");
        Check(!arWrongType.ok && Says(arWrongType, "gdot or arc"), "skin parse: an unknown type lists arc among the kinds", "%s", Dump(arWrongType).c_str());
        const std::string second = "[skin]\nsize=600x400\n[element.b2]\ntype=dial\nsource=boost2\nneedle=n.png\ncentre=75,75\nmin_angle=-135\nmax_angle=135\nmax_value=auto\nrequires=boost2\n";
        const Parsed sd = Parse(second);
        Check(sd.ok && sd.def.elements[0].source == meters::Source::Boost2 && sd.def.elements[0].autoRange && sd.def.elements[0].requireBits == (32u | 512u),
              "skin parse: a dial may show the second turbo (source=boost2) on its own range (max_value=auto)", "%s", Dump(sd).c_str());
        const Parsed ss = Parse("[skin]\nsize=600x400\n[element.s2]\ntype=scale\nsource=boost2\natlas=d.png\ncell=9x14\nat=0,0\nsize=150\nmin_angle=-135\nmax_angle=135\n");
        Check(ss.ok && ss.def.elements[0].source == meters::Source::Boost2 && ss.def.elements[0].type == meters::ElementType::Scale,
              "skin parse: a scale may be the second turbo's (source=boost2), with no unit=rpm", "%s", Dump(ss).c_str());
        const Parsed badSource = Parse("[skin]\nsize=600x400\n[element.s2]\ntype=dial\nsource=boost3\nneedle=n.png\ncentre=75,75\nmin_angle=-135\nmax_angle=135\nmax_value=2\n");
        Check(!badSource.ok && Says(badSource, "boost, boost2, power"), "skin parse: an unknown source lists boost2 among the sources", "%s", Dump(badSource).c_str());
        const Parsed autoBoost = Parse(boost + "max_value=auto\n");
        Check(autoBoost.ok && autoBoost.def.elements[0].autoRange, "skin parse: a boost dial may say max_value=auto (its end follows the car's maximum boost)", "%s", Dump(autoBoost).c_str());
        for (const char* name : {"glat", "gfwd", "tyre_rl", "tyre_rr", "tyre_fl", "tyre_fr", "tire_fl"}) {
            const Parsed p = Parse(std::string("[skin]\nsize=600x400\n[element.d]\ntype=digits\nsource=") + name + "\natlas=d.png\ncell=10x16\nat=0,0\n");
            char label[160];
            snprintf(label, sizeof(label), "skin parse: digits may show source=%s", name);
            Check(p.ok, label, "%s", Dump(p).c_str());
        }
        const Parsed decimals = Parse("[skin]\nsize=600x400\n[element.d]\ntype=digits\nsource=glat\natlas=d.png\ncell=10x15\nat=0,0\ndigits=2\ndecimals=1\n");
        Check(decimals.ok && decimals.def.elements[0].decimals == 1 && decimals.def.elements[0].digits == 2, "skin parse: decimals=1 with digits=2 is read", "%s", Dump(decimals).c_str());
        for (const char* bad : {"4", "-1", "x", ""}) {
            const Parsed p = Parse(std::string("[skin]\nsize=600x400\n[element.d]\ntype=digits\nsource=glat\natlas=d.png\ncell=10x15\nat=0,0\ndigits=2\ndecimals=") + bad + "\n");
            char label[160];
            snprintf(label, sizeof(label), "skin parse: decimals=\"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not how many places come after the decimal point") && Says(p, "decimals=1"), label, "%s", Dump(p).c_str());
        }
        const Parsed tooMany = Parse("[skin]\nsize=600x400\n[element.d]\ntype=digits\nsource=glat\natlas=d.png\ncell=10x15\nat=0,0\ndigits=2\ndecimals=2\n");
        Check(!tooMany.ok && Says(tooMany, "at least one place before the decimal point"), "skin parse: all places after the decimal point is refused");
        const Parsed digits = Parse("[skin]\nsize=600x400\n[element.d]\ntype=digits\nsource=torque\natlas=d.png\ncell=10x16\nat=0,0\n");
        Check(digits.ok && digits.def.elements[0].source == meters::Source::Torque, "skin parse: digits may show the engine's torque");
    }

    // The zone: a coloured arc at the rev limit, on a dial's scale.
    {
        const std::string zone = "[skin]\nsize=300x300\n[element.z]\ntype=zone\nsource=rpm\nunit=rpm\ncentre=150,150\n"
                                 "radius=76\nthickness=6\nmax_value=9000\nmin_angle=-135\nmax_angle=135\n";
        const Parsed good = Parse(zone);
        const meters::SkinElement* z = good.ok ? &good.def.elements[0] : nullptr;
        Check(z && z->type == meters::ElementType::Zone && z->radius == 76.0f && z->thickness == 6.0f && z->zoneWidth == 1000.0f &&
                  z->colourR == 235 && z->colourG == 70 && z->colourB == 60 && z->colourA == 255 && z->hasCentre,
              "skin parse: a zone reads whole, with 1000 rpm and red as its defaults", "%s", Dump(good).c_str());
        const Parsed coloured = Parse(zone + "colour=#00ffAA80\nzone_width=500\n");
        const meters::SkinElement* c = coloured.ok ? &coloured.def.elements[0] : nullptr;
        Check(c && c->colourR == 0 && c->colourG == 255 && c->colourB == 170 && c->colourA == 128 && c->zoneWidth == 500.0f,
              "skin parse: a colour in hexadecimal (with # and with a see-through amount) and a zone width are read",
              "%s", Dump(coloured).c_str());
        const Parsed american = Parse(zone + "color=112233\n");
        Check(american.ok && american.def.elements[0].colourR == 0x11 && american.def.elements[0].colourB == 0x33,
              "skin parse: color is read like colour");
        for (const char* bad : {"red", "12345", "GG0000", "#12345678AB", ""}) {
            const Parsed p = Parse(zone + "colour=" + bad + "\n");
            char name[160];
            snprintf(name, sizeof(name), "skin parse: the colour \"%s\" is refused with an example", bad);
            Check(!p.ok && Says(p, "is not a colour. Write six hexadecimal digits, for example colour=EB463C"), name, "%s", Dump(p).c_str());
        }
        const Parsed bare = Parse("[skin]\nsize=300x300\n[element.z]\ntype=zone\n");
        Check(!bare.ok && Says(bare, "source=rpm: a zone marks the end of the tachometer") && Says(bare, "unit=rpm") &&
                  Says(bare, "the dial's centre") && Says(bare, "radius and thickness") && Says(bare, "both angles") &&
                  Says(bare, "max_value=9000"),
              "skin parse: a zone missing everything gets one message for each thing it needs", "%s", Dump(bare).c_str());
        const Parsed speedZone = Parse("[skin]\nsize=300x300\n[element.z]\ntype=zone\nsource=speed\nunit=kph\ncentre=1,1\n"
                                       "radius=50\nthickness=5\nmax_value=300\nmin_angle=0\nmax_angle=90\n");
        Check(!speedZone.ok && Says(speedZone, "source=rpm: a zone marks the end of the tachometer"),
              "skin parse: a zone only goes with the rpm");
        const Parsed thick = Parse(zone + "thickness=200\n");
        Check(!thick.ok && Says(thick, "thickness=200"), "skin parse: an arc thicker than twice its radius is refused");
        const Parsed fixed = Parse(zone + "zone_from=8000\n");
        Check(fixed.ok && fixed.def.elements[0].zoneFrom == 8000.0f && Parse(zone).def.elements[0].zoneFrom < 0.0f,
              "skin parse: zone_from=8000 fixes the band on the scale; without it the zone follows the rev limit", "%s", Dump(fixed).c_str());
        const Parsed stepped = Parse(zone + "zone_step=500\n");
        Check(stepped.ok && stepped.def.elements[0].zoneStep == 500.0f && Parse(zone).def.elements[0].zoneStep == 0.0f,
              "skin parse: zone_step=500 starts the band at the 500 rpm mark below the car's rev limit", "%s", Dump(stepped).c_str());
        const Parsed badStep = Parse(zone + "zone_step=-5\n");
        Check(!badStep.ok && Says(badStep, "zone_step=-5"), "skin parse: a negative zone step is refused with an example");
        const Parsed beyond = Parse(zone + "zone_from=9500\n");
        Check(!beyond.ok && Says(beyond, "zone_from=9500, which is not below the end of the scale"),
              "skin parse: a zone that starts beyond the end of the scale is refused");
        const Parsed wide = Parse(zone + "zone_width=0\n");
        Check(!wide.ok && Says(wide, "zone_width=0"), "skin parse: a zone of no length is refused");
        const Parsed layer = Parse(zone + "picture=red.png\nat=0,5\n");
        Check(layer.ok && layer.def.elements[0].picture == "red.png" && layer.def.elements[0].hasAt && layer.def.elements[0].y == 5.0f,
              "skin parse: a zone may carry a picture with a place (the numbers and ticks drawn inside its sector)", "%s", Dump(layer).c_str());
        const Parsed snapped = Parse(zone + "picture=red.png\nat=0,5\nzone_snap=1000\nzone_arc=0\n");
        Check(snapped.ok && snapped.def.elements[0].zoneSnap == 1000.0f && !snapped.def.elements[0].zoneArc,
              "skin parse: zone_snap sets the step of the picture's sector and zone_arc=0 leaves the arc out", "%s", Dump(snapped).c_str());
        const Parsed nothing = Parse(zone + "zone_arc=0\n");
        Check(!nothing.ok && Says(nothing, "zone_arc=0 and no picture"), "skin parse: a zone with no arc and no picture is refused");
        const Parsed badSnap = Parse(zone + "picture=red.png\nat=0,5\nzone_snap=0.2\n");
        Check(!badSnap.ok && Says(badSnap, "zone_snap=0.2"), "skin parse: a snap step below 1 rpm is refused with an example");
        const Parsed noPlace = Parse(zone + "picture=red.png\n");
        Check(!noPlace.ok && Says(noPlace, "a place for its picture"), "skin parse: a zone's picture needs a place");
        const Parsed sameAngle = Parse(zone + "max_angle=-135\n");
        Check(!sameAngle.ok && Says(sameAngle, "must differ"), "skin parse: a zone's equal angles are refused");
        // The owner's effects of 2026-12-04: a dashed yellow band before the red zone, lit while the rpm is in it; the red zone lit and flashing.
        const Parsed warn = Parse(zone + "zone_step=500\nzone_before=1000\ndash=9,6\nlit_colour=FFD23C\nlit_thickness=10\nlit_blink=8\n");
        const SkinElement& w = warn.def.elements.empty() ? SkinElement() : warn.def.elements[0];
        Check(warn.ok && w.zoneBefore == 1000.0f && w.dashOn == 9.0f && w.dashOff == 6.0f && w.hasLit && w.litR == 0xFF && w.litG == 0xD2 && w.litB == 0x3C &&
                  w.litThickness == 10.0f && w.litBlinkHz == 8.0f,
              "skin parse: zone_before, dash, lit_colour, lit_thickness and lit_blink are read", "%s", Dump(warn).c_str());
        const Parsed litDefault = Parse(zone + "lit_colour=EB463C\n");
        Check(litDefault.ok && litDefault.def.elements[0].litThickness == litDefault.def.elements[0].thickness && litDefault.def.elements[0].litBlinkHz == 0.0f,
              "skin parse: a lit arc is as thick as the zone and steady unless told otherwise");
        const Parsed blinkAlone = Parse(zone + "lit_blink=8\n");
        Check(!blinkAlone.ok && Says(blinkAlone, "no lit_colour"), "skin parse: lit_blink without lit_colour is refused (nothing would light up)");
        const Parsed badDash = Parse(zone + "dash=0,6\n");
        Check(!badDash.ok && Says(badDash, "dash=0,6"), "skin parse: a dash of no length is refused with an example");
        const Parsed fastBlink = Parse(zone + "lit_colour=EB463C\nlit_blink=60\n");
        Check(!fastBlink.ok && Says(fastBlink, "lit_blink=60"), "skin parse: a flash faster than 30 a second is refused");
        // The owner's second look: the lit arcs inside the dial, glowing, the yellow one staying lit above its band.
        const Parsed inner = Parse(zone + "lit_colour=FFE23A\nlit_radius=96\nlit_thickness=14\nlit_glow=6\nlit_above=1\n");
        Check(inner.ok && inner.def.elements[0].litRadius == 96.0f && inner.def.elements[0].litGlow == 6.0f && inner.def.elements[0].litAbove,
              "skin parse: lit_radius, lit_glow and lit_above are read", "%s", Dump(inner).c_str());
        Check(litDefault.def.elements[0].litRadius == litDefault.def.elements[0].radius && litDefault.def.elements[0].litGlow == 0.0f &&
                  !litDefault.def.elements[0].litAbove,
              "skin parse: without them the lit arc lies over the zone, with no halo, lit only inside the zone");
        const Parsed aboveAlone = Parse(zone + "lit_above=1\n");
        Check(!aboveAlone.ok && Says(aboveAlone, "no lit_colour"), "skin parse: lit_above without lit_colour is refused");
        const Parsed bigGlow = Parse(zone + "lit_colour=FFE23A\nlit_glow=80\n");
        Check(!bigGlow.ok && Says(bigGlow, "lit_glow=80"), "skin parse: a halo wider than 50 pixels is refused");
        const Parsed badAbove = Parse(zone + "lit_colour=FFE23A\nlit_above=yes\n");
        Check(!badAbove.ok && Says(badAbove, "lit_above=yes"), "skin parse: lit_above takes 0 or 1");
        const Parsed badBefore = Parse(zone + "zone_before=-1\n");
        Check(!badBefore.ok && Says(badBefore, "zone_before=-1"), "skin parse: a negative zone_before is refused");
    }

    // Structure.
    {
        const Parsed twice = Parse("[skin]\nsize=100x100\n[element.A]\ntype=image\npicture=a.png\nat=0,0\n"
                                   "[element.a]\ntype=image\npicture=b.png\nat=0,0\n");
        Check(!twice.ok && Says(twice, "[element.a] appears twice"), "skin parse: two elements with one name (any letter case) are refused");
        const Parsed second = Parse("[skin]\nsize=100x100\n[skin]\nsize=200x200\n");
        Check(!second.ok && Says(second, "a second [skin] section"), "skin parse: a second [skin] is refused");
        const Parsed open = Parse("[skin\nsize=100x100\n");
        Check(!open.ok && Says(open, "no closing ]"), "skin parse: a heading without ] is refused");
        const Parsed badId = Parse("[skin]\nsize=100x100\n[element.]\ntype=image\n[element.a b]\ntype=image\n");
        Check(!badId.ok && Says(badId, "no usable name after element"), "skin parse: an element with no usable name is refused");
        std::string many = "[skin]\nsize=100x100\n";
        for (int i = 0; i < 65; ++i) {
            char section[160];
            snprintf(section, sizeof(section), "[element.e%d]\ntype=image\npicture=a.png\nat=0,0\n", i);
            many += section;
        }
        const Parsed tooMany = Parse(many);
        Check(!tooMany.ok && Says(tooMany, "more than 64 elements"), "skin parse: a 65th element is refused");
        const Parsed big = Parse(std::string(70 * 1024, ';'));
        Check(!big.ok && Says(big, "most a skin.ini may be"), "skin parse: a skin.ini over 64 KB is refused");
        const Parsed before = Parse("size=100x100\n[skin]\nsize=100x100\n[element.i]\ntype=image\npicture=a.png\nat=0,0\n");
        Check(before.ok && Says(before, "keys before the first [section] are ignored", 0),
              "skin parse: a stray line before the first section is a note");
        const Parsed longName = Parse("[skin]\nname=" + std::string(200, 'n') + "\nsize=100x100\n[element.i]\ntype=image\n"
                                      "picture=a.png\nat=0,0\n");
        Check(longName.ok && longName.def.name.size() == 60, "skin parse: a very long name is cut to 60 characters");
    }

    // Several mistakes at once are all reported, in file order.
    {
        const Parsed p = Parse("[skin]\nsize=nope\n[element.a]\ntype=gauge\n[element.b]\ntype=dial\nsource=gear\n");
        int fatalCount = 0;
        for (const SkinMessage& m : p.messages) fatalCount += m.fatal ? 1 : 0;
        Check(!p.ok && fatalCount >= 3 && p.messages.size() >= 3 && p.messages[0].line == 2 && p.messages[1].line == 4,
              "skin parse: every mistake is reported in one go, in the order of the file", "%d fatal\n%s", fatalCount,
              Dump(p).c_str());
    }
}

}  // namespace mtr
