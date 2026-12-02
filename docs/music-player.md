# 音樂面板 · Music player

[← Racing Master Mod](../README.md) · [繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

比賽時直接在遊戲畫面上播放自己的音樂，或控制 Spotify、瀏覽器正在播放的音樂，不必切出遊戲。

![正在播放音樂的音樂面板，設定已展開](screenshots/panel.png)

音樂面板只會在遊戲畫面上顯示一個面板，並播放你的音樂。它不修改遊戲檔案、不讀寫遊戲記憶體，也不連網。

使用前請先看[首頁](../README.md)的注意事項：遊戲不允許使用模組，帳號可能被封，每個新版本都請先用分身帳號測試。

### 安裝

1. 下載 **[racing-master-music-player.zip](https://github.com/NikuPAN/racing-master-mod/releases/latest/download/racing-master-music-player.zip)**（永遠是最新版）。也可以在頁面右側的 **Releases** 裡，找標有綠色 **Latest** 的 **Music player**。
2. 在 `.zip` 上按右鍵，選「全部解壓縮」，就會看到 `version.dll`。
3. 把遊戲和啟動器完全關閉。
4. 在遊戲捷徑上按右鍵，選「開啟檔案位置」，再依序進入 `Binaries`、`Win64`。看到 `g112-Win64-Shipping` 就表示找對了。預設路徑是 `C:\Program Files (x86)\g112\Binaries\Win64`。
5. 把 `version.dll` 拖進去。如果 Windows 要求權限，按「繼續」；如果提示已有同名檔案（舊版），選擇取代。
6. 照常開啟遊戲。畫面下方出現提示後，按 **Insert** 開啟面板。

如果只想聽自己的音樂，可以到遊戲的音效設定，把背景音樂調低或關閉。

### 移除

關閉遊戲，刪除 `Win64` 資料夾裡的 `version.dll` 即可。播放清單和設定存放在 `%LOCALAPPDATA%\RacingMasterMod`（把這串路徑貼到檔案總管的網址列就能開啟），不需要的話可以整個資料夾刪除。

### 使用方式

按 **Insert** 開啟或收起面板。面板開著時照樣可以開車：點擊面板只會操作面板，點擊其他地方則照常交給遊戲。

面板最左側的兩個按鈕用來選擇音樂來源：

- **我的檔案**：播放電腦裡的音樂。按「加入檔案」或「加入資料夾」即可加入；也可以把音樂複製到 `%LOCALAPPDATA%\RacingMasterMod\music`，每次開啟遊戲都會自動加入播放清單。
- **其他程式**：控制 Spotify、瀏覽器等正在播放音樂的程式。按鈕呈灰色，代表那個程式不允許外部控制；把滑鼠停在按鈕上會顯示原因。

重複播放按鈕旁邊是**隨機播放**（僅適用於「我的檔案」）：每首歌都會先播完一輪才重複，越久沒聽的歌越先播，同一位歌手的歌也不會連續出現。

![展開的播放清單：加入檔案、加入資料夾、清空清單和歌曲數量](screenshots/list.png)

「設定」裡可以切換語言、文字大小和面板位置（四個角落、上方置中或下方置中），另外還有三個開關：

- **遊戲不在前景時暫停音樂**
- **每首歌音量一樣**：讓大聲和小聲的歌播放起來音量相近。每首歌第一次播放時，會在背景測量一次音量。
- **精簡面板**：縮成一列，只保留播放按鈕、歌名、時間和音量，適合放在畫面角落。

![精簡面板：播放按鈕、歌名、時間和音量排成一列](screenshots/compact.png)

![其他程式：控制 Chrome 正在播放的歌](screenshots/other-app.png)

比賽中可以使用以下按鍵，即使面板收起來也有效：

| 按鍵 | 功能 |
|---|---|
| Insert | 開啟／收起面板 |
| F5 | 停止 |
| F6 | 上一首 |
| F7 | 播放／暫停 |
| F8 | 下一首 |
| F9 | 切換重複模式：不重複、單曲重複、全部重複 |
| F10 | 開啟／關閉隨機播放 |

使用「我的檔案」時，鍵盤上的多媒體鍵也能控制播放。

### 支援的格式

MP3、FLAC、WAV、OGG、Opus 和 M4A（AAC、Apple Lossless）。不支援 `.webm`，請先轉檔成 `.opus`。Windows「N」版本需要先安裝「媒體功能套件」才能播放 M4A。

### 常見問題

- **按 Insert 沒有反應：**檔名必須是 `version.dll`（不能是 `version (1).dll`），而且要和 `g112-Win64-Shipping` 放在同一個資料夾。
- **面板一直閃爍：**請到 NVIDIA App 關閉這款遊戲的 Smooth Motion。
- **其他問題：**回報時請附上 `%LOCALAPPDATA%\RacingMasterMod\mod.log`。檔案裡有你的歌曲檔名和資料夾路徑，路徑中可能看得到你的 Windows 使用者名稱。

### 進階設定

大部分設定都能在面板裡調整。如果想更改按鍵或面板模式，請在 `%LOCALAPPDATA%\RacingMasterMod` 新增一個 `settings.ini`：

```ini
[panel]
; on = 完整面板（預設）
; keys = 照常顯示面板，但只能用按鍵操作、不能點擊（對遊戲的影響最小）
; off = 不顯示面板，也不播放音樂
mode=on

[keys]
; 可填 Insert、F7、Home 等按鍵，前面可加上 Ctrl+、Shift+ 或 Alt+；填 none 表示不使用
panel=Insert
stop=F5
previous=F6
play_pause=F7
next=F8
loop=F9
shuffle=F10
; 1 = 使用「我的檔案」時，鍵盤的多媒體鍵可以控制播放
media_keys=1
```

---

## English

Play your own songs over the game while you race, or control what Spotify or your browser is playing, without leaving the game.

![The music player playing a song, with the settings open](screenshots/panel.png)

The music player draws a panel on the game's screen and plays your music. It does not change game files, does not read or write the game's memory, and never goes online.

Please read the warnings on the [front page](../README.md) first: the game does not allow mods, an account can be banned, and a new version should go on a spare account first.

### Install

1. Download **[racing-master-music-player.zip](https://github.com/NikuPAN/racing-master-mod/releases/latest/download/racing-master-music-player.zip)** (always the newest version). You can also find it under **Releases** on the right of the page: the **Music player** with the green **Latest** label.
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

![The song list open: Add files, Add folder, Clear list and the song count](screenshots/list.png)

**Settings** has the language, the text size and where the panel sits (any corner, top centre or bottom centre), plus three switches:

- **Pause music when the game is not in focus**
- **Same volume for every song**: quiet and loud songs play at about the same volume. Each song is checked once in the background the first time.
- **Compact panel**: one row with the play buttons, the song, the time and the volume, for a corner of the screen.

![The compact panel: play buttons, the song, the time and the volume in one row](screenshots/compact.png)

![Other app: controlling the song playing in Chrome](screenshots/other-app.png)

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
