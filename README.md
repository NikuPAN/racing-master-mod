# Racing Master Mod

[繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

《巔峰極速》（Racing Master）PC 版的免費模組。每個模組各自下載、各自安裝，說明、下載和截圖都在各自的頁面：

- [音樂面板](docs/music-player.md)
- [儀表](docs/meters.md)

每個模組都叫 `version.dll`，遊戲資料夾裡一次只能放一個。這是玩家自己做的模組，跟網易沒有關係。

### 使用前請先看

- **遊戲沒有允許用模組。**《巔峰極速》有反作弊，用了可能被封號，請自己斟酌。
- **新版本先用分身帳號試。**封號不一定馬上來，今天沒事，不代表以後沒事。
- **後果自負。**遊戲、電腦或帳號出了問題，作者不負責（見 MIT 授權）。
- **遊戲更新後可能失效。**碰到的話先移除，等新版本。
- 模組不會想辦法躲反作弊。遊戲要是擋下它，就到此為止。
- **每個模組碰到遊戲的程度不一樣，風險也不一樣。**用之前請先看那個模組的說明頁。

### 自己編譯

需要 Visual Studio 2022 以上（含 C++）。`build\build.ps1` 會編出三個 `version.dll`：`out\all`（全部模組）、`out\music`（只有音樂面板）、`out\hud`（只有儀表）。`tools\run-host-test.ps1` 不用開遊戲就能跑完整測試。

### 授權

MIT，見 [LICENSE](LICENSE)。用到的第三方函式庫和授權見 [THIRD_PARTY.md](THIRD_PARTY.md)。

---

## English

Free mods for the PC version of Racing Master (巔峰極速). Each mod is downloaded and installed on its own; its guide, download and screenshots are on its own page:

- [Music player](docs/music-player.md)
- [Meters](docs/meters.md)

Every mod is a file called `version.dll`, so only one can be in the game folder at a time. This is a fan-made mod with no connection to NetEase.

### Read this first

- **The game does not allow mods.** Racing Master has anti-cheat, and using this could get your account banned. Decide for yourself.
- **Try each new version on a spare account first.** A ban does not always come right away.
- **You use it at your own risk.** If anything goes wrong with your game, your PC or your account, the authors are not responsible (see the MIT licence).
- **A game update can break it.** If that happens, remove it and wait for a new version.
- The mod will never try to hide from the anti-cheat. If the game blocks it, that is the end of it.
- **Each mod touches the game in its own way and carries its own risk.** Read a mod's page before you use it.

### Build it yourself

You need Visual Studio 2022 or newer with C++. `build\build.ps1` builds three `version.dll` files: `out\all` (every mod), `out\music` (music player only) and `out\hud` (meters only). `tools\run-host-test.ps1` runs the full test suite without the game.

### Licence

MIT, see [LICENSE](LICENSE). The third-party libraries and their licences are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
