# Racing Master Mod

[繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

《巔峰極速》（Racing Master）PC 版的兩個小模組，各自單獨下載：

- **音樂面板**：比賽時直接在遊戲裡放自己的歌，或控制 Spotify、瀏覽器正在播的音樂，不用切出遊戲。
- **儀表**：把遊戲裡的時速表和轉速表換成你選的外觀（內附兩款）。[說明在這裡](#儀表時速表與轉速表)。

兩個都叫 `version.dll`，遊戲資料夾裡一次只能放一個。

這是玩家自己做的免費模組，跟網易沒有任何關係。

![正在播歌的音樂面板，上面打開了設定](docs/screenshots/panel.png)

**音樂面板**只在遊戲畫面上畫一個面板、播你的歌，不改遊戲檔案、不讀寫遊戲記憶體，也不連網路。**儀表不一樣：它要讀遊戲記憶體**，詳情在[儀表](#儀表時速表與轉速表)那一節。

### 用之前請先看

- **遊戲並沒有允許加模組。**《巔峰極速》有反作弊，用了有可能被封號，請自己衡量。
- **新版本先用分身帳號試。**封號不一定馬上發生，今天沒事不代表以後沒事。
- **風險自負。**遊戲、電腦或帳號出了任何問題，作者都不負責（見 MIT 授權）。
- **遊戲更新後可能會失效。**遇到的話先移除，等新版本。
- 模組永遠不會想辦法躲過反作弊。遊戲要是擋下它，就到此為止。

### 安裝

1. 下載 **[racing-master-music-player.zip](https://github.com/NikuPAN/racing-master-mod/releases/latest/download/racing-master-music-player.zip)**（永遠是最新版）。也可以在這個頁面右邊的 **Releases**，找標著綠色 **Latest** 的 **Music player**。
2. 對 `.zip` 按右鍵，選「全部解壓縮」，裡面就有 `version.dll`。
3. 把遊戲和啟動器完全關掉。
4. 對遊戲捷徑按右鍵，選「開啟檔案位置」，再打開 `Binaries`、`Win64`。看得到 `g112-Win64-Shipping` 就對了。預設路徑是 `C:\Program Files (x86)\g112\Binaries\Win64`。
5. 把 `version.dll` 拖進去。Windows 問權限就按「繼續」；說已經有同名檔案（舊版）就選取代。
6. 照平常開遊戲。畫面下方出現提示後，按 **Insert** 打開面板。

只想聽自己的歌的話，到遊戲的聲音設定把音樂調低或關掉。

### 移除

關掉遊戲，刪掉 `Win64` 資料夾裡的 `version.dll` 就好。歌單和設定放在 `%LOCALAPPDATA%\RacingMasterMod`（貼到檔案總管的網址列就能打開），不要的話整個資料夾一起刪。

### 怎麼用

按 **Insert** 打開或收起面板。面板開著也能照樣開車：點在面板上只會操作面板，點在別的地方一樣交給遊戲。

面板最左邊的兩個按鈕切換音樂來源：

- **我的檔案**：播你電腦裡的歌。按「加入檔案」或「加入資料夾」，或者把歌複製到 `%LOCALAPPDATA%\RacingMasterMod\music`，每次開遊戲都會自動加進歌單。
- **其他程式**：控制 Spotify、瀏覽器這類正在播音樂的程式。按鈕變灰的話，代表那個程式不開放這項操作，滑鼠停在上面會說明原因。

重複按鈕旁邊是**隨機播放**（只用在我的檔案）：每首歌播過一次才會重複，很久沒聽的歌先播，同一個歌手不會連著出現。

![歌單展開：加入檔案、加入資料夾、清空清單和歌曲數量](docs/screenshots/list.png)

「設定」裡可以換語言、文字大小和面板位置（四個角落、上方中間或下方中間），還有三個開關：

- **遊戲不在前景時暫停音樂**
- **每首歌音量一樣**：大聲和小聲的歌用差不多的音量播。每首歌第一次會在背景量一次音量。
- **精簡面板**：縮成一列，只留播放按鈕、歌名、進度和音量，適合放在畫面邊角。

![精簡面板：一列放得下播放按鈕、歌名、進度和音量](docs/screenshots/compact.png)

![其他程式：控制 Chrome 正在播的歌](docs/screenshots/other-app.png)

比賽中可以用的按鍵，面板收起來也有效：

| 按鍵 | 功能 |
|---|---|
| Insert | 打開或收起面板 |
| F5 | 停止 |
| F6 | 上一首 |
| F7 | 播放或暫停 |
| F8 | 下一首 |
| F9 | 重複方式：不重複、這一首、整個清單 |
| F10 | 開關隨機播放 |

鍵盤上的多媒體鍵也可以控制你的歌。

### 支援的格式

MP3、FLAC、WAV、OGG、Opus 和 M4A（AAC、Apple Lossless）。不支援 `.webm`，請先轉成 `.opus`。Windows「N」版本要先安裝「媒體功能套件」才能播 M4A。

### 遇到問題

- **按 Insert 沒反應：**檔名要剛好是 `version.dll`（不是 `version (1).dll`），而且要跟 `g112-Win64-Shipping` 放在同一個資料夾。
- **面板一閃一閃：**到 NVIDIA App 把這個遊戲的 Smooth Motion 關掉。
- **其他問題：**回報時請附上 `%LOCALAPPDATA%\RacingMasterMod\mod.log`。紀錄檔裡有你歌曲的檔名和資料夾路徑，路徑裡會看到你的 Windows 使用者名稱。

### 進階設定

大部分設定在面板裡就能改。想換按鍵或面板模式，就在 `%LOCALAPPDATA%\RacingMasterMod` 裡建一個 `settings.ini`：

```ini
[panel]
; on = 完整面板（預設）
; keys = 面板照樣顯示，但只能用按鍵控制，不能點（對遊戲的影響最小）
; off = 不顯示面板，也不播音樂
mode=on

[keys]
; 例如 Insert、F7、Home，前面可以加 Ctrl+、Shift+ 或 Alt+；none = 不用這個鍵
panel=Insert
stop=F5
previous=F6
play_pause=F7
next=F8
loop=F9
shuffle=F10
; 1 = 鍵盤的多媒體鍵可以控制你的歌
media_keys=1
```

### 儀表（時速表與轉速表）

比賽時在螢幕右下角顯示時速、轉速和檔位，外觀可以換。內附一款外觀 `normal`：左邊較小的時速表，右邊較大的轉速表。時速表的最高刻度跟著你的車級別走：Sport 260、Performance 300、Extreme 360 公里；轉速表的最高刻度跟著車的轉速上限：上限四捨五入到千轉，再加一千轉。不在比賽裡（選車、車庫、領獎台、讀取畫面）就不會顯示。

**它跟音樂面板最大的不同：儀表要讀遊戲的記憶體。** 為了知道你那台車的時速、轉速和檔位，它會從遊戲記憶體裡讀這幾個數字。只讀，不寫入、不改遊戲程式、不連網路，畫面是另外開一個透明視窗疊在遊戲上，不碰遊戲的畫面輸出。但這比音樂面板更貼近遊戲本身，沒有人知道反作弊怎麼看這件事，所以風險可能比音樂面板高一些。建議先用分身帳號，下面[有完整的說明](#儀表到底怎麼運作風險有多大實話)。

#### 安裝儀表

1. 到 **Releases** 找標題是「Speedometer and tachometer」的那一版，下載 `racing-master-hud.zip`，解壓縮。
2. 把遊戲和啟動器完全關掉。
3. 把 `version.dll` 拖進遊戲的 `Binaries\Win64` 資料夾（找法跟上面音樂面板的步驟 4、5 一樣）。如果裡面已經有音樂面板的 `version.dll`，這個會取代它，兩個不能同時用。
4. 把解壓出來的 `skins` 資料夾，整個複製到 `%LOCALAPPDATA%\RacingMasterMod`（貼到檔案總管的網址列就能打開；沒有這個資料夾的話，先開一次遊戲，或自己建一個）。
5. 開遊戲、進比賽，右下角就會出現儀表。

#### 換外觀、位置和大小

預設用 `normal`。要改的話，在 `%LOCALAPPDATA%\RacingMasterMod` 裡建一個 `settings.ini`：

```ini
[meters]
; skins 資料夾裡的資料夾名稱（內附的是 normal）
skin=normal
; 位置：top-left、top-centre、top-right、bottom-left、bottom-centre、bottom-right
corner=bottom-right
; 大小，單位是百分比（25 到 400）
scale=100
; 離螢幕邊緣的距離（像素）
margin=24
; 0 = 不顯示儀表
mode=on
```

#### 儀表到底怎麼運作，風險有多大（實話）

**簡單說：**

- 遊戲沒有把時速、轉速開放給外掛。儀表要畫自己的錶，就得知道你那台車現在的數字。
- 它的做法是從遊戲自己的記憶體裡**讀**這幾個數字：時速、轉速、檔位，還有車的級別。這些數字本來就放在那裡，遊戲每一刻都在更新。就像站在遊戲後面，看一眼它自己記的帳。
- 它只讀，不改。不會改任何數字，不改遊戲檔案，不連網路，也不送任何東西出去。
- 錶畫在另外開的一個透明視窗裡，疊在遊戲上面，不碰遊戲自己的畫面。

**我們刻意做了什麼，讓痕跡盡量小：**

- 只讀，從不寫入遊戲的記憶體。
- 不在遊戲的程式裡掛鉤子，也不改遊戲的程式碼。儀表版連遊戲的畫面輸出都不掛。
- 不改遊戲檔案，不連網路。
- 不躲。沒有隱藏自己，沒有繞過或關掉反作弊，也沒有從外面把程式塞進遊戲。遊戲要是擋下它，就到此為止。
- 只在遊戲裡啟動。其他程式載入它的時候，它什麼也不做。

**我們能說的，和不能說的：**

- 能說的：上面這些都是事實，程式碼是公開的，你可以自己檢查。作者自己在分身帳號上測試，到目前為止沒有遇到任何問題。
- 不能說的：它會不會被遊戲的反作弊算進去。遊戲有反作弊（網易的，還有一個在系統層級運作的驅動程式），它看什麼、怎麼判斷，外人不知道，也沒有公開的規則。
- 讀別的程式的記憶體，不管原因是什麼，反作弊都有辦法注意到；它看得到「有東西在讀」，看不到我們只是為了畫一個錶。模組用 `version.dll` 這個檔名放在遊戲資料夾裡，這種放法同樣有可能被看見。
- 規則也可能隨著遊戲更新改變，所以今天的情況不能代表以後。
- 因此我們沒辦法保證，也不會說它「安全」。這是你自己的決定；想降低風險的話，請像作者一樣先用分身帳號。

**技術細節（給想知道的人）：**

1. **載入方式。** 儀表是一個叫 `version.dll` 的檔案，放在 `g112-Win64-Shipping.exe` 旁邊。Windows 會先載入它，而不是系統的 `version.dll`；它把原本的 17 個函式原樣轉給系統的那一份，所以遊戲看不出差別。只有在這個遊戲的程式裡它才會啟動，別的程式載入它時只做轉發。
2. **怎麼找到資料。** 啟動後，一條執行緒在遊戲程式的資料區裡找 Unreal Engine 4.26 的名稱表和物件表（靠它們的形狀認出來）。再用遊戲自己登記的函式名（`GetEngineRPM`、`GetSpeedKPH`、`GetCurrentGear` 等）找到取得數字的程式碼，**直接讀那幾行機器碼**，從裡面看出每個數字放在車的資料結構的哪個位置。位置不是寫死的，遊戲更新只要沒改程式碼的樣子，仍然找得到。
3. **怎麼讀。** 每秒約 100 次，用有保護的方式讀那幾個位置的數字（讀不到就放棄，不會當掉遊戲）。從頭到尾沒有執行遊戲的任何函式，沒有寫入，沒有改程式碼。哪一台是你的車，是看遊戲自己的比賽進度記錄裡記的是哪一台，不是用猜的。
4. **怎麼畫。** 儀表自己開一個透明、可以點穿、永遠在最上面的視窗，用自己的 Direct3D 裝置畫好，再交給 Windows 疊在遊戲上。它不建立畫面輸出（swap chain），也不掛 `Present`，所以 NVIDIA Smooth Motion 不會讓它閃，代價是遊戲自己的畫面輸出裡沒有它：用 NVIDIA 的遊戲錄影不會錄到儀表。
5. **它沒有做的事。** 沒有驅動程式，沒有從外部注入，沒有開啟遊戲的行程去讀或寫，沒有隱藏模組或視窗，沒有碰反作弊的任何東西，沒有網路連線。視窗和 `version.dll` 都是一般的、看得到的東西。
6. **診斷模式。** `settings.ini` 裡的 `[meters] capture=1`（預設關閉）會在你開車時，把你自己那台車的一些原始記憶體片段寫進檔案，給作者找出遊戲還有哪些資料（渦輪、輪胎溫度、G 力）。同樣是只讀。要用不用由你決定，不開就完全不會做。

#### 儀表的限制

- 遊戲要用視窗或無邊框視窗模式。獨佔全螢幕時，儀表視窗可能看不到。
- 遊戲更新後，讀記憶體的做法有可能失效，儀表就不會顯示。遇到的話先移除，等新版本。
- 回報問題請附上 `%LOCALAPPDATA%\RacingMasterMod\mod.log`。

### 自己編譯

需要 Visual Studio 2022 以上（含 C++）。`build\build.ps1` 會編出 `out\version.dll`。儀表的原始碼在 `meters/readout` 分支，那邊的 `build.ps1` 會編出三個 `version.dll`（音樂面板加儀表、只有音樂面板、只有儀表）。`tools\run-host-test.ps1` 不用開遊戲就能跑完整測試。

### 授權

MIT，見 [LICENSE](LICENSE)。用到的第三方函式庫和它們的授權見 [THIRD_PARTY.md](THIRD_PARTY.md)。

---

## English

Two small mods for the PC version of Racing Master (巔峰極速), downloaded separately:

- **Music panel**: play your own songs while you race, or control what Spotify or your browser is playing, without leaving the game.
- **Meters**: replace the game's speedometer and tachometer with a look of your choice (two come with it). [Details here](#meters-speedometer-and-tachometer).

Both are called `version.dll`, so only one can be in the game folder at a time.

This is a free fan-made mod with no connection to NetEase.

![The music panel playing a song, with the settings open](docs/screenshots/panel.png)

The **music panel** draws a panel on the game's screen and plays your music. It does not change game files, does not read or write the game's memory, and never goes online. **The meters are different: they read the game's memory.** See the [meters](#meters-speedometer-and-tachometer) section.

### Read this first

- **The game does not allow mods.** Racing Master has anti-cheat, and using this could get your account banned. Decide for yourself.
- **Try each new version on a spare account first.** A ban does not always come right away.
- **Use it at your own risk.** If anything goes wrong with your game, your PC or your account, the authors are not responsible (see the MIT licence).
- **A game update can break it.** If that happens, remove it and wait for a new version.
- The mod will never try to hide from the anti-cheat. If the game blocks it, that's the end of it.

### Install

1. Download **[racing-master-music-player.zip](https://github.com/NikuPAN/racing-master-mod/releases/latest/download/racing-master-music-player.zip)** (always the newest version). You can also find it under **Releases** on the right of this page: the **Music player** with the green **Latest** label.
2. Right-click the `.zip`, choose **Extract All**, and you will find `version.dll` inside.
3. Close the game and its launcher completely.
4. Right-click the game's shortcut, choose **Open file location**, then open `Binaries` and `Win64`. You are in the right place if you can see `g112-Win64-Shipping`. The usual path is `C:\Program Files (x86)\g112\Binaries\Win64`.
5. Drag `version.dll` in. If Windows asks for permission, click **Continue**; if it says the file already exists (an older version), replace it.
6. Start the game as usual. When a short note appears at the bottom of the screen, press **Insert** to open the panel.

To hear only your own music, turn the music down or off in the game's sound settings.

### Remove

Close the game and delete `version.dll` from the `Win64` folder. That's it. Your song list and settings are in `%LOCALAPPDATA%\RacingMasterMod` (paste it into the File Explorer address bar); delete that folder too if you don't want them.

### Using it

**Insert** shows or hides the panel. You can keep driving with it open: clicks on the panel stay on the panel, and clicks anywhere else go to the game.

The two buttons at the left of the panel choose where the music comes from:

- **My files**: songs on your computer. Use **Add files** or **Add folder**, or copy songs into `%LOCALAPPDATA%\RacingMasterMod\music` and they are added every time the game starts.
- **Other app**: controls Spotify, a browser or another app that is playing music. A greyed-out button means that app doesn't allow it; rest the pointer on it to see why.

Next to the repeat button is **shuffle** (My files only): every song plays once before any repeats, songs you haven't heard lately come first, and the same artist never plays twice in a row.

![The song list open: Add files, Add folder, Clear list and the song count](docs/screenshots/list.png)

**Settings** has the language, the text size and where the panel sits (any corner, top centre or bottom centre), plus three switches:

- **Pause music when the game is not in focus**
- **Same volume for every song**: quiet and loud songs play at about the same volume. Each song is checked once in the background the first time.
- **Compact panel**: one row with the play buttons, the song, the time and the volume, for a corner of the screen.

![The compact panel: play buttons, the song, the time and the volume in one row](docs/screenshots/compact.png)

![Other app: controlling the song playing in Chrome](docs/screenshots/other-app.png)

Keys you can use while racing, even with the panel hidden:

| Key | Does |
|---|---|
| Insert | show or hide the panel |
| F5 | stop |
| F6 | previous song |
| F7 | play or pause |
| F8 | next song |
| F9 | repeat: off, this song, the whole list |
| F10 | shuffle on or off |

Your keyboard's media keys work for your songs too.

### Formats

MP3, FLAC, WAV, OGG, Opus and M4A (AAC, Apple Lossless). `.webm` is not supported; convert it to `.opus` first. On Windows "N" editions, install the Media Feature Pack to play M4A.

### Problems

- **Insert does nothing:** the file must be called exactly `version.dll` (not `version (1).dll`) and sit in the same folder as `g112-Win64-Shipping`.
- **The panel flickers:** turn off Smooth Motion for this game in the NVIDIA app.
- **Anything else:** attach `%LOCALAPPDATA%\RacingMasterMod\mod.log` to your report. It contains your songs' file names and folder paths, which show your Windows user name.

### Advanced settings

Most settings are in the panel. To change the keys or the panel mode, create `settings.ini` in `%LOCALAPPDATA%\RacingMasterMod`:

```ini
[panel]
; on = the full panel (default)
; keys = the panel is shown but only the keys control it, no clicks (the lightest touch on the game)
; off = no panel and no music
mode=on

[keys]
; a key such as Insert, F7 or Home, optionally with Ctrl+, Shift+ or Alt+; none = no key
panel=Insert
stop=F5
previous=F6
play_pause=F7
next=F8
loop=F9
shuffle=F10
; 1 = your keyboard's media keys control your songs
media_keys=1
```

### Meters (speedometer and tachometer)

During a race this shows your speed, revs and gear at the bottom right of the screen, in a look you can change. One look comes with it, `normal`: a smaller speedometer on the left and a bigger tachometer on the right. The speedometer's top mark follows your car's class: Sport 260, Performance 300, Extreme 360 km/h; the tachometer's top mark follows the car's rev limit: the limit rounded to the nearest 1000, plus 1000. It is hidden outside a race (car selection, garage, podium, loading screens).

**The big difference from the music panel: the meters read the game's memory.** To know your car's speed, revs and gear, they read those numbers from the game's memory. Read only: nothing is written, no game code is changed, nothing goes online, and the picture is a separate transparent window laid over the game, so the game's own picture output is not touched. Still, this is closer to the game than the music panel is, nobody knows how the anti-cheat sees it, so the risk may be a little higher. We suggest a spare account first, and [the full explanation is below](#how-the-meters-really-work-and-what-the-risk-is-the-plain-truth).

#### Install the meters

1. Under **Releases**, find the one titled "Speedometer and tachometer", download `racing-master-hud.zip` and unzip it.
2. Close the game and its launcher completely.
3. Drag `version.dll` into the game's `Binaries\Win64` folder (same place as steps 4 and 5 of the music panel above). If the music panel's `version.dll` is already there, this one replaces it; you cannot use both.
4. Copy the whole `skins` folder from the zip into `%LOCALAPPDATA%\RacingMasterMod` (paste that into the File Explorer address bar; if the folder does not exist, start the game once or create it).
5. Start the game and enter a race. The meters appear at the bottom right.

#### Change the look, place and size

`normal` is used by default. To change it, create `settings.ini` in `%LOCALAPPDATA%\RacingMasterMod`:

```ini
[meters]
; the name of a folder inside "skins" (the one that comes with it is normal)
skin=normal
; place: top-left, top-centre, top-right, bottom-left, bottom-centre, bottom-right
corner=bottom-right
; size in percent (25 to 400)
scale=100
; distance from the screen edges in pixels
margin=24
; 0 = no meters
mode=on
```

#### How the meters really work, and what the risk is (the plain truth)

**In plain words:**

- The game does not offer speed or revs to add-ons. To draw its own dials, the mod has to know your car's numbers.
- It does that by **reading** those numbers from the game's own memory: speed, revs, gear and the car's class. They are already there; the game updates them every moment. It is like standing behind the game and glancing at the book it keeps.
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
- Reading another program's memory, for whatever reason, is something anti-cheat tools are able to notice; they can see that something is reading, not that it is only to draw a dial. The mod sits in the game folder as a file called `version.dll`, and that way of loading can be noticed too.
- The rules can also change with a game update, so how things are today does not tell us how they will be later.
- So we cannot give a guarantee and will not call it "safe". The decision is yours; if you want to lower the risk, do what the author does and use a spare account first.

**Technical detail, for those who want it:**

1. **How it loads.** The mod is a file called `version.dll` placed next to `g112-Win64-Shipping.exe`. Windows loads it instead of the system's `version.dll`; it forwards the original 17 functions unchanged to the real one, so the game cannot tell the difference. It only starts inside this game's process; in any other program it only forwards.
2. **How it finds the data.** After start-up a thread looks through the game executable's data for Unreal Engine 4.26's name table and object table (recognised by their shape). Then, using the function names the game registers itself (`GetEngineRPM`, `GetSpeedKPH`, `GetCurrentGear` and so on), it finds the code that fetches each number and **reads those few instructions** to see where in the car's data structure each number lives. The places are not hard-coded, so a game update that does not change the shape of that code is still followed.
3. **How it reads.** About 100 times a second, with guarded reads (an unreadable address is given up on, it cannot crash the game). No game function is ever run, nothing is written, no code is patched. Which car is yours is taken from the game's own race-progress record, not guessed.
4. **How it draws.** The meters open a transparent, click-through, always-on-top window of their own, draw into it with their own Direct3D device and hand the picture to Windows to lay over the game. It creates no swap chain and hooks no `Present`, so NVIDIA Smooth Motion cannot make it flicker. The price is that it is not in the game's own picture output: NVIDIA's game recording will not contain it.
5. **What it does not do.** No driver, no injection from outside, no opening of the game's process to read or write it, no hiding of the module or window, no touching of anything of the anti-cheat's, no network connection. The window and `version.dll` are ordinary, visible things.
6. **Diagnostic mode.** `[meters] capture=1` in `settings.ini` (off by default) writes raw windows of your own car's memory to a file while you drive, so the author can find what else the game holds (turbo, tyre temperatures, G-force). Also read only. It is your choice, and when it is off nothing of it happens.

#### Limits of the meters

- The game must run in windowed or borderless mode. In exclusive full screen the meter window may not be visible.
- A game update can break the way the numbers are found, and the meters then stay hidden. If that happens, remove it and wait for a new version.
- When you report a problem, attach `%LOCALAPPDATA%\RacingMasterMod\mod.log`.

### Build it yourself

You need Visual Studio 2022 or newer with C++. `build\build.ps1` builds `out\version.dll`. The meters' source is on the `meters/readout` branch, where `build.ps1` builds three `version.dll` files (music panel and meters, music panel only, meters only). `tools\run-host-test.ps1` runs the full test suite without the game.

### Licence

MIT, see [LICENSE](LICENSE). The third-party libraries and their licences are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
