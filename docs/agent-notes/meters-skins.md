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
unit=mph                     ; speed only: kph (default) or mph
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
| `digits` | speed, gear | `source`, `atlas`, `cell=WxH`, `at` | `digits` (1 to 6, default 3 for speed and 1 for gear), `leading_zeros=0/1`, `spacing`, `unit` |
| `bar` | speed, rpm | `source`, `picture`, `at`, speed: `max_value` | `min_value`, `direction=right/up`, `unit` |

The **atlas** is one row of equal cells: `0123456789`, or for the gear `0123456789NR` (12 cells).
Digits are right-aligned. The gear is shown as its number, `N` for neutral and `R` for reverse.

**The rpm is a fraction** (0 at the empty end of the game's own tachometer, 1 at its full end), never
a number of revolutions: the game's meter has no such number, and a skin maps the fraction to its own
dial. Digits therefore cannot show the rpm (refused, with that reason).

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
  together over 64 MB as RGBA; a pivot outside its needle picture; an atlas that is not 10 or 12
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

## Where skins live (not built yet)

`%LOCALAPPDATA%\RacingMasterMod\skins\<name>\skin.ini` and the pictures; `ListSkinFolders` lists the
folders that hold a `skin.ini`. The two sample skins and how they get there (written out on first
start, like the music folder) are decided with the drawing.

**Why:** skin makers are not programmers; a skin that silently draws wrong is worse than one that
refuses with the line number. The limits keep a bad or hostile skin from using the game's memory.

**How to apply:** a new key goes into the key table in `skin_parse.cpp`, this note and a test in
`meterstest_skin.cpp` together; a new check between files goes into `skin_load.cpp` with a case in
`meterstest_skin_load.cpp`. Tests write real PNG files with the small writer in
`meterstest_png.cpp`, so no image tool is needed. Never read a file that a skin names outside its
own folder.
