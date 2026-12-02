---
name: chinese-wording
description: The terms and the style the Traditional Chinese docs use, and the phrasings the owner found unnatural (2026-12-03)
type: decision
---

The owner reads the Chinese and notices machine-written or translated Chinese at once. On 2026-12-03 the pages, install texts and release
notes were rewritten a second time because the first rewrite still read like English.

**Why:** the first version kept English sentence shapes and one wrong word: 「外掛」 (a cheat program in Chinese gaming) for "add-on".

**How to apply:**
- Write Taiwan-style written Chinese from the idea, never from the English sentence. Full, plain sentences, 「請」 for instructions.
- Terms, the same everywhere: 模組 (mod), 外觀 (skin), 時速表, 轉速表, 增壓錶 (boost gauge), G 值錶 (G meter), 胎溫 (tyre temperature),
  斷油轉速 (rev limit), 分身帳號 (spare account), 反作弊, 掛鉤 (hook), 頒獎台, 讀取畫面, 「顯示／隱藏」 in key tables.
- Words that must match the panel's UI exactly (`src/music/panel/strings.h`): 我的檔案, 其他程式, 加入檔案, 加入資料夾, 隨機播放,
  遊戲不在前景時暫停音樂, 每首歌音量一樣, 精簡面板.
- Never: 「外掛」 for this mod; 「就到此為止」 ("that is the end of it": write 「我們不會想辦法繞過」); 「貼近遊戲」 ("closer to the game");
  「這是看，不是攔截」; 「能說的／不能說的」 (write 「能保證的／無法保證的」); 「實話」 in headings.
- The panel's own Chinese strings (`strings.h`) are still marked DRAFT and were not part of this rewrite; changing them needs a music release.
