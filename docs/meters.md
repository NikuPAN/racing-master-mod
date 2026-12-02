# 儀表 · Meters

[← Racing Master Mod](../README.md) · [繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

比賽時，在畫面角落顯示你那台車的時速、轉速和檔位，外觀可以換。內附兩款外觀：`normal` 和 `pro`。不在比賽裡（選車、車庫、領獎台、讀取畫面）就不會顯示。

### 先看這裡

**儀表要讀遊戲的記憶體。**要畫時速表，就得知道這台車現在多快；這個數字遊戲不會交給外掛，只能自己去讀。這件事比音樂面板更貼近遊戲，反作弊怎麼看它，沒有人知道。所以請先用分身帳號，風險自負。完整的說明在下面的[風險](#風險實話)。

首頁的提醒也都適用：遊戲沒有允許用模組，帳號可能被封，遊戲更新後可能失效。

### 外觀

**normal**：左邊是較小的時速表，右邊是較大的轉速表。時速表的最高刻度跟著車的級別（Sport 260、Performance 300、Extreme 360 公里）。轉速表的最高刻度是車的轉速上限四捨五入到千轉，再加一千轉。

**pro**：只有一個合併的轉速表，放在最右邊，其他的資料圍在它旁邊。

- **錶盤**：上半是檔位，下半是時速。時速下面有一條功率條，功率條下面是功率（千瓦）和扭力（牛頓米），扭力只有數字。功率條填滿的比例是目前功率除以這台車標示的最大功率，所以每台車都會在自己的最大值那裡滿格。
- **輪胎**：錶盤上方四個方塊，標著 FL、FR、RL、RR（左前、右前、左後、右後），裡面是輪胎溫度。藍色是低於 50 度，綠色 50 到 79 度，黃色 80 到 98 度，紅色 99 度以上。
- **渦輪增壓表**：在錶盤左邊，只有裝了渦輪的車才會出現。固定五個數字：0，加上把這台車的最大增壓分成四等份的四個數字。單位預設是 bar，想改成 psi，看下面的設定。
- **G 力表**：在渦輪增壓表下面，一個圓圈加一個光點，光點會跟著車身承受的力移動。圈上標著 1、3、5 G，下方兩個數字是左右和前後的 G 值。
- 錶盤、渦輪增壓表和 G 力表的黑色底是 60% 不透明，隱約看得到後面的遊戲畫面（`normal` 外觀的錶盤也一樣）。數字、刻度和指針不透明。

### 快捷鍵

遊戲在最前面的時候，按住 **Ctrl+Shift** 再按一個字母：

| 按鍵 | 功能 |
|---|---|
| Ctrl+Shift+S | 換下一個外觀（`skins` 資料夾裡有幾個就輪流換，不用重開遊戲） |
| Ctrl+Shift+G | 顯示或隱藏 G 力表 |
| Ctrl+Shift+B | 顯示或隱藏渦輪增壓表 |
| Ctrl+Shift+T | 顯示或隱藏輪胎溫度 |
| Ctrl+Shift+P | 顯示或隱藏功率和扭力 |

隱藏的只是畫面上的那一組，遊戲和別的資料都不受影響。重開遊戲後，外觀和顯示都回到 `settings.ini` 裡的設定。如果這些按鍵跟你其他的程式衝突，在 `[meters]` 裡寫 `hotkeys=off` 就關掉了。

### 安裝

1. 到 **Releases** 找標題是「Speedometer and tachometer」的那一版，下載 `racing-master-hud.zip`，解壓縮。
2. 完全關掉遊戲和啟動器。
3. 把 `version.dll` 拖進遊戲的 `Binaries\Win64` 資料夾。找法跟[音樂面板](music-player.md)的步驟 4、5 一樣。如果裡面已經有音樂面板的 `version.dll`，這個會取代它，兩個不能同時用。
4. 把解壓出來的 `skins` 資料夾，整個複製到 `%LOCALAPPDATA%\RacingMasterMod`（貼到檔案總管的網址列就能打開；沒有這個資料夾的話，先開一次遊戲，或自己建一個）。
5. 開遊戲、進比賽，儀表就會出現在右下角。

### 移除

關掉遊戲，刪掉 `Win64` 資料夾裡的 `version.dll`。`%LOCALAPPDATA%\RacingMasterMod` 裡的設定和 `skins` 不想留，可以一起刪掉。

### 換外觀、位置和大小

不用設定就能用，預設是 `normal`、右下角。想改的話，在 `%LOCALAPPDATA%\RacingMasterMod` 建一個 `settings.ini`：

```ini
[meters]
; on = 顯示儀表，off = 不顯示
mode=on
; skins 資料夾裡的資料夾名稱：normal 或 pro
skin=normal
; 位置：top-left、top-centre、top-right、bottom-left、bottom-centre、bottom-right
corner=bottom-right
; 大小，單位是百分比（25 到 400）
scale=100
; 離螢幕邊緣的距離（像素）
margin=24
; 渦輪增壓表的單位：bar 或 psi（pro 外觀）
boost_unit=bar
; 快捷鍵（Ctrl+Shift+S、G、B、T、P）：on 或 off
hotkeys=on
```

如果有哪台車的轉速上限讀不到，轉速表會不顯示。這時可以用 `rev_limit=9000` 這樣的一行（1000 到 40000）自己告訴它，`mod.log` 會說明有沒有這個情況。

### 風險（實話）

**簡單說：**

- 遊戲沒有把時速和轉速開放給外掛。儀表要畫自己的錶，只能直接去遊戲記憶體裡讀。
- 它讀的是你那台車的時速、轉速、檔位和級別，還有 `pro` 外觀要用到的功率、扭力、渦輪增壓、輪胎溫度和 G 力。這些數字本來就在那裡，遊戲隨時在更新。
- 它只讀，不寫。它不會改任何數字，不改遊戲檔案，不連網路，也不會把任何東西傳出去。
- 錶畫在另外開的一個透明視窗裡，疊在遊戲上面，不碰遊戲自己的畫面。

**我們刻意做了這些，讓痕跡盡量小：**

- 只讀。從來不寫入遊戲的記憶體。
- 不在遊戲的程式裡掛鉤子，不改遊戲的程式碼。儀表版連遊戲的畫面輸出也不掛。
- 不改遊戲檔案，不連網路。
- 不躲。沒有隱藏自己，沒有繞過或關掉反作弊，也沒有從外面把程式塞進遊戲。遊戲要是擋下它，就到此為止。
- 只在遊戲裡啟動。別的程式載入它的時候，它什麼都不做。

**我們能說的，和不能說的：**

- 能說的：上面這些都是事實，程式碼公開，你可以自己檢查。作者在分身帳號上測試，到目前為止沒有出過問題。
- 不能說的：反作弊會不會把它算進去。這個遊戲有反作弊（網易的，加上一個在系統層級運作的驅動程式），它看什麼、怎麼判斷，外人無從得知，也沒有公開的規則。
- 不管原因是什麼，反作弊有辦法注意到有程式在讀遊戲的記憶體。它看得到有東西在讀，看不出我們只是拿來畫一個錶。模組是用 `version.dll` 這個檔名放進遊戲資料夾的，這種載入方式同樣可能被看到。
- 規則也可能隨遊戲更新而改變，所以今天的情況，不代表以後。
- 所以我們不能保證，也不會說它「安全」。要不要用由你決定；想降低風險，就像作者一樣，先用分身帳號。

**技術細節（想知道的人再看）：**

1. **怎麼載入。**儀表是一個叫 `version.dll` 的檔案，放在 `g112-Win64-Shipping.exe` 旁邊。Windows 會先載入它，而不是系統自己的 `version.dll`。它把原本的 17 個函式原封不動轉給系統那一份，所以遊戲看不出差別。只有在這個遊戲的程式裡它才會動，別的程式載入它，它只負責轉發。
2. **怎麼找到數字。**啟動後，一條執行緒在遊戲程式的資料區裡，找 Unreal Engine 4.26 的名稱表和物件表（靠它們的形狀認出來）。接著用遊戲自己登記的函式名稱（例如 `GetEngineRPM`、`GetSpeedKPH`、`GetCurrentGear`）找到取得數字的程式碼，讀那幾行機器碼，從裡面看出每個數字放在車的資料結構的哪個位置。位置不是寫死的，遊戲更新只要沒有改動那段程式碼的樣子，儀表還是找得到。
3. **怎麼讀。**每秒讀約 100 次，每次都用有保護的方式讀（讀不到就放棄，不會讓遊戲當掉）。整個過程不執行遊戲的任何函式，不寫入，不改程式碼。哪一台是你的車，是看遊戲自己的比賽進度記錄裡寫的是哪一台，不是用猜的。
4. **快捷鍵怎麼偵測。**儀表的視窗執行緒每次醒來，只在遊戲視窗在最前面的時候，問 Windows 一次 Ctrl、Shift、Alt 和 S、G、B、T、P 這幾個鍵有沒有被按住（`GetAsyncKeyState`）。這是看，不是攔截：沒有鍵盤鉤子，按鍵照樣送給遊戲，也不會讀取你按了別的什麼鍵。`hotkeys=off` 時完全不問。
5. **怎麼畫。**儀表自己開一個透明、可以點穿、永遠在最上面的視窗，用自己的 Direct3D 裝置畫好，再交給 Windows 疊在遊戲上。它不建立畫面輸出（swap chain），也不掛 `Present`，所以 NVIDIA Smooth Motion 不會讓它閃。代價是它不在遊戲自己的畫面裡，用 NVIDIA 的遊戲錄影不會錄到儀表。
6. **它沒有做的事。**沒有驅動程式，沒有從外部注入，沒有開啟遊戲的行程去讀或寫，沒有隱藏模組或視窗，沒有碰反作弊的任何東西，沒有網路連線。視窗和 `version.dll` 都是一般看得到的東西。
7. **診斷模式。**`settings.ini` 裡的 `[meters] capture=1`（預設關閉）會在你開車時，把你自己那台車的一些原始記憶體片段寫進檔案，給作者查遊戲還有哪些資料。同樣只讀。要不要開由你決定，不開就完全不會做。

### 限制

- 遊戲請用視窗或無邊框視窗。獨佔全螢幕時，儀表視窗可能看不到。
- 錄影錄不到儀表。請在 NVIDIA 開啟「桌面擷取」，或改用錄整個螢幕的軟體。
- 遊戲更新後，讀記憶體的做法有可能失效，儀表就不會顯示。碰到的話先移除，等新版本。
- 回報問題請附上 `%LOCALAPPDATA%\RacingMasterMod\mod.log`。

---

## English

During a race this shows your car's speed, revs and gear in a corner of the screen, in a look you can change. Two looks come with it: `normal` and `pro`. It is hidden outside a race (car selection, garage, podium, loading screens).

### Read this first

**The meters read the game's memory.** To draw a speedometer they need to know how fast the car is going, and the game does not hand that number to add-ons, so the mod reads it itself. That is closer to the game than the music player is, and nobody knows how the anti-cheat sees it. Use a spare account first, and at your own risk. The full explanation is under [Risk](#risk-the-plain-truth) below.

The warnings on the [front page](../README.md) apply too: the game does not allow mods, an account can be banned, and a game update can break the mod.

### The looks

**normal**: a smaller speedometer on the left and a bigger tachometer on the right. The speedometer's top mark follows the car's class (Sport 260, Performance 300, Extreme 360 km/h). The tachometer's top mark is the car's rev limit rounded to the nearest 1000, plus 1000.

**pro**: one combined tachometer at the far right, with everything else around it.

- **The dial**: the gear in the upper half, the speed in the lower half. Under the speed is a power bar, and under that the power (kW) and the torque (Nm, as a number only). The bar fills by the current power over the car's own claimed maximum power, so every car reaches a full bar at its own maximum.
- **Tyres**: four squares above the dial marked FL, FR, RL and RR (front left, front right, rear left, rear right), each showing the tyre's temperature. Blue is under 50 degrees, green 50 to 79, yellow 80 to 98, red 99 and up.
- **Boost gauge**: left of the dial, shown only on a car with a turbo. It always has five numbers: 0, then the car's maximum boost in four equal steps. The unit is bar unless you change it to psi in the settings below.
- **G meter**: under the boost gauge, a circle with a dot that moves with the force on the car. Rings mark 1, 3 and 5 G, and the two numbers below are sideways and forward G.
- The black faces of the dial, the boost gauge and the G meter are 60% opaque, so the game shows through a little (the dials of the `normal` look too). Numbers, ticks and needles are solid.

### Hotkeys

While the game is in front, hold **Ctrl+Shift** and press a letter:

| Keys | Does |
|---|---|
| Ctrl+Shift+S | switch to the next look (all the folders in `skins`, one after the other, no restart) |
| Ctrl+Shift+G | show or hide the G meter |
| Ctrl+Shift+B | show or hide the boost gauge |
| Ctrl+Shift+T | show or hide the tyre temperatures |
| Ctrl+Shift+P | show or hide the power and torque |

Hiding only takes that group off the screen; the game and the other readings are not affected. After a restart the look and what is shown go back to what `settings.ini` says. If these keys clash with another program, write `hotkeys=off` under `[meters]`.

### Install

1. Under **Releases**, find the one titled "Speedometer and tachometer", download `racing-master-hud.zip` and unzip it.
2. Close the game and its launcher completely.
3. Drag `version.dll` into the game's `Binaries\Win64` folder (same place as steps 4 and 5 of the [music player](music-player.md)). If the music player's `version.dll` is already there, this one replaces it; you cannot use both.
4. Copy the whole `skins` folder from the zip into `%LOCALAPPDATA%\RacingMasterMod` (paste that into the File Explorer address bar; if the folder does not exist, start the game once or create it).
5. Start the game and enter a race. The meters appear at the bottom right.

### Remove

Close the game and delete `version.dll` from the `Win64` folder. You can delete the settings and `skins` in `%LOCALAPPDATA%\RacingMasterMod` too.

### Change the look, place and size

It works with no settings: `normal`, bottom right. To change that, create `settings.ini` in `%LOCALAPPDATA%\RacingMasterMod`:

```ini
[meters]
; on = show the meters, off = no meters
mode=on
; the name of a folder inside "skins": normal or pro
skin=normal
; place: top-left, top-centre, top-right, bottom-left, bottom-centre, bottom-right
corner=bottom-right
; size in percent (25 to 400)
scale=100
; distance from the screen edges in pixels
margin=24
; the boost gauge's unit: bar or psi (the pro look)
boost_unit=bar
; the hotkeys (Ctrl+Shift+S, G, B, T, P): on or off
hotkeys=on
```

If a car's rev limit cannot be read, the tachometer stays hidden. A line such as `rev_limit=9000` (1000 to 40000) tells it the limit yourself, and `mod.log` says whether that case came up.

### Risk (the plain truth)

**In plain words:**

- The game does not offer speed or revs to add-ons. To draw its own dials, the mod has to read them straight from the game's memory.
- It reads your car's speed, revs, gear and class, and for the `pro` look also the power, torque, boost, tyre temperatures and G-force. The numbers are already there; the game updates them all the time.
- It only reads. It never changes a number, never changes a game file, never goes online and never sends anything out.
- The dials are drawn in a separate transparent window laid over the game. The game's own picture is not touched.

**What we deliberately did to keep the footprint small:**

- Read only: nothing is ever written to the game's memory.
- No hook inside the game's code and no change to the game's code. This build does not even hook the game's picture output.
- No game files changed, nothing online.
- No hiding. The mod does not hide itself, does not bypass or switch off the anti-cheat, and nothing is pushed into the game from outside. If the game blocks it, that is the end of it.
- It only starts inside the game. When another program loads it, it does nothing but pass calls on.

**What we can say, and what we cannot:**

- What we can say: everything above is fact, and the source code is public, so you can check it yourself. The author tests on a spare account and has run into no problem so far.
- What we cannot say: whether the game's anti-cheat counts it. The game has anti-cheat (NetEase's, plus a driver that works at system level), and what it looks at and how it decides is not public.
- Reading another program's memory, for whatever reason, is something anti-cheat tools are able to notice. They can see that something is reading, not that it is only to draw a dial. The mod sits in the game folder as a file called `version.dll`, and that way of loading can be noticed too.
- The rules can also change with a game update, so how things are today does not tell us how they will be later.
- So we cannot give a guarantee and will not call it "safe". The decision is yours; if you want to lower the risk, do what the author does and use a spare account first.

**Technical detail, for those who want it:**

1. **How it loads.** The mod is a file called `version.dll` placed next to `g112-Win64-Shipping.exe`. Windows loads it instead of the system's `version.dll`; it forwards the original 17 functions unchanged to the real one, so the game cannot tell the difference. It only starts inside this game's process; in any other program it only forwards.
2. **How it finds the numbers.** After start-up a thread looks through the game executable's data for Unreal Engine 4.26's name table and object table (recognised by their shape). Then, using the function names the game registers itself (`GetEngineRPM`, `GetSpeedKPH`, `GetCurrentGear` and so on), it finds the code that fetches each number and reads those few instructions to see where in the car's data structure each number lives. The places are not hard-coded, so a game update that does not change the shape of that code is still followed.
3. **How it reads.** About 100 times a second, with guarded reads (an unreadable address is given up on, it cannot crash the game). No game function is ever run, nothing is written, no code is patched. Which car is yours is taken from the game's own race-progress record, not guessed.
4. **How the hotkeys are noticed.** Each time the meter window's thread wakes, and only while the game's window is in front, it asks Windows once whether Ctrl, Shift, Alt and the letters S, G, B, T and P are held (`GetAsyncKeyState`). That is looking, not intercepting: there is no keyboard hook, the game still receives every key, and no other key is read. With `hotkeys=off` it asks nothing.
5. **How it draws.** The meters open a transparent, click-through, always-on-top window of their own, draw into it with their own Direct3D device and hand the picture to Windows to lay over the game. It creates no swap chain and hooks no `Present`, so NVIDIA Smooth Motion cannot make it flicker. The price is that it is not in the game's own picture output: NVIDIA's game recording will not contain it.
6. **What it does not do.** No driver, no injection from outside, no opening of the game's process to read or write it, no hiding of the module or window, no touching of anything of the anti-cheat's, no network connection. The window and `version.dll` are ordinary, visible things.
7. **Diagnostic mode.** `[meters] capture=1` in `settings.ini` (off by default) writes raw windows of your own car's memory to a file while you drive, so the author can find what else the game holds. Also read only. It is your choice, and when it is off nothing of it happens.

### Limits

- Run the game windowed or borderless. In exclusive full screen the meter window may not be visible.
- Recordings do not contain the meters. Turn on NVIDIA's Desktop capture, or use a recorder that captures the whole screen.
- A game update can break the way the numbers are found, and the meters then stay hidden. If that happens, remove it and wait for a new version.
- When you report a problem, attach `%LOCALAPPDATA%\RacingMasterMod\mod.log`.
