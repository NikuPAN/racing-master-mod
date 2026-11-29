# Changelog: speedometer and tachometer (hud)

Separate from the music player's releases. Tags are `hud-vX.Y.Z`.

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
