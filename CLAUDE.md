# padavan-tw 工作說明

- 一律使用**繁體中文（台灣用語）**：對話、程式註解、commit 訊息、文件
- 專案：台灣版 Padavan 韌體（Newifi D3、小米 CR6608、小米 Mini），基於 TurBoTse/padavan，核心 4.4.198
- 原則：**穩定優先**；上游檔案盡量不改，台灣版差異集中在 `trunk/configs/tw/` 與新增檔案
- **`legacy/4.4`：4.4 舊分支（2026-12-09 起）**。所有 4.4 機型（Newifi3 4.4 版、CR660x 與社群機型）在這裡維護，**只收 bug 修正與黑潮 DNS 更新，不加新功能**；新功能與 5.10 在 main（5.10 支援 Newifi D3 與小米 CR660x，2026-12-17 起）。從 `claude/zealous-feynman-bhwrbf`（v2026.12.05.2 之後）分出
- 4.4 的工作直接在 `legacy/4.4` 上做（原本的開發分支 `claude/zealous-feynman-bhwrbf` 在 main 改成 5.10 後刪除），開工前先 `git pull`；推送會觸發 GitHub Actions 編譯，同分支新的推送會取消正在跑的編譯
- 4.4 的發布標籤用 `v4.4-YYYY.MM.DD`（打在這條分支的提交上，由這裡的 build.yml 發布）；`vYYYY.MM.DD` 留給 main 的 5.10 版
- **總入口：`docs/HANDOFF-LOCAL.md`**（專案現況、環境、技術重點、所有待辦；2026-11-17 起全部由本機工作階段負責）
- 總表：`docs/ROADMAP.md`
- **後台介面（www）的工作**：先讀 `docs/HANDOFF-UI.md`（分工、開發流程、UX 設計、資料介面約定）
