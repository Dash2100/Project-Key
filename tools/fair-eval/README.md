# fair-eval：三套注音輸入法的盲測工具

本資料夾收錄盲測所用的工具，用於在受測系統均未接觸過的測試集上，比較 Project Key、善解與 0c 的選字正確率。協定見 [PROTOCOL.md](PROTOCOL.md)；macOS 各輸入法的實測輸出、版本與記憶體紀錄見 [`fair-eval-2026-12` 分支的 reports/fair-2026-12](https://github.com/KoukeNeko/Project-Key/tree/fair-eval-2026-12/reports/fair-2026-12)。測試集位於 [tests/fair/](../../tests/fair/)，**不得用於任何訓練或調校**。

## 檔案

| 檔案 | 用途 |
|---|---|
| `collect/` | 測試文字的來源：抓取政府新聞稿的腳本（`scrape.py` 產生上一層的 `news.jsonl`，快取存於 `raw/`；遵守 robots.txt，同一主機每次請求間隔至少 1.1 秒）、各機關的授權紀錄（`news-sources.md`）與口語文字的撰寫指示（`chat-brief.md`）；第三批另有開放資料介面的蒐集腳本（`opendata.py`）、生成類的撰寫指示與紀錄（`gen-brief.md`）及合併腳本（`written.py`） |
| `make_testset.py` | 切分、篩選、去污染與抽樣，產生不含讀音的列 |
| `moe.py` | 讀取教育部辭典的字頭與讀音 |
| `ANNOTATION.md` | 讀音標註規範（校對者與判定者依此作業） |
| `readings.py` | 讀音：`propose` 產生自動提議，`agree` 比較兩位校對者，`apply` 寫出兩份測試集與 `MANIFEST` |
| `run.py` | 對凍結的測試集執行一套系統，輸出每列送出的文字 |
| `score.py` | 計算正確率、CER、信賴區間與成對檢定；輸出盲評用的錯誤清單 |
| `adapters/projectkey/build.ps1` | 以 MSVC 建置 Project Key 的評測介面程式 |
| `adapters/shanjie/` | 善解的逐鍵驅動程式（Rust，呼叫善解自身的 `cli::replay`）；第二個參數選聊天或書面設定 |
| `mac/` | macOS 安裝版的驅動程式：`imedrive.swift` 與建出兩個 App 的 `build.sh`，見下方「macOS 安裝版」 |
| `adapters/zeroc/` | 0c 的驅動程式（Go，以 `-overlay` 編入 0c 模組，授權為 AGPL-3.0-only），不收錄於 main；見 [`fair-eval-2026-12` 分支](https://github.com/KoukeNeko/Project-Key/tree/fair-eval-2026-12/tools/fair-eval/adapters/zeroc) |

## 重現步驟（Windows）

環境需求：Python 3.11 以上（`uv`）、Visual Studio 2022 以上的 MSVC、Rust、Go，以及執行過 `platforms/windows/build.ps1` 的 McBopomofo 物件檔。

```powershell
# 1. 取得各系統
git worktree add --detach <pk> f154da3                   # Project Key
git clone https://github.com/Nanako0129/shanjie <sj>; git -C <sj> checkout b180ac9
#    善解的模型依 <sj>\data\*.sha256 自其發行版下載到 <sj>\data\lm
git clone https://github.com/0c-biggo/0c-ime <zc>; git -C <zc> checkout v0.2.17
#    0c 的發行包 0c-ime-0.2.17（assets\data、models\select），以及裝有 numpy、onnxruntime 的 Python
#    Project Key 的模型：models-2026-12-08 發行版的 data.txt、bigram.bin、chars.bin、sentence.bin

# 2. 建置驅動程式
adapters\projectkey\build.ps1 -Checkout <pk> -Out <bin>
adapters\shanjie\build.ps1    -Checkout <sj> -Out <bin>
adapters\zeroc\build.ps1      -Source <zc>   -Out <bin>

# 3. 執行（每套系統、每種條件一次；--context 為有上下文的次要條件）
python -I run.py projectkey ..\..\tests\fair\fresh-2026-12.tsv out\projectkey.tsv --bin <bin>\projectkey.exe --models <models>
python -I run.py shanjie    ..\..\tests\fair\fresh-2026-12.tsv out\shanjie.tsv    --bin <bin>\sj-commit.exe
python -I run.py zeroc      ..\..\tests\fair\fresh-2026-12.tsv out\zeroc.tsv      --bin <bin>\zc-eval.exe `
  --release <0c-ime-0.2.17> --python <python> --worker <zc>\platforms\neural\runtime\sequence_runtime.py

#    善解依 App 切換聊天／書面設定；run.py shanjie 預設 --profile register，口語列用聊天設定、新聞列用書面設定
#    （--profile chat 為每列都用聊天設定）。這需要依步驟 2 重新建置的 sj-commit：舊版會忽略設定參數，一律用聊天設定
#    次要條件：同樣三行，加 --context 輸出到 out-context\；或改用 fresh-2026-12-typed.tsv 輸出到 out-typed\

# 4. 計分（每個輸出資料夾各一次；--sheet 產生盲評用的錯誤清單）
python -I score.py ..\..\tests\fair\fresh-2026-12.tsv out --variants <sj>\eval\variants.tsv --sheet out\sheet.jsonl
```

## macOS 安裝版

`mac/imedrive.swift` 將每一列的按鍵送入已安裝的輸入法，並記錄該輸入法送出的文字。`mac/build.sh` 由同一次編譯產生兩個 App，兩者僅 bundle ID 與名稱不同：

| App | bundle ID | `run.py` 參數 | 輸入的列 |
|---|---|---|---|
| `imedrive.app` | `org.projectkey.fair-eval.imedrive` | `--bin` | 新聞（未指定 `--chat-bin` 時為全部） |
| `imedrive-chat.app` | `org.projectkey.fair-eval.imedrive.chat` | `--chat-bin` | 口語 |

`--list` 列出已啟用的輸入來源；`run.py` 的 `--source` 採用其中的 id。

```sh
mac/build.sh
mac/imedrive.app/Contents/MacOS/imedrive --list
python3 -I run.py mac ../../tests/fair/fresh-2026-12.tsv out-context/<系統>.tsv \
  --bin mac/imedrive.app --chat-bin mac/imedrive-chat.app --source <輸入來源 id> --context
```

- **以 App 形式封裝的理由**：輸入法可取得目前輸入對象 App 的 bundle ID。以 `swiftc -o imedrive` 編譯出的單一執行檔不具 bundle ID；善解對不具 bundle ID 的 client 會暫停學習，且不讀取游標前的文字，`--context` 因而對其無效（善解 `docs/spec/learning.md` §2.2、§3.1）。
- **口語列使用另一個 App 的理由**：部分輸入法依 App 切換設定。善解預設於聊天 App 採聊天設定、於其他 App 採書面設定，使用者亦可在輸入選單中逐一指定（善解 `docs/spec/macos-shell.md` §5）。口語列由 `imedrive-chat.app` 輸入、新聞列由 `imedrive.app` 輸入，兩者即可分別對應使用者在聊天 App 與一般寫作 App 中的設定。

善解的設定：將 `imedrive-chat.app` 指定為聊天設定（等同於在輸入選單勾選「這個 App 用聊天設定」）；`imedrive.app` 無須設定，預設即為書面設定。善解僅於啟動時讀取此設定，因此須先結束善解再寫入，並於**重新開機**後才開始執行：

```sh
P=~/Library/Containers/com.nyanako.inputmethod.shanjie/Data/Library/Preferences/com.nyanako.inputmethod.shanjie.plist
pkill -U "$(id -u)" -f '/Input Methods/善解輸入法\.app/Contents/MacOS/shanjie( |$)'
defaults write "$P" appProfiles -dict org.projectkey.fair-eval.imedrive.chat chat
sleep 2; killall cfprefsd; sleep 1
defaults read "$P" appProfiles
sync; sudo shutdown -r now
```

`defaults read` 應輸出 `"org.projectkey.fair-eval.imedrive.chat" = chat;`。結束善解之後不得直接開始執行：善解由系統重新啟動後的十餘秒內，按下 Return 可能尚未送出組字，最初數列的輸出因而為空或不完整，其後一列則會夾帶先前累積的文字，而 `run.py` 無法偵測此情形。重新開機後由系統依正常程序啟動善解，即無此問題。

`-dict` 會取代全部的個別 App 設定；若已在選單中為其他 App 指定過設定，請改用 `-dict-add`。

測試集的建置（步驟 0，已完成，記錄於此以供查核）：

```powershell
uv run --no-project --with pyahocorasick --with openpyxl python -I make_testset.py --news news.jsonl --chat chat-written.txt `
  --corpora <Project Key 訓練語料> --moe <重編國語辭典修訂本.xlsx> <國語辭典簡編本.xlsx> --out rows.tsv
python -I -X utf8 readings.py propose rows.tsv --proposal proposal.jsonl --moe <修訂本.xlsx> <簡編本.xlsx>
#    兩位校對者依 ANNOTATION.md 各自寫出更正檔（v1\*.jsonl、v2\*.jsonl）
python -I -X utf8 readings.py agree rows.tsv --proposal proposal.jsonl --v1 v1\*.jsonl --v2 v2\*.jsonl --disagreements disagreements.jsonl --moe ...
#    判定者對 disagreements.jsonl 逐一擇定讀音（adjudication.jsonl）
python -I -X utf8 readings.py apply rows.tsv --proposal proposal.jsonl --v1 ... --v2 ... --adjudication adjudication.jsonl `
  --out ..\..\tests\fair\fresh-2026-12.tsv --typed ..\..\tests\fair\fresh-2026-12-typed.tsv --moe ...
```

## 第三批（十九個分類）

分類、來源與規則見 [PROTOCOL.md](PROTOCOL.md) 第 7 節。生成類先行建置並凍結；真實類僅收錄 2026 年 12 月 14 日以後發布的文字。

```sh
# 生成類：三個模型各依 collect/gen-brief.md 寫出 <gen>/<model>/<register>.txt，合併成 <gen>/<register>.jsonl
python3 -I collect/written.py <gen>

# 真實類（uv run --no-project --with requests --with beautifulsoup4 python -I ...）
collect/scrape.py --dates=2026-12-14,2026-12-15 --out=<dir>           # news
collect/opendata.py health --since=2026-12-14 --out=<dir>
collect/opendata.py speech --since=2026-12-14 --out=<dir>
collect/opendata.py travel --out=<dir>                                # <dir>/travel-baseline.json 為 12 月 13 日存下的清單
collect/opendata.py wiki   --since=2026-12-14 --until=<日期> --out=<dir>   # --until 之後至少三日再執行

# 建置：每個分類一組 --input <分類> <formal|chat> <檔案> 300；--corpora 可列多個資料夾
uv run --no-project --with pyahocorasick --with openpyxl python -I make_testset.py \
  --input legal formal <gen>/legal.jsonl 300 ... --input chat chat <gen>/chat.jsonl 300 ... \
  --exclude ../../tests/fair/fresh-2026-12.tsv ../../tests/fair/fresh-2026-12-b.tsv --prefix c \
  --corpora <訓練語料> ... --moe <修訂本.xlsx> <簡編本.xlsx> --out rows.tsv
# 讀音：readings.py propose、agree、apply，同上方「測試集的建置」
```

macOS 上的正式執行（`PROTOCOL.md` 7.4）以 `mac/run-ime.sh` 進行。該腳本以輸入來源 id 與 App 路徑指定受測對象，適用於任何已安裝且已啟用的輸入法，不限於本文件列出的系統。

```sh
mac/build.sh
mac/imedrive.app/Contents/MacOS/imedrive --list          # 列出已啟用的輸入來源 id
mac/run-ime.sh <名稱> <輸入來源 id> <輸入法的 .app> ../../tests/fair/fresh-2026-12-c-written.tsv
python3 -I score.py ../../tests/fair/fresh-2026-12-c-written.tsv       out/primary   # 另列各類平均（全部／真實／生成）與依句長的結果
python3 -I score.py ../../tests/fair/fresh-2026-12-c-written.tsv       out/context
python3 -I score.py ../../tests/fair/fresh-2026-12-c-written-typed.tsv out/typed
```

- **條件**：未指定時依序執行 `primary`、`context`、`typed` 三種條件，結果寫入 `out/<條件>/<名稱>.tsv`。僅執行部分條件時，將條件名稱列於指令末尾。已完成的條件不重複執行；中斷的條件以相同指令重新執行時，自中斷處接續。
- **紀錄**：每次執行另行記錄輸入法的版本與檔案 SHA-256（`out/bundles/`）及每秒的記憶體用量（`out/memory/`）；各程序的峰值彙整於 `out/memory.tsv`。
- **暖機檢查**：輸入測試集之前，先輸入兩列不屬於任何測試集的句子。輸出不含中文時（例如授權過期或缺少系統權限），腳本以結束碼 20 中止，不輸入測試集。
- **依 App 切換設定的輸入法**：加上 `--app chat` 或 `--app formal`，整份測試集即由該 App 輸入。善解的兩種設定各執行一次，並視為兩套系統分別報告（設定方式見上方「macOS 安裝版」）：

  ```sh
  mac/run-ime.sh bopomola-chat   com.nyanako.inputmethod.shanjie.shanjie.zhuyin "$HOME/Library/Input Methods/善解輸入法.app" <測試集> --app chat
  mac/run-ime.sh bopomola-formal com.nyanako.inputmethod.shanjie.shanjie.zhuyin "$HOME/Library/Input Methods/善解輸入法.app" <測試集> --app formal
  ```

- **隔離**：腳本不更動輸入法的設定與使用者資料。執行者須依 `PROTOCOL.md` 第 3a 節，於執行前關閉自動學習，並將學習紀錄與自訂詞移出，執行結束後復原。
- **執行環境**：執行期間不得操作鍵盤、滑鼠或切換視窗，否則輸入會落入驅動程式的視窗。每個條件開始前，腳本會等待鍵盤與滑鼠連續 120 秒無輸入。同一輸出資料夾同時只允許一份腳本執行。
