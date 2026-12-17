# padavan-tw 工作說明

- 一律使用**繁體中文（台灣用語）**：對話、程式註解、commit 訊息、文件
- 專案：台灣版 Padavan 韌體，基於 TurBoTse/padavan。`main` 是 Linux 5.10.276（Newifi D3、小米 CR660x，2026-12-17 起）；兩台的 4.4 版與其他 4.4 機型在 `legacy/4.4`（只收 bug 修正與黑潮 DNS 更新）
- 原則：**穩定優先**；上游檔案盡量不改，台灣版差異集中在 `trunk/configs/tw/` 與新增檔案
- 分支（2026-12-09 起）：5.10 的工作直接在 `main` 上做，開工前先 `git pull`；4.4 的修正在 `legacy/4.4`。推送會觸發 GitHub Actions 編譯（只有改到韌體相關路徑才編），同分支新的推送會取消正在跑的編譯
- 發布標籤：`main` 用 `vYYYY.MM.DD`（firmware-510.yml 發布，NEWIFI3 與 CR660x 各標準版、超頻版）；`legacy/4.4` 用 `v4.4-YYYY.MM.DD`（build.yml 發布）。「最新版」一律是 main 的 v 標籤，4.4 發布後要確認沒有被標成最新版
- **總入口：`docs/HANDOFF-LOCAL.md`**（專案現況、環境、技術重點、所有待辦；2026-11-17 起全部由本機工作階段負責）
- 總表：`docs/ROADMAP.md`
- **後台介面（www）的工作**：先讀 `docs/HANDOFF-UI.md`（分工、開發流程、UX 設計、資料介面約定）
