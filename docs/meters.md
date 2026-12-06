# 儀表 · Meters

[← Racing Master Mod](../README.md) · [繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

比賽時，儀表會在畫面角落顯示你的車速、引擎轉速和檔位，外觀可以自己挑選。內附兩款外觀：`normal` 和 `pro`。選車、車庫、頒獎台和讀取畫面時不會出現。

### 使用前必讀

**儀表需要讀取遊戲的記憶體。**遊戲並沒有對外提供車速和轉速，想畫出自己的儀表，只能從遊戲記憶體裡把數字讀出來。音樂面板不會碰到遊戲記憶體，儀表會，所以反作弊會如何判定，沒有人說得準。建議先用分身帳號試用，風險請自行承擔。詳細內容請看下方的[風險說明](#風險說明)。

首頁列出的注意事項同樣適用：遊戲不允許使用模組、帳號可能被封、遊戲更新後可能失效。

### 兩款外觀

**normal**：左邊是較小的時速表，右邊是較大的轉速表。時速表的最大刻度依車輛等級而定（Sport 260、Performance 300、Extreme 360 km/h）；轉速表的最大刻度，是把這台車的斷油轉速四捨五入到千位，再加一千轉。

![normal 外觀的實際行車畫面](screenshots/meters-normal.gif)

（上圖是前 12 秒，循環播放。[完整影片，30 秒，無聲](https://github.com/NikuPAN/racing-master-mod/releases/download/hud-v0.3.0/meters-normal.mp4)）

**pro**：只有一個大型轉速表，放在最右邊，其他資訊都排在它周圍。

![pro 外觀的實際行車畫面](screenshots/meters-pro.gif)

（上圖是前 12 秒，循環播放。[完整影片，22 秒，無聲](https://github.com/NikuPAN/racing-master-mod/releases/download/hud-v0.3.0/meters-pro.mp4)）

- **錶盤**：上半部顯示檔位，下半部顯示車速。車速下方是一條功率條，再往下是目前的功率（kW）和扭力（N·m，只顯示數字）。功率條依照目前功率占這台車在遊戲中標示的最大功率的比例填滿，所以每台車都會在達到自己的最大功率時剛好填滿。
- **拉力賽的功率**：拉力賽裡，車子加速往往比引擎本身的功率快得多，所以在拉力賽中，功率改為顯示車子實際得到的功率，也就是由車重和車速增加的快慢算出來的數值；扭力則是這個功率依照當下的引擎轉速換算而來。每次開始比賽時，模組會判斷是不是拉力賽；其他賽事照舊顯示引擎的數字。功率條的滿格仍然是這台車標示的最大功率。
- **胎溫**：錶盤上方的四個方塊，分別標示 FL、FR、RL、RR（左前、右前、左後、右後），方塊裡是輪胎溫度。未滿 50 度顯示藍色，50 到 79 度綠色，80 到 98 度黃色，99 度以上紅色。
- **增壓錶**：位於錶盤左側，只有裝了渦輪的車才會出現。刻度固定標示五個數字：0，以及把這台車的最大增壓值平均分成四段的四個數字。單位預設為 bar，想改用 psi 請見下方設定。開 Supra A80 時，上方會多一個增壓錶，照著 A80 座艙裡的第二個錶做（-0.5 到 2.0 bar）。它顯示的不是渦輪壓力，而是遊戲在高轉速全油門時給引擎多 40% 輸出的開關：沒觸發時指針停在 -0.5，觸發時打到 2.0。第一次觸發之後這個錶才會出現，之後同一台車一直到關閉遊戲都會留著。只顯示一個增壓錶，不代表那台車只有一顆渦輪。
- **G 值錶**：在增壓錶下方，是一個圓形加上一個光點，光點會隨著車身受到的力移動。圓圈上標有 1、3、5 G，下方兩個數字分別是左右和前後方向的 G 值。
- 錶盤、增壓錶和 G 值錶的黑色底板是 60% 不透明，可以隱約看到底下的遊戲畫面（`normal` 外觀也一樣）。數字、刻度和指針則完全不透明。

### 快捷鍵

遊戲視窗在最上層時，按住 **Ctrl+Shift** 再按下字母鍵：

| 按鍵 | 功能 |
|---|---|
| Ctrl+Shift+S | 切換到下一款外觀（依序切換 `skins` 資料夾裡的所有外觀，不必重開遊戲） |
| Ctrl+Shift+G | 顯示／隱藏 G 值錶 |
| Ctrl+Shift+B | 顯示／隱藏增壓錶 |
| Ctrl+Shift+T | 顯示／隱藏胎溫 |
| Ctrl+Shift+P | 顯示／隱藏功率和扭力 |

隱藏只會讓那一部分從畫面上消失，不影響遊戲，也不影響其他數據。重新開啟遊戲後，外觀和顯示項目會恢復成 `settings.ini` 裡的設定。如果這些組合鍵和其他程式衝突，在 `[meters]` 底下加上 `hotkeys=off` 就能關閉。

### 安裝

1. 到 **Releases** 找標題為「Speedometer and tachometer」的版本，下載 `racing-master-hud.zip` 並解壓縮。
2. 把遊戲和啟動器完全關閉。
3. 把 `version.dll` 拖進遊戲的 `Binaries\Win64` 資料夾（資料夾的找法和[音樂面板](music-player.md)安裝步驟的第 4、5 步相同）。如果裡面已經有音樂面板的 `version.dll`，會被這個取代，兩者無法同時使用。
4. 把解壓縮出來的 `skins` 資料夾整個複製到 `%LOCALAPPDATA%\RacingMasterMod`（把這串路徑貼到檔案總管的網址列就能開啟；如果資料夾不存在，先開一次遊戲，或自己新增一個）。
5. 開啟遊戲並進入比賽，儀表就會出現在畫面右下角。

### 移除

關閉遊戲，刪除 `Win64` 資料夾裡的 `version.dll` 即可。`%LOCALAPPDATA%\RacingMasterMod` 裡的設定和 `skins` 如果不需要，也可以一併刪除。

### 更換外觀、位置和大小

不做任何設定也能直接使用，預設是 `normal` 外觀，顯示在右下角。如果想調整，請在 `%LOCALAPPDATA%\RacingMasterMod` 新增一個 `settings.ini`：

```ini
[meters]
; on = 顯示儀表，off = 關閉
mode=on
; skins 資料夾裡的外觀名稱：normal 或 pro
skin=normal
; 顯示位置：top-left、top-centre、top-right、bottom-left、bottom-centre、bottom-right
corner=bottom-right
; 大小百分比（25 到 400）
scale=100
; 與螢幕邊緣的距離（像素）
margin=24
; 增壓錶的單位：bar 或 psi（pro 外觀）
boost_unit=bar
; 快捷鍵（Ctrl+Shift+S、G、B、T、P）：on 或 off
hotkeys=on
; 儀表畫在哪裡：window = 另開一個透明視窗疊在遊戲上（預設），frame = 直接畫進遊戲畫面（見下方「直播和錄影」）
display=window
```

如果某台車的斷油轉速讀不到，轉速表就不會顯示。這時可以加上一行 `rev_limit=9000`（範圍 1000 到 40000）手動指定；有沒有發生這種情況，`mod.log` 裡會寫明。

### 直播和錄影

儀表預設畫在另一個透明視窗裡，所以 Discord 只分享遊戲視窗、NVIDIA 的遊戲錄影，或 OBS 的「遊戲擷取」，都拍不到它。有兩種做法：

- 分享或錄製整個螢幕：Discord 改成分享「螢幕」，NVIDIA 開啟「桌面擷取」，OBS 改用「顯示器擷取」。不必改任何設定。
- 在 `settings.ini` 的 `[meters]` 底下寫 `display=frame`，儀表就會直接畫進遊戲畫面，只分享遊戲視窗或用遊戲錄影也看得到。重新開啟遊戲後生效。

使用 `display=frame` 要付出的代價：

- 模組必須在遊戲的畫面輸出上設置掛鉤（hook），反作弊能察覺的東西也就多了一樣。預設的 `display=window` 完全沒有掛鉤。
- 開著 NVIDIA Smooth Motion 時，儀表可能會閃爍。遇到這種情況，請在 NVIDIA App 裡替這款遊戲關閉 Smooth Motion，或改回 `display=window`。

### 風險說明

**簡單來說：**

- 遊戲沒有對外提供車速和轉速，儀表要畫出自己的錶，只能直接從遊戲記憶體讀取。
- 讀取的內容包括你這台車的車速、轉速、檔位和車輛等級，以及 `pro` 外觀需要的功率、扭力、增壓、胎溫、G 值和車重。為了判斷是不是拉力賽，也會查看賽道上的車有沒有載入遊戲的拉力賽駕駛輔助設定。這些數字本來就存在遊戲裡，而且隨時在更新。
- 只讀不寫：不會修改任何數值，不會改動遊戲檔案，不會連網，也不會傳送任何資料出去。
- 預設情況下，儀表畫在另外開啟的透明視窗裡，疊在遊戲畫面上方，不會動到遊戲本身的畫面。只有設定 `display=frame` 時，儀表才會畫進遊戲的畫面。

**為了盡量減少對遊戲的影響，我們刻意做到：**

- 只讀取，從不寫入遊戲記憶體。
- 不修改遊戲程式碼。預設的 `display=window` 完全沒有掛鉤（hook），連遊戲的畫面輸出都沒有；只有你選擇 `display=frame` 時，才會在畫面輸出上設置一個掛鉤，把儀表畫進去。
- 不修改遊戲檔案，不連網。
- 不隱藏自己：沒有隱藏模組，沒有繞過或關閉反作弊，也沒有從外部把程式注入遊戲。如果遊戲封鎖了它，我們不會想辦法繞過。
- 只在遊戲中啟動。其他程式載入它時，它什麼也不做。

**我們能保證的，和無法保證的：**

- 能保證的：以上說的都是事實，原始碼全部公開，你可以自己檢查。作者一直用分身帳號測試，目前為止沒有遇到問題。
- 無法保證的：反作弊會不會把它判定為違規。這款遊戲有反作弊機制（網易自家的，再加上一個在系統底層運作的驅動程式），它檢查什麼、如何判定，外界無從得知，也沒有公開的規則。
- 不論目的是什麼，反作弊都有能力察覺有程式在讀取遊戲記憶體；它看得出「有東西在讀」，卻看不出我們只是拿來畫儀表。另外，模組是以 `version.dll` 的名稱放在遊戲資料夾裡，這種載入方式同樣可能被偵測到。
- 規則也可能隨著遊戲更新而改變，現在沒事，不代表以後也沒事。
- 因此我們無法保證，也不會宣稱它「安全」。要不要使用由你自己決定；如果想降低風險，請和作者一樣先用分身帳號。

**技術細節（有興趣再看）：**

1. **載入方式。**儀表是一個名為 `version.dll` 的檔案，放在 `g112-Win64-Shipping.exe` 旁邊。Windows 會優先載入它，而不是系統內建的 `version.dll`；它會把原本的 17 個函式原封不動轉交給系統的那一份，所以遊戲察覺不到差別。它只在這款遊戲中啟動，被其他程式載入時只負責轉交。
2. **如何找到數據。**啟動後，會有一條執行緒在遊戲程式的資料區中，依照結構特徵找出 Unreal Engine 4.26 的名稱表和物件表。接著透過遊戲自己註冊的函式名稱（例如 `GetEngineRPM`、`GetSpeedKPH`、`GetCurrentGear`）找到讀取這些數值的程式碼，再從那幾行機器碼判斷每個數值存放在車輛資料結構的哪個位置。這些位置不是寫死在模組裡的，只要遊戲更新沒有改變那段程式碼的寫法，儀表就還找得到。
3. **如何讀取。**每秒大約讀取 100 次，每次都使用有保護的讀取方式（讀不到就放棄，不會讓遊戲當掉）。整個過程不會執行遊戲的任何函式，不寫入，也不修改程式碼。哪一台是你的車，是依據遊戲自己的比賽進度紀錄判斷，而不是用猜的。是不是拉力賽，則是在每次比賽開始時和 15 秒後各查一次遊戲的物件表，看賽道上的車有沒有掛著遊戲的拉力賽駕駛輔助設定（`Rally_C`）。
4. **如何偵測快捷鍵。**儀表視窗的執行緒每次被喚醒時，只有在遊戲視窗位於最上層的情況下，才會向 Windows 查詢 Ctrl、Shift、Alt 以及 S、G、B、T、P 這幾個鍵是否被按住（`GetAsyncKeyState`）。這只是查詢按鍵狀態，並不會攔截：沒有安裝鍵盤掛鉤，按鍵照常傳給遊戲，也不會記錄你按了其他哪些鍵。設成 `hotkeys=off` 時完全不會查詢。
5. **如何繪製。**儀表會自己開一個透明、可穿透點擊、永遠置頂的視窗，用自己的 Direct3D 裝置畫好之後，交給 Windows 疊在遊戲上方。它不建立畫面輸出（swap chain），也不掛鉤 `Present`，因此 NVIDIA Smooth Motion 不會造成閃爍。代價是儀表不在遊戲本身的畫面中，用 NVIDIA 的遊戲錄影功能錄不到。設定 `display=frame` 時做法不同：遊戲每交出一格畫面（`Present`）之前，模組會先把儀表畫進那一格，畫完再把遊戲的繪圖狀態原封不動地還回去，所以錄影和 Discord 分享遊戲視窗都看得到儀表。
6. **它沒有做的事。**沒有驅動程式、沒有從外部注入、沒有開啟遊戲的處理程序去讀寫、沒有隱藏模組或視窗、沒有碰觸反作弊的任何部分，也沒有任何網路連線。視窗和 `version.dll` 都是一般看得見的東西。
7. **診斷模式。**在 `settings.ini` 裡設定 `[meters] capture=1`（預設關閉）後，開車時會把你這台車的部分原始記憶體內容寫入檔案，讓作者研究遊戲裡還有哪些數據。這同樣只讀取。要不要開啟由你決定，沒有開啟就完全不會執行。

### 限制

- 遊戲請使用視窗或無邊框視窗模式。在獨佔全螢幕模式下，可能看不到儀表視窗。
- 預設的視窗模式下，錄影和 Discord 分享遊戲視窗都拍不到儀表，做法請見上方的「直播和錄影」。
- 遊戲更新後，讀取記憶體的方法可能失效，儀表就不會顯示。遇到這種情況請先移除，等待新版本。
- 回報問題時請附上 `%LOCALAPPDATA%\RacingMasterMod\mod.log`。

---

## English

During a race this shows your car's speed, revs and gear in a corner of the screen, in a look you can change. Two looks come with it: `normal` and `pro`. It is hidden outside a race (car selection, garage, podium, loading screens).

### Read this first

**The meters read the game's memory.** To draw a speedometer they need to know how fast the car is going, and the game does not hand that number to add-ons, so the mod reads it itself. That is closer to the game than the music player is, and nobody knows how the anti-cheat sees it. Use a spare account first, and at your own risk. The full explanation is under [Risk](#risk-the-plain-truth) below.

The warnings on the [front page](../README.md) apply too: the game does not allow mods, an account can be banned, and a game update can break the mod.

### The looks

**normal**: a smaller speedometer on the left and a bigger tachometer on the right. The speedometer's top mark follows the car's class (Sport 260, Performance 300, Extreme 360 km/h). The tachometer's top mark is the car's rev limit rounded to the nearest 1000, plus 1000.

![The normal look during a race](screenshots/meters-normal.gif)

(The first 12 seconds, looping. [Full video, 30 seconds, no sound](https://github.com/NikuPAN/racing-master-mod/releases/download/hud-v0.3.0/meters-normal.mp4).)

**pro**: one combined tachometer at the far right, with everything else around it.

![The pro look during a race](screenshots/meters-pro.gif)

(The first 12 seconds, looping. [Full video, 22 seconds, no sound](https://github.com/NikuPAN/racing-master-mod/releases/download/hud-v0.3.0/meters-pro.mp4).)

- **The dial**: the gear in the upper half, the speed in the lower half. Under the speed is a power bar, and under that the power (kW) and the torque (Nm, as a number only). The bar fills by the current power over the car's own claimed maximum power, so every car reaches a full bar at its own maximum.
- **Power in the rally event**: rally cars often gain speed much faster than their engine's power allows, so in the rally event the power shows what the car really gets, worked out from its mass and how fast its speed grows, and the torque is that power at the engine's current revs. The mod checks at the start of each drive whether it is the rally event; every other event shows the engine's own number. The bar still fills to the car's claimed maximum power.
- **Tyres**: four squares above the dial marked FL, FR, RL and RR (front left, front right, rear left, rear right), each showing the tyre's temperature. Blue is under 50 degrees, green 50 to 79, yellow 80 to 98, red 99 and up.
- **Boost gauge**: left of the dial, shown only on a car with a turbo. It always has five numbers: 0, then the car's maximum boost in four equal steps. The unit is bar unless you change it to psi in the settings below. On the Supra A80 a second boost gauge appears above it, copied from the second dial in the A80's cockpit (-0.5 to 2.0 bar). It does not show turbo pressure: it shows the switch with which the game gives the engine 40% more output at high revs with the throttle down, so the needle rests at -0.5 while that is off and swings to 2.0 when it is on. The gauge appears the first time the switch comes on and stays for that car until the game closes. One boost gauge does not mean the car has only one turbo.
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
; where the meters are drawn: window = a see-through window of their own over the game (the default), frame = into the game's own picture (see "Streaming and recording" below)
display=window
```

If a car's rev limit cannot be read, the tachometer stays hidden. A line such as `rev_limit=9000` (1000 to 40000) tells it the limit yourself, and `mod.log` says whether that case came up.

### Streaming and recording

By default the meters are drawn in a separate see-through window, so Discord sharing only the game's window, NVIDIA's game recording and OBS's Game Capture all miss them. Two ways round it:

- Share or record the whole screen: in Discord share your screen, in the NVIDIA app turn on Desktop capture, in OBS use Display Capture. No setting to change.
- Write `display=frame` under `[meters]` in `settings.ini`. The meters are then drawn into the game's own picture, so sharing just the game's window or recording the game shows them. It takes effect the next time the game starts.

What `display=frame` costs:

- The mod has to hook the game's picture output, which gives the anti-cheat one more thing it could notice. The default `display=window` has no hook at all.
- With NVIDIA Smooth Motion on, the meters may flicker. If they do, turn Smooth Motion off for this game in the NVIDIA app, or go back to `display=window`.

### Risk (the plain truth)

**In plain words:**

- The game does not offer speed or revs to add-ons. To draw its own dials, the mod has to read them straight from the game's memory.
- It reads your car's speed, revs, gear and class, and for the `pro` look also the power, torque, boost, tyre temperatures, G-force and the car's mass. To tell the rally event apart it also looks at whether the cars on the track carry the game's rally driving-assist settings. The numbers are already there; the game updates them all the time.
- It only reads. It never changes a number, never changes a game file, never goes online and never sends anything out.
- By default the dials are drawn in a separate transparent window laid over the game, and the game's own picture is not touched. Only with `display=frame` are they drawn into the game's picture.

**What we deliberately did to keep the footprint small:**

- Read only: nothing is ever written to the game's memory.
- No change to the game's code. With the default `display=window` there is no hook at all, not even on the game's picture output; only if you choose `display=frame` is one hook set on the picture output, to draw the dials into it.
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
3. **How it reads.** About 100 times a second, with guarded reads (an unreadable address is given up on, it cannot crash the game). No game function is ever run, nothing is written, no code is patched. Which car is yours is taken from the game's own race-progress record, not guessed. Whether a drive is the rally event is decided by looking through the game's object table at the start of the drive and again 15 seconds in, for the game's rally driving-assist settings (`Rally_C`) on the cars on the track.
4. **How the hotkeys are noticed.** Each time the meter window's thread wakes, and only while the game's window is in front, it asks Windows once whether Ctrl, Shift, Alt and the letters S, G, B, T and P are held (`GetAsyncKeyState`). That is looking, not intercepting: there is no keyboard hook, the game still receives every key, and no other key is read. With `hotkeys=off` it asks nothing.
5. **How it draws.** The meters open a transparent, click-through, always-on-top window of their own, draw into it with their own Direct3D device and hand the picture to Windows to lay over the game. It creates no swap chain and hooks no `Present`, so NVIDIA Smooth Motion cannot make it flicker. The price is that it is not in the game's own picture output: NVIDIA's game recording will not contain it. With `display=frame` it works the other way: just before the game hands over each frame (`Present`), the mod draws the dials into that frame and then gives the game back its drawing state exactly as it was, so recordings and Discord's sharing of the game's window show them.
6. **What it does not do.** No driver, no injection from outside, no opening of the game's process to read or write it, no hiding of the module or window, no touching of anything of the anti-cheat's, no network connection. The window and `version.dll` are ordinary, visible things.
7. **Diagnostic mode.** `[meters] capture=1` in `settings.ini` (off by default) writes raw windows of your own car's memory to a file while you drive, so the author can find what else the game holds. Also read only. It is your choice, and when it is off nothing of it happens.

### Limits

- Run the game windowed or borderless. In exclusive full screen the meter window may not be visible.
- In the default window mode, recordings and Discord's sharing of the game's window do not show the meters; see "Streaming and recording" above.
- A game update can break the way the numbers are found, and the meters then stay hidden. If that happens, remove it and wait for a new version.
- When you report a problem, attach `%LOCALAPPDATA%\RacingMasterMod\mod.log`.
