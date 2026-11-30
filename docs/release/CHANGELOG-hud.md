# Changelog: speedometer and tachometer (hud)

Separate from the music player's releases. Tags are `hud-vX.Y.Z`.

## 0.2.0 (2026-11-30)

One skin instead of two, and a tachometer that fits every car.

- **One skin, `normal`, replaces `classic` and `sport`.** A smaller speedometer (240 px) on the left with a plain white speed number, and the bigger tachometer on the right, the two 10 px closer than before. **If your `settings.ini` says `skin=sport` or `skin=classic`, change it to `skin=normal`** (with no settings file nothing needs doing).
- **The tachometer's range follows the car.** Its last mark is the car's rev limit rounded to the nearest 1000 rpm, plus 1000: a car limited at 7300 gets a gauge to 8000, 7500 to 9000, 8600 to 10000, 9000 to 10000. The ticks and numbers are made by the mod for each range and kept, so there are no pictures to choose between. The red end still starts at the 500 rpm mark below the rev limit.
- **A gauge above 16000 rpm (electric cars) gives its first stretch a small part of the dial.** The first few thousand rpm, where such a motor has little torque, sit close together with smaller ticks and numbers, like a racing tachometer; the rest of the dial gets the room.
- Smaller download: the skin's 40 per-range pictures are gone.
- For developers: `[meters] capture=1` (off by default) writes raw windows of your own car's memory to a file while you drive, to find what else the game holds (boost, tyre temperatures, G-force). Read only, at most 96 MB a run, in `%LOCALAPPDATA%\RacingMasterMod\capture`.

Still not verified or not working, as in 0.1.0: recordings do not contain the meters (turn on NVIDIA's Desktop capture or record the whole screen); hiding while the game is paused has not been checked in the real game; exclusive full screen has not been tried.

## 0.2.0 (2026-11-30) 繁體中文

一款外觀取代兩款，轉速表也能配合每一台車。

- **只剩一款外觀 `normal`，取代 `classic` 和 `sport`。**左邊是較小的時速表（240 像素），數字是簡單的白色；右邊是較大的轉速表，兩個比以前靠近 10 像素。**如果你的 `settings.ini` 寫的是 `skin=sport` 或 `skin=classic`，請改成 `skin=normal`**（沒有設定檔的話不用做任何事）。
- **轉速表的刻度跟著車走。**最後一格是車的轉速上限四捨五入到千轉，再加一千轉：上限 7300 的車是 8000，7500 的是 9000，8600 的是 10000，9000 的是 10000。刻度和數字由模組依每個範圍畫出來並記住，不用再準備一堆圖。紅色區段還是從轉速上限下面的 500 轉那一格開始。
- **最高刻度超過 16000 轉的轉速表（電動車）把最前面一段縮小。**馬達在低轉速幾乎沒有扭力，所以最前面的幾千轉擠在錶盤的一小段，刻度和數字也比較小，像賽車用的轉速表；錶盤其餘的地方留給常用的轉速。
- 下載更小：外觀裡 40 張各範圍的圖不見了。
- 給開發者：`[meters] capture=1`（預設關閉）會在你開車時，把你自己那台車的原始記憶體片段寫進檔案，用來找出遊戲還有哪些資料（渦輪增壓、輪胎溫度、G 力）。只讀，每次最多 96 MB，放在 `%LOCALAPPDATA%\RacingMasterMod\capture`。

跟 0.1.0 一樣還沒確認或做不到的事：錄影錄不到儀表（請開啟 NVIDIA 的桌面擷取，或錄整個螢幕）；遊戲暫停時隱藏儀表還沒在真正的遊戲裡確認過；還沒試過獨佔全螢幕。

## 0.1.0 (2026-11-30)

First release.

- Replaces the look of the game's speedometer and tachometer with a skin: a small speedometer on the left and a big tachometer on the right, at the bottom right of the screen. Two skins come with it, `sport` (the default) and `classic`.
- The numbers are your own car's speed, revs and gear, read from the game's memory (read only; nothing is written, no game code is changed, nothing goes online).
- The speedometer's last mark follows the car's class: Sport 260, Performance 300, Extreme 360 km/h. The tachometer's scale follows the car's own rev limit (0-9, 0-12, 0-15, 0-18 or 0-24 thousand rpm), with the last numbers in red. The gear shows D for a one-gear electric car and V for a variable gearbox (CVT); a speed above 999 shows 999.
- Hidden outside a race: car selection, the garage, the podium, loading screens, and after the race is finished. It follows your own car in multiplayer races.
- The skin is drawn in a transparent window of its own above the game. The mod puts no hook on the game's frames (no hook of any kind in this build), so NVIDIA Smooth Motion does not make it flicker.
- Skin, place, size and distance from the edges are set in `settings.ini` (see the README). With no settings file the meters are on with the `sport` skin.

Not verified, or not working:

- **Recordings do not contain the meters.** NVIDIA's and most recorders' game capture records the game's own frames, and the meters are a separate window. Turn on NVIDIA's Desktop capture, or use a recorder that captures the whole screen.
- Hiding the meters while the game is paused only works for a car that is moving; it has not been checked in the real game.
- Exclusive full screen has not been tried; the meter window may not be visible there.
- A game update can change where the numbers are in memory; the meters then stay hidden until a new version.

## 0.1.0 (2026-11-30) 繁體中文

第一個版本。

- 比賽時，在螢幕右下角顯示換了外觀的時速表（左，較小）和轉速表（右，較大）。內附兩款外觀：`sport`（預設）和 `classic`。
- 數字是你自己那台車的時速、轉速和檔位，從遊戲記憶體只讀取（不寫入、不改遊戲程式、不連網路）。
- 時速表的最高刻度跟著車的級別：Sport 260、Performance 300、Extreme 360 公里。轉速表的刻度跟著車的轉速上限，最後幾個數字是紅色。電動車（單一檔位）檔位顯示 D，無段變速（CVT）顯示 V。時速超過 999 一律顯示 999。
- 選車、車庫、領獎台、讀取畫面和比賽結束之後都會自動隱藏。多人比賽也只跟著你自己的車。
- 儀表畫在另外開的透明視窗裡，疊在遊戲上面。這一版完全不掛遊戲的畫面輸出，所以 NVIDIA Smooth Motion 不會讓它閃。
- 外觀、位置、大小和離邊緣的距離在 `settings.ini` 裡設定（見 README）。沒有設定檔時，預設開啟，用 `sport` 外觀。

還沒確認或做不到的事：

- **錄影錄不到儀表。**NVIDIA 和大部分錄影軟體的遊戲錄影錄的是遊戲自己的畫面，儀表是另一個視窗。請在 NVIDIA 開啟「桌面擷取」，或改用錄整個螢幕的軟體。
- 暫停時隱藏儀表，只對行駛中的車有效，還沒在真正的遊戲裡確認過。
- 還沒試過獨佔全螢幕，那種模式下儀表視窗可能看不到。
- 遊戲更新後，數字在記憶體裡的位置可能改變，儀表就會隱藏，要等新版本。
