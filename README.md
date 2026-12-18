<p align="center">
  <img alt="Project Key：整句「我們把舊的程式重構成模組」，可能選錯的「程式」以底線標出，下方為候選列" src=".github/assets/hero.png" width="780">
</p>

<p align="center">
  <strong>整句輸入、依上下文選字的注音與拼音輸入法。</strong><br>
  整句輸入後一併選字，並標示可能選錯之處。
  macOS、Windows、Linux（Fcitx5）與 iOS 共用同一套組字引擎。
</p>

<p align="center">
  <img alt="macOS 13+" src="https://img.shields.io/badge/MACOS-13%2B-000000?style=for-the-badge&logo=apple&logoColor=white">
  <img alt="Windows 11" src="https://img.shields.io/badge/WINDOWS-11-0078D4?style=for-the-badge">
  <img alt="Linux Fcitx5" src="https://img.shields.io/badge/LINUX-FCITX5-FCC624?style=for-the-badge&logo=linux&logoColor=black">
  <img alt="iOS 17+" src="https://img.shields.io/badge/IOS-17%2B-000000?style=for-the-badge&logo=apple&logoColor=white">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white">
  <a href="https://github.com/KoukeNeko/Project-Key/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/KoukeNeko/Project-Key?style=for-the-badge&label=RELEASE&color=2196F3"></a>
  <a href="https://github.com/KoukeNeko/Project-Key/releases"><img alt="Downloads" src="https://img.shields.io/endpoint?url=https%3A%2F%2Fkoukeneko.github.io%2FProject-Key%2Fdownloads.json&style=for-the-badge"></a>
  <a href="https://github.com/KoukeNeko/Project-Key/actions/workflows/ci.yml"><img alt="CI" src="https://img.shields.io/github/actions/workflow/status/KoukeNeko/Project-Key/ci.yml?branch=main&style=for-the-badge&label=CI"></a>
</p>

<p align="center">
  <a href="#安裝"><strong>安裝</strong></a>
  · <a href="#主要功能">主要功能</a>
  · <a href="#選字正確率">選字正確率</a>
  · <a href="#常用按鍵">常用按鍵</a>
  · <a href="#更新與移除">更新與移除</a>
  · <a href="#從原始碼建置">從原始碼建置</a>
  · <a href="https://github.com/KoukeNeko/Project-Key/wiki"><strong>Wiki 文件</strong></a>
</p>

## 安裝

**macOS 13 以上，Apple 晶片**

```sh
brew install --cask koukeneko/tap/project-key
```

**Windows 11，x64 或 ARM64**

執行[最新發行版](https://github.com/KoukeNeko/Project-Key/releases/latest)的 `ProjectKey-<版本>-windows-x64-setup.exe`（ARM64 電腦用 `arm64` 版），或以 Scoop 安裝：

```sh
scoop bucket add koukeneko https://github.com/KoukeNeko/scoop-bucket
scoop install koukeneko/project-key
```

**Linux（Fcitx5）：Debian、Ubuntu、Fedora、Arch 及其衍生版**

```sh
curl -fsSL https://github.com/KoukeNeko/Project-Key/releases/latest/download/install.sh | sh
```

以一般使用者執行，不加 `sudo`；需要管理員權限時，以 `sudo`（終端機）或 `pkexec`（無終端機）要求密碼。GNOME 須重新登入後生效。

| 發行版 | 安裝方式 | 已測試的桌面 |
|---|---|---|
| Ubuntu 24.04、Kubuntu 24.04 | 套件庫 | GNOME、KDE Plasma（X11 與 Wayland） |
| Ubuntu 22.04、Kubuntu 22.04 | 套件庫* | GNOME 42、KDE Plasma 5.24（X11 與 Wayland） |
| Debian 13 | 套件庫 | GNOME（Wayland） |
| Pop!_OS 24.04 | 套件庫 | COSMIC |
| Fedora 43 | 套件庫 | — |
| Arch 及其衍生版、其他 Debian／Ubuntu／Fedora 版本 | 自原始碼建置（數分鐘） | — |

\* 0.12.2 起；更早的版本須自原始碼建置。sway、Hyprland、niri 等其他 Wayland 合成器與 X11 視窗管理員亦可使用，尚未逐一測試。

**iOS 17 以上：** 從原始碼建置，見 [platforms/ios](platforms/ios/README.md)。

安裝後開啟歡迎視窗，按「加入」即可加入系統輸入法並自動下載最新的選字模型（Linux 安裝指令與 Windows 安裝程式已自動加入）。

<details>
<summary><strong>其他安裝方式</strong></summary>

- **[最新發行版](https://github.com/KoukeNeko/Project-Key/releases/latest)的檔案：** macOS 的 `.pkg`、Windows 的 `setup.exe`、Arch 的 `.pkg.tar.zst`
- **Linux 的手動 apt／dnf 套件庫與 Homebrew：** 見 [Linux 桌面整合與進階安裝](https://github.com/KoukeNeko/Project-Key/wiki/Linux-Desktop-Guide)
- **從原始碼建置：** 見[從原始碼建置](#從原始碼建置)與各平台 README

</details>

## 主要功能

- **整句組字與上下文選字**：依前文詞語、字元三元組與字元級 GPT-2 整句模型排序，於整句預覽標出可疑字並以 `Tab` 跳轉。
- **多種輸入方式與鍵盤配置**：支援 5 種注音排列（大千、倚天、許氏、倚天 26 鍵、IBM）與 19 種拼音／雙拼方案；各鍵依系統鍵帽判讀，相容 QWERTZ、AZERTY 等非美式鍵盤。
- **彈性輸入輔助**：省略聲調、注音順序容錯、簡拼、近似音、聯想詞、中英互轉（含正式大小寫如 `ChatGPT`、`iPhone`）、數字鍵盤直接輸入數字／選字，以及日期時間巨集。
- **符號、表情、全形與簡體中文**：內建符號表（`` ` ``）、分類表情符號（`~`）、`Shift+Space` 全半形切換、各 App 獨立狀態記憶，以及可另選專用鍵盤排列的繁簡切換。
- **日文輸入（Beta）**：以羅馬字、注音或 JIS かな鍵入假名，依日文詞庫與詞組模型變換成漢字；選字會學習，也可加入日文自訂詞。`F6`–`F10` 將整段轉為平假名、片假名、半形片假名、全形英數或半形英數。
  - 專名使用 [JMnedict](https://www.edrdg.org/enamdict/enamdict_doc.html) © EDRDG 的離線索引，依 [CC BY-SA 4.0](https://www.edrdg.org/edrdg/licence.html) 授權。輸入 `みなみくりはしえき` 可整段選取「南栗橋駅」。
  - 桌面版預設即時變換。開啟「日文傳統變換」後先顯示假名，按空白鍵再選字。
  - 候選開啟時，用左右鍵移動文節，Shift 加左右鍵縮短或延長讀音範圍。空白鍵或下鍵選下一項，Shift 加空白鍵或上鍵選上一項。
  - 例如輸入 `kuri` 後按空白鍵，用 Shift 加左鍵縮到「く」，選「苦」。再按空白鍵選「離」，按 Enter 送出「苦離」。輸入 `hashi` 後按空白鍵，可直接選「端」。
  - 輸入至少兩個假名後，按 Shift + Tab 預覽詞庫補全，再按可切換，Enter 送出，Esc 還原。Tab 保留原本的跨語言轉換功能。
  - Shift + Tab 也可預覽訂正、日期或地址。輸入 `きょう` 可查看和曆，羅馬字模式輸入 `100-0001` 可查看東京都千代田区千代田。郵遞區號只提供地區，門牌和同區例外請另行核對。
  - 剛送出日文時，可按 Shift + Backspace 重新選字。僅限能讀取游標前文字的應用程式，且前文必須與上一次送出的文字相符。日文隱私模式會停用選字學習、打字統計及再變換。
- **自訂詞、個人化學習與隱私保護**：支援自訂詞（`+` 或 `Shift+←/→`）、排除詞（按兩次 `Delete`）、即時還原（`Backspace`）、永久選字記憶（`Alt+Backspace` 忘記單筆），並於密碼管理器與安全輸入下自動暫停學習。
- **日文假名輸入（Beta）**：開啟「日文輸入」後，`Shift` 與 `Caps Lock` 也可切換到「日」，以羅馬字或注音輸入假名，再以日文詞彙轉換為漢字。
- **打字統計（預設關閉）**：開啟後，可在設定查看鍵盤熱力圖、各鍵累計、依主鍵區實體位置估算的左右手與手指負荷，以及最近 7 個使用日的擊鍵數、送出字數和退格率。鍵盤外形可選 ANSI、ISO、JIS，鍵帽可選美式 QWERTY、德文 QWERTZ、法文 AZERTY、日文 JIS 或隱藏字母與符號。這兩項設定只影響統計顯示，切換時各鍵次數保留在原來的實體位置。統計只涵蓋輸入法收到的支援鍵位，略過修飾鍵、標記為自動重複的擊鍵及已辨識的敏感欄位。多把鍵盤合併計算，單鍵提醒預設為 5,000 萬次，可調整或關閉，無法據此判斷實際軸體壽命。統計只在本機使用者資料夾的 `typing-stats.txt` 保存彙總數字，不記錄輸入內容或按鍵順序，可隨時清除。
- **本機語音輸入（選用）**：可於設定下載台灣黑熊 BlackBear-ASR（預設，聽得懂臺灣國語）或 Qwen3-ASR 0.6B 模型並隨時切換，於本機 CPU 進行按住或免持語音辨識，錄音不離開電腦。

詳細說明見 Wiki：[輸入方式與組字規則](https://github.com/KoukeNeko/Project-Key/wiki/Input-Methods)、[設定、隱私與本機資料](https://github.com/KoukeNeko/Project-Key/wiki/Settings-and-Privacy)。

## 選字正確率

第三批盲測集共 **5,700 句**（19 個分類各 300 句：4 個真實語料類與 15 個生成語料類），皆以 macOS 實裝版輸入法（macOS 27.3，Apple M1 Pro）逐鍵輸入整句、中途不選字，計算整句完全正確的比例。測試集與評測工具見 [tests/fair](tests/fair/README.md) 與 [tools/fair-eval](tools/fair-eval/README.md)；互動圖表與各分類排名見 [盲測頁面](https://koukeneko.github.io/Project-Key/benchmark.html)，完整報告與原始輸出見 [第三批評測報告](https://github.com/KoukeNeko/Project-Key/blob/fair-eval-2026-12/reports/fair-2026-12/mac-c/README.md)。

| 輸入法 | 全部（19 類） | 真實 4 類 | 生成 15 類 | 帶前文 | 記憶體（footprint） |
|---|---:|---:|---:|---:|---:|
| **Project Key 0.19.3**（加測） | **88.4%** | **86.6%** | **88.9%** | **90.3%** | **28.1 MB** |
| **Project Key 0.17.4**（主批次基準） | **88.1%** | **86.2%** | **88.5%** | **90.0%** | 71.9 MB |
| 善解輸入法 1.2.2（預設設定） | 85.4% | 83.8% | 85.8% | 87.1% | 243.3 MB |
| 靈犀注音（0c）0.2.19 | 84.1% | 84.6% | 84.0% | 84.1% | 280.9 MB |
| macOS 內建注音（macOS 27.3） | 74.9% | 72.4% | 75.6% | 74.8% | 22.4 MB |
| Taipo 0.1.0-beta | 71.3% | 69.9% | 71.6% | 71.3% | 129.5 MB |
| 狗哥智慧輸入法 1.7.0 | 70.8% | 70.8% | 70.8% | 70.8% | 47.6 MB |
| 千秋 1.2.10 | 68.8% | 66.2% | 69.5% | 68.8% | 40.5 MB |
| 知音 0.1.9* | 54.2% | 53.8% | 54.2% | 54.4% | 2,081.9 MB |
| 唯音 5.1.5 | 54.0% | 53.8% | 54.0% | 54.0% | 58.4 MB |
| 小麥注音 3.1.1 | 52.2% | 56.2% | 51.1% | 52.2% | 13.7 MB |
| 如喜 0.9.9.12.6 | 51.9% | 56.2% | 50.8% | 51.9% | 150.6 MB |

- **測試條件**：除善解輸入法因沙盒容器受系統保護、以 1.2.2 既有預設設定跑單一組外，其餘各套均於執行前隔離為全新狀態並關閉學習；「帶前文」為游標前放入原文前文（最多 64 字）。
- **Project Key 0.19.3 加測**：搭配 `models-2026-12-18` 於主批次完成後同集補測；含全套日文詞庫與日文神經語言模型的最新 `main`（`072c1a4`）同集結果相同（88.4%／帶前文 90.3%），主要條件峰值為 footprint 28.2 MB、RSS 82.5 MB（0.19.3 為 28.1 MB／RSS 87.5 MB）。
- **記憶體**：皆為主要條件三組測試集中的 macOS 峰值 footprint；多行程系統為各常駐行程峰值加總（0c：`32.3 + 46.8 + 201.8 MB`；Taipo：`41.7 + 87.8 MB`；知音：`27.3 + 2,054.6 MB`）。
- \* 知音 v0.1.9 前端組字上限為 40 個注音符號，16 字以上整句皆截斷（4–8 字短句正確率為 78.8%）。

## 常用按鍵

| 狀態 | 按鍵 | 動作 |
|---|---|---|
| ㄅ半模式（桌面版「打字」開啟） | 聲調鍵或一聲 `Space` | 注音逐字選字，空白鍵翻頁，數字鍵或 Enter 選字後立即送出 |
| 拼音與雙拼（桌面版「打字」設定） | 拼音數字鍵選字 | 預設關閉。開啟後，候選列顯示時用數字列選字、空白鍵逐詞確認，數字列暫時無法標聲調 |
| | 拼音組字音節上限 | 預設不限。超過上限時自動送出前面的完整詞，保留後面的音節供修改 |
| 組字中 | `Space` | 注音：結束一聲音節，無未完成注音時開啟候選；拼音預設送出整句 |
| | `↓` | 開啟候選 |
| | 句尾 `→` | 開啟候選並移到第 2 個 |
| | `Tab` / `Enter` | 依整句預覽送出整句（或轉換中英文）／送出組字 |
| | `Shift+←`、`Shift+→` | 選取音節，按 `Enter` 加入自訂詞 |
| | `` ` ``、`~` | 開啟符號表、表情符號表 |
| | `F6`–`F10` | 日文：整段轉為平假名、片假名、半形片假名、全形英數、半形英數 |
| | 數字鍵盤 `0–9`、`+ - * / .` | 直接輸入數字與運算符號；開啟「數字鍵盤選字」且候選列顯示中以 `1–9` 選字 |
| 選字中 | `1–9` | 選取該列的字（每列 6–9 欄，預設 6） |
| | `Tab` | 移至下一個可疑處 |
| | `+` | 將反白的候選加入自訂詞 |
| | `Delete` 或 `Shift+Backspace` | 排除反白的候選（按兩次） |
| | `Alt+Backspace` | 忘記反白候選的學習紀錄 |
| | `Backspace` | 加入或排除後立即按下時撤銷；其餘情況關閉候選 |
| 送出後 | `Shift+1–9` | 開啟聯想詞時，送出常接在後面的詞 |
| 任何時候 | 單按 `Shift` | 在「快捷鍵」啟用後，可切換已開啟的語言。關閉英文仍可切換中文與日文 |
| | `Caps Lock` | 在「快捷鍵」啟用後切換英文。未啟用單按 Shift 時，依序切換已啟用的語言 |
| | `Shift+Space` | 切換全形與半形 |
| | 右 `Alt`（macOS 右 `⌥`） | 按住錄音、放開辨識；連按兩下免持錄音（須開啟語音輸入並下載模型） |

完整按鍵表（含 iOS、滑鼠與朗讀程式操作）見 Wiki：[完整按鍵表](https://github.com/KoukeNeko/Project-Key/wiki/Keybindings)。

## 回報問題

在桌面版開啟「設定 → 關於 → 自我診斷」，確認內容後按「複製診斷資訊」，可連同重現步驟貼到 [GitHub Issues](https://github.com/KoukeNeko/Project-Key/issues/new)。報告在本機產生，包含版本、執行環境、輸入設定與語音模型安裝狀態，不含輸入內容、自訂選字鍵文字、詞庫、學習紀錄或檔案路徑。無法判讀的選項顯示為 `unknown`。

## 更新與移除

| | 更新 | 移除 |
|---|---|---|
| macOS | `brew upgrade --cask project-key` | `brew uninstall --cask project-key` |
| Windows | 執行新版安裝程式，或 `scoop update project-key` | 「設定 > 應用程式」移除 Project Key，或 `scoop uninstall project-key` |
| Linux | 再執行一次安裝指令（或 `apt`／`dnf upgrade`） | `curl -fsSL https://raw.githubusercontent.com/KoukeNeko/Project-Key/main/platforms/linux/uninstall.sh \| sh` |

有新版本時輸入法選單會提示更新；選字模型可於設定的「關於 > 選字模型」直接更新。自訂詞、排除詞、選字紀錄與設定於更新與移除後皆保留。

## 相容性與從原始碼建置

| 平台 | 系統需求 | 建置指令 | 需要工具 |
|---|---|---|---|
| **macOS** | macOS 13+（Apple 晶片） | `platforms/macos/build.sh`，再 `platforms/macos/install.sh` | Xcode / Command Line Tools、CMake |
| **Windows** | Windows 11（x64 / ARM64） | `platforms\windows\build.ps1`，再 `platforms\windows\install.ps1` | Visual Studio 2026、.NET 10 SDK、uv |
| **Linux** | Fcitx5（見上方表格） | `platforms/linux/build.sh`，再 `sudo cmake --install platforms/linux/build` | CMake、Ninja、Fcitx5／Qt／GTK 開發檔 |
| **iOS** | iOS 17+（大千與拼音） | `platforms/ios/build.sh` | Xcode、XcodeGen |

建置腳本會下載 [MCBOPOMOFO_COMMIT](MCBOPOMOFO_COMMIT) 指定的 McBopomofo、產生詞庫並執行引擎測試。下載發行版同款模型可執行 `tools/bigram-trainer/fetch-models.sh`。

## 專案結構與 Wiki

```text
core/engine/        組字、選字與按鍵邏輯（C++20，各平台共用）；測試在 Tests/
platforms/macos/    InputMethodKit 輸入法與設定 App
platforms/windows/  TSF 文字服務（ProjectKey.dll）與引擎伺服器（ProjectKeyServer.exe）
platforms/linux/    Fcitx5 附加元件、候選視窗、Qt/GTK 設定視窗與 GNOME Shell 擴充功能
platforms/ios/      iOS 鍵盤擴充
tools/              上下文模型訓練、選字評測與圖示產生
tests/corpus/       評測語料
distribution/       發行說明
```

更多技術細節請見 **[Project Key Wiki](https://github.com/KoukeNeko/Project-Key/wiki)**：
- [輸入方式與組字規則](https://github.com/KoukeNeko/Project-Key/wiki/Input-Methods)
- [完整按鍵表](https://github.com/KoukeNeko/Project-Key/wiki/Keybindings)
- [設定、隱私與本機資料](https://github.com/KoukeNeko/Project-Key/wiki/Settings-and-Privacy)
- [架構與上下文模型](https://github.com/KoukeNeko/Project-Key/wiki/Architecture-and-Models)
- [Linux 桌面整合與進階安裝](https://github.com/KoukeNeko/Project-Key/wiki/Linux-Desktop-Guide)
- [macOS 與 Windows 平台細節](https://github.com/KoukeNeko/Project-Key/wiki/Windows-and-macOS-Notes)

---

## 授權

Project Key 以 [MIT](LICENSE) 授權發布。詞庫與選字引擎源自 [McBopomofo](https://github.com/openvanilla/McBopomofo)（MIT）。發行版所附上下文模型以 CC BY-SA 4.0 授權，補充詞彙後的詞庫以 LGPL-2.1-or-later 授權；詳見 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

### 商標

macOS、iOS 為 Apple Inc. 的商標，Windows 為 Microsoft Corporation 的商標，Linux 為 Linus Torvalds 的註冊商標。Project Key 與上述公司無任何關聯，名稱僅用於說明支援的系統。
