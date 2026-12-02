# Racing Master Mod

[繁體中文](#繁體中文) · [English](#english)

---

## 繁體中文

《巔峰極速》（Racing Master）PC 版的免費模組。每個模組都要分開下載、分開安裝，說明、下載連結和截圖請見各自的頁面：

- [音樂面板](docs/music-player.md)
- [儀表](docs/meters.md)

每個模組的檔名都是 `version.dll`，所以遊戲資料夾裡一次只能放一個。本專案由玩家自行製作，與網易沒有任何關係。

### 使用前必讀

- **遊戲不允許使用模組。**《巔峰極速》有反作弊機制，使用模組可能導致封號，請自行斟酌。
- **每個新版本都請先用分身帳號測試。**封號不一定會立刻發生，現在沒事，不代表以後也沒事。
- **風險自負。**遊戲、電腦或帳號如果出了任何問題，作者概不負責（詳見 MIT 授權條款）。
- **遊戲更新後可能失效。**遇到這種情況請先移除，等待新版本。
- 模組不會試圖躲避反作弊。如果遊戲封鎖了它，我們不會想辦法繞過。
- **每個模組對遊戲的影響程度不同，風險也不同。**使用前請先閱讀該模組的說明頁。

### 自行編譯

需要安裝含 C++ 的 Visual Studio 2022 或更新版本。執行 `build\build.ps1` 會產生三個 `version.dll`：`out\all`（所有模組）、`out\music`（只有音樂面板）、`out\hud`（只有儀表）。`tools\run-host-test.ps1` 不需要開啟遊戲就能執行完整測試。

### 授權

採用 MIT 授權，詳見 [LICENSE](LICENSE)。使用的第三方函式庫及其授權請見 [THIRD_PARTY.md](THIRD_PARTY.md)。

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
