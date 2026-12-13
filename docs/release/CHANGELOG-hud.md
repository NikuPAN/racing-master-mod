# Changelog: speedometer and tachometer (hud)

Separate from the music player's releases. Tags are `hud-vX.Y.Z`.

## 0.7.0 (2026-12-13)

The Supra A80's extra output, shown on the power bar.

- **The A80's second boost gauge is gone.** It copied the -0.5 to 2.0 bar dial in the A80's cockpit, but the game has no such pressure, only a switch that gives the engine 40% more output. Now the `pro` skin's power bar turns blue while that extra output is on and back to orange when it goes off.
- Skin makers get `picture_extra=` on a bar: the picture shown while the car's extra output is on.
- **Not fixed yet:** with `display=frame` and NVIDIA Smooth Motion on, the whole gauge still blinks now and then, and recordings show it too. If it bothers you, turn Smooth Motion off, or use the default `display=window`, which does not blink (but a recording of the game window alone does not show it).

Update by replacing `version.dll` and copying the `skins` folder again (the `pro` skin changed).

## 0.7.0 (2026-12-13) 繁體中文

Supra A80 的額外輸出，改用功率條顯示。

- **拿掉 A80 的第二個增壓錶。**那個錶是照著 A80 座艙裡 -0.5 到 2.0 bar 的錶做的，但遊戲裡其實沒有這個壓力，只有一個讓引擎多 40% 輸出的開關。現在改成：額外輸出觸發時，`pro` 外觀的功率條會變成藍色，結束後變回橘色。
- 製作外觀的人可以在功率條（`type=bar`）上使用 `picture_extra=`：額外輸出觸發時，改顯示這張圖。
- **還沒解決：**使用 `display=frame` 又開著 NVIDIA Smooth Motion 時，整組儀表偶爾還是會閃一下，錄影裡也看得到。介意的話，可以關掉 Smooth Motion，或改用預設的 `display=window`，這樣就不會閃（只是單獨錄遊戲視窗時錄不到儀表）。

更新時請替換 `version.dll`，並重新複製一次 `skins` 資料夾（`pro` 外觀有變動）。

## 0.6.0 (2026-12-06)

The Supra A80's second boost dial, on the `pro` skin.

- **The Supra A80 gets a second boost gauge on the `pro` skin,** above the first one, copied from the second dial in the A80's cockpit (-0.5 to 2.0 bar). Behind that dial the game has no second turbo pressure: at high revs with the throttle down it gives the engine 40% more output, and takes it away when you lift. The mod reads that switch, so the needle only rests at -0.5 while it is off and swings to 2.0 when it is on. The gauge appears the first time the extra output comes on, and stays for that car until the game closes. The first gauge shows the boost of the game's engine model, as before.
- This is for the A80 only: no other car tried so far has this switch, and another car with one would not necessarily use the same numbers. A car showing one boost gauge is not therefore a single-turbo car; the game simply keeps one boost figure for its engine.
- Skin makers get `source=boost2` (the A80's extra-output switch, drawn as a gauge), `requires=boost2`, and a new element, `type=arc` (an arc that grows with a value round a dial).
- **Fixed:** after waiting a long time on the results screen and starting the same race again with the same car, the gauge stayed hidden for the whole race. It now comes back.

Update by replacing `version.dll` and copying the `skins` folder again (the `pro` skin changed).

## 0.6.0 (2026-12-06) 繁體中文

`pro` 外觀加上 Supra A80 的第二個增壓錶。

- **Supra A80 在 `pro` 外觀上會多一個增壓錶，**位置在原本那個的上方，照著 A80 座艙裡的第二個增壓錶做（刻度 -0.5 到 2.0 bar）。其實遊戲裡並沒有第二顆渦輪的壓力：高轉速、油門踩著的時候，遊戲讓引擎多出 40% 的輸出，一收油就取消。模組讀的是這個開關，所以指針只有兩個位置：沒觸發時停在 -0.5，觸發時打到 2.0。額外輸出第一次觸發之後，這個錶才會出現，之後同一台車一直到關閉遊戲都會留著。原本的增壓錶照舊顯示遊戲引擎模型裡的增壓值。
- 這次的更新只針對 A80：目前試過的車裡沒有別台有這個開關，就算之後出現類似的車，刻度也不一定一樣。只顯示一個增壓錶的車，也不代表它只有一顆渦輪，只是遊戲為每具引擎只記一個增壓值。
- 製作外觀的人可以使用 `source=boost2`（A80 額外輸出的開關，畫成錶的樣子）、`requires=boost2`，以及新的元件 `type=arc`（繞著錶盤、隨數值伸長的弧線）。
- **修正：**在結算畫面停留很久，再用同一台車重新開始同一場比賽，整場比賽儀表都不會出現。現在會正常出現。

更新時請替換 `version.dll`，並重新複製一次 `skins` 資料夾（`pro` 外觀有變動）。

## 0.5.0 (2026-12-04)

The meters can be drawn into the game's own picture, for streaming and recording.

- **New setting `display=frame` under `[meters]`.** The meters are then drawn straight into the game's picture, so Discord sharing only the game's window, NVIDIA's game recording and OBS's Game Capture show them. The default stays `display=window`: a see-through window of its own over the game, which those captures miss (sharing or recording the whole screen shows it).
- **What `display=frame` costs:** the mod hooks the game's picture output (the default has no hook at all), and with NVIDIA Smooth Motion on the meters may flicker. The meters page explains both.
- The hotkeys (Ctrl+Shift+S, G, B, T, P) work with either setting.
- **Shift lights on the tachometer, in both skins (`normal` and `pro`).** A dashed yellow line on the rim marks the last 1000 rpm before the red zone. When the revs reach it, a solid yellow arc lights up inside the dial, in line with that line, and stays lit from there up; at the red zone a solid red arc lights up beside it and flashes. Both are brighter than the numbers on the dial. Skin makers get the keys for this (`zone_before`, `dash`, `lit_colour`, `lit_radius`, `lit_thickness`, `lit_glow`, `lit_above`, `lit_blink`).
- **Fixed:** after restarting a race from the pause menu, the gauge stayed hidden until you left the race. It now follows the new car.
- **Fixed:** with `display=frame` and NVIDIA Smooth Motion on, the whole gauge could disappear for about a second now and then. It now comes back within a twentieth of a second.

Update by replacing `version.dll` and copying the `skins` folder again (both skins changed).

Still not verified in the real game: a restart after which the game drives a new car (in the tests so far it kept the same one, and the gauge came back); the quicker return of the gauge with Smooth Motion (the moment that caused the gap did not come up in the game runs since); exclusive full screen has not been tried.

## 0.5.0 (2026-12-04) 繁體中文

儀表可以直接畫進遊戲畫面，方便直播和錄影。

- **`[meters]` 新增設定 `display=frame`。**設定後，儀表會直接畫進遊戲畫面，Discord 只分享遊戲視窗、NVIDIA 的遊戲錄影，以及 OBS 的「遊戲擷取」都看得到。預設仍是 `display=window`：儀表畫在疊在遊戲上的透明視窗裡，上述幾種擷取方式拍不到（分享或錄製整個螢幕則看得到）。
- **使用 `display=frame` 的代價：**模組必須在遊戲的畫面輸出上設置掛鉤（預設完全沒有掛鉤），而且開著 NVIDIA Smooth Motion 時儀表可能會閃爍。儀表說明頁裡有詳細解釋。
- 兩種設定下，快捷鍵（Ctrl+Shift+S、G、B、T、P）都能使用。
- **轉速表加上換檔燈（`normal` 和 `pro` 兩款外觀都有）。**錶圈上紅區前 1000 轉的位置多了一段黃色虛線。轉速一進入這段，錶盤內側對應的位置就會亮起一道黃色光弧，轉速再往上也不會熄；碰到紅區時，旁邊再亮起一道紅色光弧，快速閃爍。兩道光弧都比錶上的數字亮。製作外觀的人也可以用這幾個設定做出同樣效果（`zone_before`、`dash`、`lit_colour`、`lit_radius`、`lit_thickness`、`lit_glow`、`lit_above`、`lit_blink`）。
- **修正：**從暫停選單重新開始比賽後，儀表會一直消失，要退出比賽才會回來。現在會改讀新的那台車。
- **修正：**使用 `display=frame` 又開著 NVIDIA Smooth Motion 時，整組儀表偶爾會消失一秒左右。現在不到二十分之一秒就會回來。

更新時請替換 `version.dll`，並重新複製一次 `skins` 資料夾（兩款外觀都有變動）。

尚未在實際遊戲中確認的事：重新開始比賽後遊戲換了一台車的情況（目前測試時遊戲都沿用同一台車，儀表也有回來）；開著 Smooth Motion 時儀表更快回來這一點（之後幾次實際遊玩都沒再碰到會造成消失的狀況）；尚未測試獨佔全螢幕模式。

## 0.4.0 (2026-12-03)

The real power in the rally event.

- **In the rally event the `pro` skin's power shows what the car really gets.** Rally cars gain speed much faster than their engine's number allows, so the power read low while the car pulled hard. In the rally event the power is now worked out from the car's mass and how fast its speed grows over a quarter of a second, and the torque is that power at the engine's current revs. Every other event shows the engine's own number, as before. The power bar still fills to the car's claimed maximum power.
- **How the rally event is recognised:** at the start of each drive, and again 15 seconds in, the mod looks for the game's rally driving-assist settings on the cars on the track. In the owner's test they were on all 6 cars of a rally stage and on none of the 8 cars of an ordinary race. The car's mass comes from the game's own `GetCarMass`.
- **The G meter takes its places from the game's own code, as 0.3.0 meant to.** 0.3.0 still used its fallback places (they happened to be right on every build so far, so the G meter showed the right numbers); a later update that moves them is now followed.
- For developers: the `[meters] capture=1` recorder follows the game update of 2026-12-02 (its captures held the wrong bytes after that update).

Update by replacing `version.dll` (the `skins` folder is unchanged since 0.3.0).

Still not verified or not working: recordings do not contain the meters (turn on NVIDIA's Desktop capture or record the whole screen); whether other events (a rally tryout, ice races) count as the rally event has not been checked; exclusive full screen has not been tried.

## 0.4.0 (2026-12-03) 繁體中文

拉力賽中顯示車子實際得到的功率。

- **拉力賽中，`pro` 外觀的功率改為顯示車子實際得到的功率。**拉力賽裡車子加速往往比引擎本身的功率快得多，所以以前車子明明衝得很猛，功率卻顯示得很低。現在拉力賽中的功率，是依車重和每四分之一秒內車速增加的快慢算出來的；扭力則是這個功率依照當下的引擎轉速換算而來。其他賽事照舊顯示引擎的數字。功率條的滿格仍然是這台車標示的最大功率。
- **如何判斷是不是拉力賽：**每次比賽開始時和 15 秒後，模組會各查一次賽道上的車有沒有載入遊戲的拉力賽駕駛輔助設定。作者測試時，拉力賽的 6 台車全都有，一般比賽的 8 台車都沒有。車重則是透過遊戲自己的 `GetCarMass` 讀取。
- **G 值錶的數據位置改為真正從遊戲的程式碼中找出**，這是 0.3.0 原本就要做到的。0.3.0 其實仍在使用備用的位置（目前為止每個遊戲版本都剛好正確，所以 G 值沒有顯示錯誤）；之後的更新如果移動了這些位置，現在也找得到。
- 給開發者：`[meters] capture=1` 的記錄功能已配合 2026 年 12 月 2 日的遊戲更新（那次更新之後，記錄到的內容是錯的）。

更新時只需替換 `version.dll`（`skins` 資料夾從 0.3.0 以來沒有變動）。

尚未確認或無法做到的事：錄影時錄不到儀表（請開啟 NVIDIA 的桌面擷取，或錄製整個螢幕）；其他賽事（例如拉力賽試駕、冰雪賽道）會不會被當成拉力賽，還沒有確認；尚未測試獨佔全螢幕模式。

## 0.3.0 (2026-12-02)

A second skin with more data, hotkeys, and a fix for the game update of 2 December.

- **A new skin, `pro`.** One combined tachometer with the gear and speed inside it and a power bar under them, with the power (kW) and the torque (Nm) below the bar. Above it the four tyre temperatures (blue under 50 degrees, green 50 to 79, yellow 80 to 98, red from 99). On its left a boost gauge (only on a car with a turbo) and a G meter. Use it with `skin=pro` under `[meters]` in `settings.ini`; `normal` stays the default.
- **The boost gauge** shows five numbers: 0 and four equal steps up to the car's own maximum boost, with a turbo picture and the unit under it. `boost_unit=psi` switches the numbers and the unit to psi.
- **The G meter** is a full circle that goes to 5 G, with rings at 1, 3 and 5 G and the sideways and forward G as numbers.
- **The power bar fills to the car's own claimed maximum power** (the engine plus any electric motors), so every car reaches a full bar at its own maximum. The 999 kW limit is gone: power shows up to four digits.
- **Electric cars:** power and torque come from the motor (they showed 0 before), and the gauge appears on the starting grid, not only once the race has started.
- **Hotkeys** (hold Ctrl+Shift with the game in front): `S` switches to the next skin without a restart, `G`, `B`, `T` and `P` hide or show the G meter, the boost gauge, the tyres, and the power and torque. Nothing is saved; `hotkeys=off` under `[meters]` switches them off. They work by asking Windows whether the keys are held (no keyboard hook; the game still gets every key).
- **The dark faces of both skins are 60% opaque**, so you can see the game through them. The numbers, ticks and needles stay solid. This also changes `normal`.
- **Follows the game update of 2026-12-02.** The update moved where the car's data sits, and the G meter read nothing; the meters now take the G-force's places from the game's own code, so a later update that moves them is followed.
- A fix for the skin staying hidden after retrying a race (the skin's window is put back on top when the game's window has come above it). **Not yet confirmed in the real game.**

Update by replacing both `version.dll` and the whole `skins` folder (see INSTALL.txt). A `settings.ini` that says `skin=sport` or `skin=classic` must say `normal` or `pro`.

Still not verified or not working: recordings do not contain the meters (turn on NVIDIA's Desktop capture or record the whole screen); the electric cars' power and torque and the starting-grid gauge were fixed from the captured data and have not been seen in the real game; exclusive full screen has not been tried.

## 0.3.0 (2026-12-02) 繁體中文

新增一款資訊更豐富的外觀和快捷鍵，並配合 12 月 2 日的遊戲更新。

- **新外觀 `pro`。**一個大型轉速表，檔位和車速顯示在錶盤裡，下方是功率條，再往下是功率（kW）和扭力（N·m）。錶盤上方是四個輪胎的胎溫（未滿 50 度藍色，50 到 79 度綠色，80 到 98 度黃色，99 度以上紅色），左邊是增壓錶（只有渦輪車才有）和 G 值錶。在 `settings.ini` 的 `[meters]` 底下寫 `skin=pro` 即可使用；預設外觀仍是 `normal`。
- **增壓錶**固定標示五個數字：0，以及把這台車的最大增壓值平均分成四段的四個數字，下方有渦輪圖示和單位。寫 `boost_unit=psi` 可以把數字和單位改成 psi。
- **G 值錶**改成完整的圓形，最大到 5 G，圓圈上標有 1、3、5 G，左右和前後方向的 G 值以數字顯示。
- **功率條改為依照這台車在遊戲中標示的最大功率填滿**（引擎加上電動馬達），每台車都會在達到自己的最大功率時剛好填滿。原本 999 kW 的上限已取消，功率最多可顯示四位數。
- **電動車：**功率和扭力改為讀取馬達的數據（之前一直顯示 0），而且在起跑線上就會顯示，不必等比賽開始。
- **快捷鍵**（遊戲視窗在最上層時，按住 Ctrl+Shift 再按字母鍵）：`S` 切換到下一款外觀，不必重開遊戲；`G`、`B`、`T`、`P` 分別顯示或隱藏 G 值錶、增壓錶、胎溫，以及功率和扭力。這些切換不會被儲存；在 `[meters]` 底下寫 `hotkeys=off` 即可關閉。偵測方式是向 Windows 查詢這幾個鍵是否被按住（沒有鍵盤掛鉤，按鍵照常傳給遊戲）。
- **兩款外觀的黑色底板都改為 60% 不透明**，可以隱約看到底下的遊戲畫面；數字、刻度和指針則完全不透明。`normal` 也一併更改。
- **配合 2026 年 12 月 2 日的遊戲更新。**這次更新改變了車輛數據的存放位置，導致 G 值錶讀不到數據；現在 G 值的位置改為從遊戲自己的程式碼中找出，之後即使再次變動也找得到。
- 修正重新挑戰比賽後儀表一直不出現的問題（遊戲視窗跑到儀表視窗上方時，會把儀表視窗移回最上層）。**尚未在實際遊戲中確認。**

更新時請同時替換 `version.dll` 和整個 `skins` 資料夾（見 INSTALL.txt）。如果 `settings.ini` 寫的是 `skin=sport` 或 `skin=classic`，請改成 `normal` 或 `pro`。

尚未確認或無法做到的事：錄影時錄不到儀表（請開啟 NVIDIA 的桌面擷取，或錄製整個螢幕）；電動車的功率、扭力和起跑線上的顯示是根據擷取的數據修正的，還沒有在實際遊戲中看過；尚未測試獨佔全螢幕模式。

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
