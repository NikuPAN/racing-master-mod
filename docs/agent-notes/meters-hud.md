---
name: meters-hud
description: What the game's own in-race meter looks like (speed, gear, rpm bar), measured from the owner's 8 screenshots of 2026-11-27: where each part sits, its colours and states, and what the screen reader can rely on
type: reference
---

Source: eight window captures by the owner (2554-2561 x 1356-1364 pixels: close to the 2558 x 1360
back buffer, each a few pixels off) of one race at Yas Marina in a Lamborghini Veneno, in the chase
view (1, 2, 3, 8), a low front view (4), the bonnet view (5) and the cockpit view (6, 7). They show
the player ID, so **they are not in the repository**; only the measurements are. Measured with
System.Drawing on the captures; positions vary by about 4 px between captures.

## The meter (identical in every camera view, top centre)

All numbers are for a 2558 x 1360 frame.

| Part | Where | What it shows |
|---|---|---|
| Gear | x 1088-1122, y 36-76 (about 34 x 39) | one digit, 1 to at least 4 (the cockpit's own 3D dash shows 7 and other numbers: never read that, it is the car model, not the HUD) |
| Speed | x 1182-1371, y 16-78 (three digits, each about 53-57 wide, 58 tall; a "1" is narrower) | whole number, **km/h** (the label under it reads 公里/時, y 85-99) |
| RPM bar | x about 1090-1468 (378 wide), y about 120-142 (22 tall, a trapezoid narrower at the bottom, tick marks inside) | the tachometer: fills from the left |

Colours (this track and time of day; the yellow panel is translucent and changes with what is behind it):
- Panel behind the digits: yellow, e.g. RGB 207,204,119. Digit ink: black, RGB 4,4,4.
- **Leading zeros are muted**: at a standstill all three digits of "000" are drawn dim (darkest pixel
  about RGB 103,90,48), and in "038" the first 0 is dim and "38" is black. A reader must treat a
  dim digit as a digit.
- Bar, empty part: dark grey RGB 96,96,99. Filled part: **white** RGB 255,255,255, growing from the
  left (gear 3 at 136 km/h: about 55 %; gear 2 at 52 km/h: about 7 %; drifting in gear 4 at 130 km/h:
  empty). At the redline **the whole filled part turns red**, RGB 255,0,60 (image 3, 141 km/h in gear 3:
  the bar red from end to end).

Everything else on the HUD is not a meter and is not read: the "N %" value left of the gear (grows
through the race, 0 to 67 % in these shots), the lap "1/1", the grey TCS / ABS indicators (they read
AYC / ABS while drifting), the FR / AERO / RE row under the bar, the drift arc and its banner ("維持甩尾
1.36秒") at the right while drifting, the distance and position boxes.

## What the screen reader can rely on, and what it cannot

- A fixed rectangle per part, found by the owner at calibration (the captures differ by a few pixels
  and the meter scales with the window, so nothing is hard-coded).
- Speed: three dark glyphs on a bright panel. Ink is anything clearly darker than the panel around
  it, which takes in the dim zeros. The label under the digits (y 85-99) must be outside the rectangle.
- Gear: one dark glyph in the same way.
- RPM: sample one row a third of the way down the bar; each column is lit (white or red) or empty
  (dark grey); the fraction is the lit length over the whole length; red means "at the redline".
- **The speed digits glitch** while drifting and at speed (image 7: "08" then a distorted third digit,
  the gear glyph overlaid by another): single-frame misreads happen in the game's own picture, so the
  reader needs the plausibility filter in the plan (no jump a car cannot make in a frame, and a
  digit must look the same on two frames before it is believed).

## Not seen yet (ask the owner when it matters)

- Reverse and neutral: how R and N are drawn in the gear place.
- A game set to mph (this one is km/h), another window size or UI scale (does the meter scale with the
  window and stay centred at the top?), the HUD with some elements switched off.
- The bar in a turbo or nitro state, if it looks different.

**Why:** the reader was blocked until the in-race meter had been seen; this is what it showed.

**How to apply:** write the reader against these facts and, for its tests, against a fake meter in
the test host that draws the same parts (two-tone bar, dim leading zeros, yellow panel). If real
crops are ever used as test fixtures they stay in `docs/agent-notes/local/` (gitignored): they are
NetEase art and show the player ID elsewhere in the frame.
