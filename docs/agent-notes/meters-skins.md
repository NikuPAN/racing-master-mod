---
name: meters-skins
description: The skin format of the meters mod (skin.ini and PNG pictures), what each key means, every check the loader makes, the limits, and where skins live
type: reference
---

A skin is a folder with `skin.ini` and PNG pictures, made with an image editor and a text editor.
Code: `src/meters/skin.h` (data model, limits), `skin_parse.cpp` (the text), `skin_load.cpp`
(folder, pictures, checks between them). Drawing a loaded skin is a later piece; nothing in these
files touches Direct3D, so they are all tested without a GPU (`tools/testhost/meters/`, run 48).

**Rule for every skin:** it only re-draws what the game already shows. The sources are the game's
speed, the game's tachometer fraction and the game's gear. Nothing else exists to ask for.

## The file

```ini
[skin]
name=Night drive             ; shown in the list (the folder's name when missing)
author=Someone
size=420x300                 ; REQUIRED: the area the skin fills, in pixels at 100 %, 16 to 4096

[element.speed_dial]         ; a name of letters, digits, _ and -, up to 40; each is unique (any case)
type=dial                    ; REQUIRED: image, dial, digits or bar
source=speed                 ; speed, rpm or gear (what each type allows is below)
unit=mph                     ; speed: kph (default) or mph. rpm: rpm (real numbers) or fraction (default)
face=speed_face.png          ; dial: optional background picture
at=0,0                       ; top-left of the face / picture / first digit
needle=needle.png
pivot=12,150                 ; where the needle turns, in the needle picture (default: its middle)
centre=150,150               ; where that point sits on the skin (default: the middle of the face)
min_value=0
max_value=300                ; the speed at the end of the scale (rpm: 0 to 1, fixed)
min_angle=-135               ; degrees clockwise from straight up
max_angle=135
```

| type | sources | needs | optional |
|---|---|---|---|
| `image` | none | `picture`, `at` | |
| `dial` | speed, rpm | `source`, `needle`, `min_angle`, `max_angle`, speed: `max_value`; with a `face`: `at`; without: `centre` | `face`, `pivot`, `centre`, `min_value`, `unit` |
| `digits` | speed, gear | `source`, `atlas`, `cell=WxH`, `at` | `digits` (1 to 6, default 3 for speed and 1 for gear), `leading_zeros=0/1`, `align=centre` (default right), `spacing`, `unit` |
| `bar` | speed, rpm | `source`, `picture`, `at`, speed or rpm in rpm: `max_value` | `min_value`, `direction=right/up`, `unit` |
| `zone` | rpm (with `unit=rpm`) | `source=rpm`, `unit=rpm`, `centre`, `radius`, `thickness`, `max_value`, both angles | `min_value`, `colour` (default red `EB463C`), `zone_width` (default 1000), `zone_from` (fixed start, rpm), `zone_step`, `zone_snap`, `zone_arc`, `picture`/`at`, `zone_before`, `dash`, `lit_colour`, `lit_radius`, `lit_thickness`, `lit_glow`, `lit_above`, `lit_blink` |

The **atlas** is one row of equal cells: `0123456789`, or for the gear `0123456789NR` (12 cells) or `0123456789NRDV` (14 cells: D is a car with one forward gear, an electric car; V a variable gearbox; with 12 cells nothing is drawn for D and V).
Digits are right-aligned. The gear is shown as its number, `N` for neutral and `R` for reverse.

**The rpm comes as a fraction** (0 at the empty end of the game's own tachometer, 1 at its full end): the game's
meter shows no number of revolutions and never says the car's rev limit. A skin can keep it a fraction (the default),
or **`unit=rpm`** for real revolutions per minute: the value is then the engine's speed as a fraction of the **car's own rev limit,
read from the game** (`meters-memory.md`) times that limit, so a dial can carry the numbers real tachometers do, 0 to 9 for x1000 rpm.
When the game's limit cannot be read the typed `[meters] rev_limit=9000` in settings.ini is used instead; with neither, and not in the
demo, the element is hidden and the log says so. The demo drive pretends to be a car with 8500 rpm. (2026-11-27 the owner approved
numbers beyond what the game's own meter shows; the numbers are now the game's own, not derived from a typed limit.) Digits still
cannot show the rpm (refused, with that reason): a dial or a bar carries it.

**One skin for every kind of car: `rev_limit_range=MIN-MAX`** (any element, rpm, both ends included; 2026-11-28, the owner's request:
the game has cars from about 9000 rpm (the AE86 revs to 13000, some electric cars past 20000), and a dial's scale is a picture). An element
with the key is drawn only while the car's own rev limit (from the game, else the typed `[meters] rev_limit`, in the demo 8500) lies in the
range; with no limit known it stays hidden. Put a tachometer dial and its zone for each scale in the skin, each with its range, and keep the
hub cap and the gear (no range) once. Ranges should follow each other without gaps (`1-9000`, `9001-12000`, ...): a limit that falls in none
shows no tachometer. The check is `RevRangeAllows` in `skin.h`, tested in `meterstest_skin.cpp`.

**The same for the speedometer: `top_speed_range=MIN-MAX`** (any element, km/h, both ends included; 2026-11-29, the owner's request: rally
cars needed a 0-240 dial, sport and performance cars 0-320, race cars 0-420; the samples now use 0-260 Sport, 0-300 Performance, 0-360 Extreme). An element with the key is drawn only while the car's top
speed lies in the range. The mod takes the top speed from the game's own number for the car when it can read a plausible one (120 to 700 km/h;
no such getter has been decoded yet, see `meters-memory.md`); otherwise it guesses 320 (so the 281-330 dial) and switches to the 331 and up dial once the car has gone faster than 330
(`EffectiveTopSpeed` in `skin_draw.cpp`). The samples use `1-280`, `281-330`, `331-1000` (the owner's scales of 2026-11-29: 260 Sport, 300 Performance, 360 Extreme; a car with no class read is guessed to 300 and then 360 past 330 km/h). The check is `TopSpeedAllows` in `skin.h`.

**The zone** is the coloured end of the scale: an arc that runs from `zone_width` rpm below the rev limit up to the
limit, on the scale of the dial it sits over (give it the same `centre`, `min_value`/`max_value` and angles; `radius` is
its outer edge and `thickness` its width, stroked along the middle). It is its own element, drawn where the limit is, so
a face picture carries no red zone of its own and the zone moves with the limit. Draw order is file order: put the zone
after the dial it sits over.

**`zone_from=8000`** (2026-11-29, the owner's request) makes the zone a fixed band on the scale: from that value up to `max_value`,
whatever the car's rev limit, so it can mark serious over-revving (the samples start it at the scale's second-last number: 8000 on a 9000 scale).
It must be below `max_value`. Without it the zone follows the rev limit as described above.

**`zone_step=500`** (2026-11-29, the owner's answer) is what the samples use now: the zone starts at the multiple of that many rpm just below the car's own rev
limit and runs to the end of the dial (7300 rpm on a 0-9000 dial: 7000 to 9000; never narrower than one step). The faces carry no red of their own.
A zone may also carry a `picture` and an `at` (the same place as the dial's face): the picture is drawn only inside the zone's sector (a fan of triangles from `centre`, textured with the picture), after the arc. The samples give each zone a `rpm_red_<scale>.png`, the same numbers and ticks in red (a little fatter than the white ones so their edges cover them), so the numbers and ticks inside the band turn red (the owner's request, 2026-11-29).
`zone_snap=1000` (2026-11-29, after the owner saw a "7" half white and half red at a 7000 rpm limit) moves the picture's sector start half a step before the first multiple of that step at or above the zone's start, so a number or tick at the start lies wholly inside the sector and the one before it wholly outside: 7000 on a 0-9000 dial with a step of 1000 starts at 6500. `zone_arc=0` leaves the coloured arc out, so a second zone element can carry only a picture with a step of its own. The samples use two pictures per scale: the red ticks (snap = the tick step, so no tick is cut) in the zone that draws the arc, and the red numbers (snap = the label step) in a second zone with `zone_arc=0`. The speed digits (`align=centre` on a digits element puts the shown digits in the middle of their places; the samples use it, 2026-11-29) drop the fraction as the game's own number does (154.9 shows 154).

**Shift-light effects (the owner, 2026-12-04):** `zone_before=1000` turns a zone into the band of that many rpm just below where it would
otherwise start, so with the red zone's own keys (`zone_step=500`) it ends exactly where the red zone begins: a warning band. `dash=9,6` draws
the arc dashed (dash, then gap, in skin pixels along the arc, 1 to 200 each). `lit_colour=FFE23A` lights the zone while the car's rpm is inside
it: a solid arc `lit_thickness` pixels wide (default `thickness`) whose outer edge is at `lit_radius` (default `radius`; a smaller one puts the
arc inside the dial, in line with the zone), drawn before the zone's picture so red numbers stay on top. A zone that runs to the end of the scale
(the red zone) is lit from its start upward; `lit_above=1` keeps any zone lit above its band too (the yellow one stays on in the red zone).
`lit_glow=6` draws a soft halo of that many pixels on each side (two wider, fainter arcs under the solid one; 0 to 50). `lit_blink=8` flashes
it that many times a second (0 steady, at most 30), from the tick clock (from the frozen demo time in the test host), so every frame of a flash
agrees. `lit_*` keys without `lit_colour` are refused, since nothing would light. The pro skin, second round (the owner: "not blinking on the
ring but drawing an arc like my initial design", brighter than the text): `rpm_warn` dashed yellow on the rim, lit `FFE23A` at radius 96,
14 px, steady, `lit_above=1`; `rpm_zone` lit `FF2D2D` at radius 96, 14 px, flashing 8 times a second. Neither has a glow any more (the owner, after
seeing it in the game: "remove the outer border of the arc when on red zone rpm", then the same for the yellow one before the 0.5.0 release);
`lit_glow` stays in the format for other skins. The first round (lit on
the rim, 10 px) was replaced. The `normal` skin has the same two elements since 2026-12-04 (the owner: "make normal skin
has the new rpm effect too"); its tachometer has the pro's geometry (radius 152, a 320 px scale), only the centre differs (394,175). The test host's `RACING_MASTER_MOD_TEST_DEMO_RPM=<fraction>` holds the demo's rpm (run 53k: the redline).

## The scale element and the automatic range (2026-11-30)

A tachometer that fits every car without a picture for each range. Three pieces, all for `source=rpm` / `unit=rpm`:

- **`max_value=auto`** on a dial or a zone: the end of the scale follows the car's rev limit, rounded to the nearest multiple of `auto_round` rpm (default 1000, a half goes up) plus
  `auto_extra` rpm (default 1000). The owner's rule: 7300 gives 8000, 7500 gives 9000, 8600 gives 10000, 9000 gives 10000. Hidden while the limit is not known. `AutoRpmMax` in `rpm_scale.cpp`.
- **`type=scale`**: the ticks and numbers of that range, made by the mod (`src/meters/rpm_scale.cpp`, pure code, tested without a GPU) into a picture of `size` x `size` pixels at `at`, once per
  range (a cache of eight), uploaded and reused. Keys: `atlas` (the digits 0 to 9 in one row of `cell`-sized cells; only its transparency is used) and `cell`, `at`, `size`, `centre`,
  `min_angle`/`max_angle`, `radius` (where the ticks end, default 0.46 of the size), `tick_colour`, `number_colour`, `colour` (the red end) and `zone_step` (where the red end starts: the multiple of
  that many rpm below the car's rev limit), `auto_round`/`auto_extra`. A number every 1000 rpm up to a gauge of 16000, every 2000 above it; a long tick at each number, a middle one every half
  step, a short one every quarter step (every half step above 16000). The red end is two more pictures (red ticks, red numbers) shown inside the red zone's sector, as zone pictures are. Draw the
  rim and face as an ordinary `image` below it, the arc as a `zone`, the needle as a `dial` without a face.
- **`low_part=0.28,0.14` and `low_part_above=16000`** (the same on the scale, the zone and the dial): on a gauge whose last mark is above 16000 rpm the first 28 % of the range (rounded to a number)
  takes only 14 % of the dial's sweep, with only the long and middle ticks, shorter and thinner, and numbers 0.55 as large (the owner, 2026-11-30: an electric motor has no torque at low rpm, like
  the Stack racing tachometer he sent). `MakeScaleMap` and `AngleForRpm` give the angle for every part (ticks, needle, zone), so they always agree.

`skins/normal` uses all three. The rest of the format is unchanged; `rev_limit_range` still works for skins that want a picture per range.

## The pro skin's elements (2026-12-01)

For the numbers beyond speed, revs and gear (`src/meters/gamemem/pro_data.h`, `docs/agent-notes/meters-capture.md`):

- **New sources**: `boost` (the turbo's boost as a share of the car's maximum, 0 to about 1; a dial with `min_value=0`, `max_value=1`), `power` (the engine's live power in kilowatts; give `max_value`, e.g. 800) and
  `torque` (newton metres), for dials, bars and digits.
- **`picture_psi=`** on a `type=image` element: the picture shown instead of `picture` when `[meters] boost_unit=psi` (the pro skin's boost face carries a turbo icon and the word bar, or psi in this one). The scale's numbers switch to psi on their own (whole numbers); the needle's range is the car's maximum boost in either unit. **A boost scale always has five numbers** (the owner, 2026-12-02): 0 and four equal steps to the car's own maximum (not rounded up), each printed with one decimal (rounded half up: a 3.0 bar car reads 0 0.8 1.5 2.3 3.0, a 2.0 bar car 0 0.5 1.0 1.5 2.0); the ticks sit at the exact positions. In psi a 2.0 bar car reads 0 7 15 22 29.
- **`picture_extra=`** on a `type=bar` element (2026-12-06): the picture shown instead of `picture` while the car's extra output is on (the Supra A80's x1.4 switch, `boost2` in the reading; no other car has shown one). Filled the same way as `picture`. The pro skin's power bar turns blue with it (`power_fill_extra.png`), the owner's choice after the A80's second gauge (0.6.0) looked fake. Bars only: on another element the key is a note.
- **A power bar may say `max_value=auto`** (`type=bar`, `source=power`; the pro skin does): it fills to the car's own claimed maximum power, which the mod reads as the sum of the game's `GetEngineMaxmumPower`, `GetElectricalEngineMaxmumPower` and `GetSecondElectricalEngineMaxmumPower` (what `GetEngineHorsepower` adds up). With no maximum read the bar has no fill. Any other bar refuses `auto`.
- **`requires=boost`** (also `tyres`, `g`, `power`, several with commas) on any element: drawn only while the car gives that data. A car has a turbo when the game's own charge type is not 0, so a boost gauge
  built from `requires=boost` elements is not drawn for a naturally aspirated or electric car (nor the Ford GT, whose settings hold a leftover 1.6 bar).
  `requires=boost2` (2026-12-05): only on a car with a second turbo (the Supra A80; `meters-capture.md`), shown from that model's first kick-in until the game closes; it implies `boost`.
- **`source=boost2`** (2026-12-05): the second turbo, for a dial, a scale or an arc. With `max_value=auto` it is in bar on its own fixed range, -0.5 while out and 2.0 while in (the game holds
  only in or out; the owner read those two values in the game's own display), and a `type=scale` with it prints -0.5 0 0.5 1.0 1.5 2.0 (psi -7 0 7 15 22 29; `BoostMarksSecond` in
  `rpm_scale.h`). A negative number gets a minus sign drawn by the mod, so the boost atlas keeps its 11 cells. A dial on it sweeps over at least 250 ms, as a turbo spools.
- **`type=arc`** (2026-12-05): a solid arc in `colour`, `thickness` pixels wide, its outer edge at `radius` around `centre`, from `min_angle` to the angle of the value on `min_value`..`max_value`
  (nothing at or below `min_value`); `source` any number a dial takes, `max_value=auto` as on a dial (for `source=boost`, the boost gauge's own end), `smooth`. Drawn by the mod, no picture.
- **`type=tyres`**: four squares coloured blue below `cold` degrees Celsius (default 60), green up to `hot` (95), red above (optional `warm`, with `warm_colour`: a yellow band from `warm` up to `hot`, red from `hot` on; the pro skin uses cold=50, warm=80, hot=99, the owner 2026-12-01); `cell=WxH`, `spacing`, `radius` (corners), `layout=row` (front left, front right, rear
  left, rear right in a line) or `layout=grid` (front pair above, rear pair below), colours `cold_colour`, `ok_colour`, `hot_colour`. Labels are a picture of your own over it (the sample's `tyre_labels.png`).
- **`type=gdot`**: a ring (`centre`, `radius`) with a cross and a dot (`dot` pixels, `colour`) that moves with the car's G-force, `max_g` g to the ring (default 2; the pro skin uses 5, the owner 2026-12-01: corners reach 4 to 5 g); `rings=1,3` draws faint inner rings at those g values instead of the single ring at half of max_g (the pro skin: rings at 1, 3 and the outer ring at 5 g, numbers on the face picture); it shows the force the driver feels
  (out to the side in a corner, forward when braking, back when accelerating); `flip_x`, `flip_y`, `smooth`, `ring_colour`. The face behind it is an ordinary picture.
- The sample `skins/pro` (470 x 470): the combined dial (gear in the upper half, speed in three digits in the lower half, a small power bar with its figure under it, no speedometer) with a column on its left:
  a numbered boost gauge (0 to 100 percent of the car's maximum), the tyres as a two by two marked FL, FR, RL, RR (squares 42 x 63 px, 50 % larger since 2026-12-01), and the G meter on the same dark face. The demo drive makes up all of these numbers.
  The three dark faces and the power bar's frame are 60 % opaque (the `normal` skin's faces too, and the dark square behind its gear) (the owner asked for "40 % opacity" on 2026-12-01 and found it too faint on 2026-12-02; `$faceAlpha` in `tools/make-sample-skins.ps1`, written with `SourceCopy` over the metal rim so the rim, ticks, numbers and needles stay solid), so the game shows through a little. The boost and G gauges sit against the dial's edge (10 px closer than before).
  **A twin-turbo car** (the A80, 2026-12-05): once the car model's second turbo has come in (`kHasBoost2`), a second boost gauge appears above the first, in the space left of the tyres (`boost2_face`,
  `boost2_scale`, `boost2_dial`, `boost2_hub` at 0,0, the first gauge's pictures, `requires=boost2`): -0.5 0 0.5 1.0 1.5 2.0, the needle at -0.5 while the second turbo is out and at 2.0 while it is in. The first gauge stays
  the small turbo on the car's own range (the A80's ends at 1.0 bar). The owner first asked for one gauge with the second turbo as the needle and the first as a red `type=arc` inside it; after seeing it in the game the
  owner chose two gauges ("one gauge trying to display two turbo reading might not look good"); `type=arc` stays in the format but no sample skin uses it. The three small gauges (second turbo, first turbo, G meter) sit 10 px apart at y 0, 160 and 320 (the owner, 2026-12-05: the first turbo's gauge moved down 10 px, on one-turbo cars too). Runs 53m and 53n (`RACING_MASTER_MOD_TEST_DEMO_BOOST2=0|1`) save
  `meters-pro-twin-out.png` and `meters-pro-twin-in.png`.

## What the loader checks, and says

All messages name the line (`skin.ini line 9: "max_angle=abc" is not a number. Write for example
max_angle=135.`), the key and an example, so a skin maker can fix the file without reading code.
**Fatal** messages stop the skin; **notes** (typos, a picture sticking out) let it load.

- Fatal: no `[skin]` or no `size`; no elements; a bad number, point, size, switch, source, unit or
  type; a missing required key (one message per missing thing, naming the element); a dial for the
  gear, digits for the rpm; equal angles; an empty value range; two elements with one name; more
  than 64 elements; a `skin.ini` over 64 KB; a heading with no `]`.
- Fatal, pictures: a name that is not a plain `.png` file in the skin's own folder (no folder, no
  drive, no `..`, no leading dot, no `* ? " < > |`); a file that is missing (named with the element
  that wants it), not a PNG, cut short, over 16 MB, over 4096 pixels either way; all pictures
  together over 64 MB as RGBA; a pivot outside its needle picture; an atlas that is not 10, 12 or 14
  whole cells wide, or lower than its cells, or (for the gear) without the N and R cells.
- Notes: unknown keys and sections (the typo `max_angel` is named), a key that does not belong to
  the element's type, `unit` on a non-speed source, keys before the first section, an element that
  reaches outside the skin's area (with its numbers).
- Every mistake in the file is reported in one go, in file order.

Numbers are plain: digits, a sign, a dot, an exponent. `inf`, `nan` and hexadecimal are refused.

## Pictures

PNG only, decoded with stb_image from memory (`src/meters/third_party/stb_image_impl.c`, public
domain, pinned in `fetch-deps.ps1`). Pixels come back as 8-bit RGBA with **straight alpha** (not
multiplied in). Pictures are looked at by file name, once each, even when several elements use them.

## Drawing (src/meters/skin_draw.cpp)

- A **needle picture points straight up** at angle 0; it turns clockwise about its pivot, which sits on the dial's `centre`.
  The angle runs from `min_angle` at `min_value` to `max_angle` at `max_value`, and stays at the ends beyond them.
- **Digits** are the speed rounded to a whole number (in the element's `unit`), right-aligned in `digits` places; a place
  in front of the number is left blank unless `leading_zeros=1`; a speed too big for the places shows the largest
  number they can. The gear shows its number, cell 10 (N) for 0 and cell 11 (R) for -1, in the last place only.
- A **bar** shows the *clipped* part of its picture, not a squashed one: growing right it reveals the left part, growing
  up it reveals the bottom part (so a strip at the bar's start stays the same size as the bar fills).
- Everything is drawn behind the music panel, never clickable (a click on a skin goes to the game), at
  `scale` percent, in the `corner` with `margin` pixels to the screen edges it touches.
- An element whose source has no reading is skipped; with no reading at all (the game's meter is not on screen, or
  `demo=0` while the screen reader is not built) nothing is drawn and no ImGui frame is made for it.
- **Cost, measured 2026-11-25 in the test host** (`RACING_MASTER_MOD_TEST_METERS_EXPECT=perf`, a present every 0.1 ms, three
  rounds each): 0.098-0.103 ms per present with the meters off, 0.102-0.107 ms with `classic` (6 elements) and 0.102-0.111 ms
  with a second sample skin that has since been dropped (5 elements): about **0.01 ms (10 microseconds) a frame** of CPU, against a budget of 0.3 ms. This is the
  submission cost on the frame thread; the quads are small and the GPU time is not measured. Re-measure after a change to
  `skin_draw.cpp` or the overlay seam.
- Pictures are plain RGBA textures with no mip maps: a skin shown much smaller than its design size can look rough.

## Where skins live

`%LOCALAPPDATA%\RacingMasterMod\skins\<name>\skin.ini` and the pictures; `ListSkinFolders` lists the
folders that hold a `skin.ini`; `[meters] skin=<name>` chooses one (`demo=1` to see it move, until the screen reader
exists). One sample skin lives in the repository, `skins/normal` (since 2026-11-30 the only one; it replaced `classic` and `sport` and their 40 range pictures): a 240 px speedometer on the left (plain white three-digit speed, scales 0-260 Sport, 0-300 Performance and 0-360 Extreme chosen by `top_speed_range` `1-280`, `281-330`, `331-1000`, a number every 20 km/h, every 30 on 360) and a 320 px tachometer on the right made with `type=scale` and the squeezed first part above a 16000 gauge, with the gear in an amber box in its lower half, thin metal rims, the speedometer's middle 30 px above the tachometer's and the two squares 6 px into each other (all the owner's choices, 2026-11-30). Original art by `tools/make-sample-skins.ps1` (System.Drawing; nothing of the game's), checked by runs 53-53f (six screenshots in `out/screens`, one per rev limit). How they reach a player (the release zip, an install line) is not decided yet.

**Why:** skin makers are not programmers; a skin that silently draws wrong is worse than one that
refuses with the line number. The limits keep a bad or hostile skin from using the game's memory.

**How to apply:** a new key goes into the key table in `skin_parse.cpp`, this note and a test in
`meterstest_skin.cpp` together; a new check between files goes into `skin_load.cpp` with a case in
`meterstest_skin_load.cpp`. Tests write real PNG files with the small writer in
`meterstest_png.cpp`, so no image tool is needed. Never read a file that a skin names outside its
own folder.
