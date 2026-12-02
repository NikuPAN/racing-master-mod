# Racing Master Mod

[繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

《巔峰極速》（Racing Master）PC 版的免費模組，目前有兩個，各自下載、各自安裝：

| 模組 | 做什麼 | 說明 |
|---|---|---|
| **音樂面板** | 比賽時在遊戲畫面上放自己的歌，或控制 Spotify、瀏覽器正在播的音樂 | [音樂面板說明](docs/music-player.md) |
| **儀表** | 比賽時在畫面角落顯示時速、轉速和檔位，還有輪胎溫度、渦輪增壓、G 力等，外觀可以換 | [儀表說明](docs/meters.md) |

兩個檔案都叫 `version.dll`，遊戲資料夾裡一次只能放一個。這是玩家自己做的模組，跟網易沒有關係。

![正在播歌的音樂面板，上面打開了設定](docs/screenshots/panel.png)

### 使用前請先看

- **遊戲沒有允許用模組。**《巔峰極速》有反作弊，用了可能被封號，請自己斟酌。
- **新版本先用分身帳號試。**封號不一定馬上來，今天沒事，不代表以後沒事。
- **後果自負。**遊戲、電腦或帳號出了問題，作者不負責（見 MIT 授權）。
- **遊戲更新後可能失效。**碰到的話先移除，等新版本。
- 模組不會想辦法躲反作弊。遊戲要是擋下它，就到此為止。
- **音樂面板和儀表的風險不一樣。**音樂面板只在畫面上畫東西，不碰遊戲的記憶體。儀表要讀遊戲的記憶體才拿得到時速和轉速，離遊戲更近，風險也可能更高。想用儀表的話，請先看[儀表說明](docs/meters.md)裡的「風險」一節。

### 下載

- 音樂面板：[racing-master-music-player.zip](https://github.com/NikuPAN/racing-master-mod/releases/latest/download/racing-master-music-player.zip)（永遠是最新版）。
- 儀表：到頁面右邊的 **Releases**，找標題是「Speedometer and tachometer」的那一版。

安裝步驟在各自的說明頁。

### 自己編譯

需要 Visual Studio 2022 以上（含 C++）。`build\build.ps1` 會編出三個 `version.dll`：`out\all`（音樂面板加儀表）、`out\music`（只有音樂面板）、`out\hud`（只有儀表）。`tools\run-host-test.ps1` 不用開遊戲就能跑完整測試。

### 授權

MIT，見 [LICENSE](LICENSE)。用到的第三方函式庫和授權見 [THIRD_PARTY.md](THIRD_PARTY.md)。

---

## English

Free mods for the PC version of Racing Master (巔峰極速). There are two, downloaded and installed separately:

| Mod | What it does | Guide |
|---|---|---|
| **Music player** | Plays your own songs over the game while you race, or controls what Spotify or your browser is playing | [Music player guide](docs/music-player.md) |
| **Meters** | Shows speed, revs and gear in a corner of the screen during a race, plus tyre temperatures, turbo boost, G-force and more, in a look you can change | [Meters guide](docs/meters.md) |

Both files are called `version.dll`, so only one can be in the game folder at a time. This is a fan-made mod with no connection to NetEase.

![The music player playing a song, with the settings open](docs/screenshots/panel.png)

### Read this first

- **The game does not allow mods.** Racing Master has anti-cheat, and using this could get your account banned. Decide for yourself.
- **Try each new version on a spare account first.** A ban does not always come right away.
- **You use it at your own risk.** If anything goes wrong with your game, your PC or your account, the authors are not responsible (see the MIT licence).
- **A game update can break it.** If that happens, remove it and wait for a new version.
- The mod will never try to hide from the anti-cheat. If the game blocks it, that is the end of it.
- **The two mods carry different risk.** The music player only draws on the screen and never touches the game's memory. The meters read the game's memory to get speed and revs, which is closer to the game and may carry more risk. If you want the meters, read the "Risk" section of the [meters guide](docs/meters.md) first.

### Download

- Music player: [racing-master-music-player.zip](https://github.com/NikuPAN/racing-master-mod/releases/latest/download/racing-master-music-player.zip) (always the newest version).
- Meters: under **Releases** on the right of this page, find the one titled "Speedometer and tachometer".

The install steps are on each mod's guide page.

### Build it yourself

You need Visual Studio 2022 or newer with C++. `build\build.ps1` builds three `version.dll` files: `out\all` (music player and meters), `out\music` (music player only) and `out\hud` (meters only). `tools\run-host-test.ps1` runs the full test suite without the game.

### Licence

MIT, see [LICENSE](LICENSE). The third-party libraries and their licences are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
