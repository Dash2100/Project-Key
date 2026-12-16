# Project Key 未發布版本

## 繁體中文

本次更新加入**注音中英混合輸入**、**自訂詞彙自動推算讀音**、**自訂選字鍵**與 **Windows 圖形化安裝程式**。注音與拼音選字時會保留已指定的聲調，單字候選也會優先列出 Big5 收錄的字。整句選字現在更能保留完整詞彙，也修正了按空白鍵送出時文字可能與預覽不同的問題。效能方面，降低 macOS 常駐記憶體用量，減少 Windows 高負載時的輸入延遲。

### ✨ 新增功能

#### 🌐 注音中英混合輸入

在注音模式下連續輸入「我用GitHub管理專案」，打到 `github` 時不用切換英文模式或按 `Tab`。候選列表會保留 `GitHub`、`github` 等寫法，並記住你的選擇。按 `Alt` + `Backspace` 可清除已學習的偏好。

以標準注音鍵盤為例，下表列出連續輸入時的按鍵。最後一列的空格是注音一聲的確認鍵。

| 實際按鍵 | 組字結果 |
| --- | --- |
| `github` | GitHub |
| `ji3m/4github` | 我用GitHub |
| `ji3m/4githubej03xu35j0 04` | 我用GitHub管理專案 |

如果習慣使用小寫，可以從候選列表選取 `github`。下次輸入時，學習紀錄會影響候選順序，仍可手動選回 `GitHub`。

[#40](https://github.com/KoukeNeko/Project-Key/issues/40) · [`3f7d0c2`](https://github.com/KoukeNeko/Project-Key/commit/3f7d0c2)

#### 📚 中英混打內建英文詞庫

各平台現在共用隨輸入法附上的 SCOWL 美式英文詞庫，減少同一串按鍵在不同系統上被判定為英文或注音的差異。Windows 使用者無須為中英混打額外安裝美式英文語言功能，Linux 也不再需要 Enchant 和 Hunspell 英文字典。

[#57](https://github.com/KoukeNeko/Project-Key/issues/57) · [`76a49e7`](https://github.com/KoukeNeko/Project-Key/commit/76a49e7)

#### 📖 自訂詞彙自動推算讀音

在 `phrases.txt` 或 `exclude-phrases.txt` 中，每行只寫一個詞就能新增或排除詞彙。引擎會優先查找多字詞，再逐字推算注音。遇到多音字時，仍可手動指定讀音。推算失敗時，錯誤訊息會標出行號和無法辨識的字。

在「設定 → 詞庫」開啟「自訂詞」或「排除詞」。以下三種寫法擇一，每行填寫一筆，存檔後下次打字就會生效。

| 寫法 | 範例 | 適用情況 |
| --- | --- | --- |
| 只寫詞彙 | `小鍵` | 讓輸入法推算讀音 |
| 詞彙加注音 | `小鍵 ㄒㄧㄠˇ-ㄐㄧㄢˋ` | 指定注音與聲調 |
| 詞彙加拼音 | `小鍵 xiao3-jian4` | 以目前選用的拼音方案指定讀音 |

詞彙和讀音之間留一個空格，音節用 `-` 連接。注音一聲不標，輕聲放在音節末尾，例如 `ㄉㄜ˙`。拼音用數字 1 到 5 表示聲調，5 代表輕聲，省略數字則不限聲調。日文詞檔仍需填寫假名讀音。

[#51](https://github.com/KoukeNeko/Project-Key/issues/51) · [`002a630`](https://github.com/KoukeNeko/Project-Key/commit/002a630)

#### 🗂️ 既有詞檔自動更新說明

從桌面版開啟自訂詞或排除詞檔時，輸入法會檢查檔案開頭。**已經填好的詞彙不用重新輸入。**

| 原有內容 | 開啟後的處理方式 |
| --- | --- |
| 完整的舊版預設註解 | 只替換開頭的說明，保留下方詞彙與備註 |
| 第一行就是詞彙 | 在原有內容前補上新版說明 |
| 自行改寫的開頭註解 | 保留你的說明 |
| 已有新版註解 | 不會重複加入 |

以 `#` 開頭的行會被略過。要直接使用檔頭的範例，請先移除該行開頭的 `#` 和空格。

[`8c8dfa8`](https://github.com/KoukeNeko/Project-Key/commit/8c8dfa8)

#### 💬 加入詞彙後保留組字畫面

用 `Shift` + 方向鍵選取文字，再按 `Enter` 加入詞彙。成功提示會自動淡出，組字內容仍留在畫面上。原先可能出現的多餘 `Tab` 提示也已移除。

在桌面版「設定 → 選字 → 加詞後游標」可選擇接下來要從哪裡繼續編輯。

| 選項 | 加詞後的游標位置 |
| --- | --- |
| 移到選取尾端 | 剛加入的詞彙後方 |
| 移到句尾 | 整段組字文字的最後方 |
| 停在原地 | 加詞前的游標位置 |

[#50](https://github.com/KoukeNeko/Project-Key/issues/50) · [`e8446a2`](https://github.com/KoukeNeko/Project-Key/commit/e8446a2)

#### ⌨️ 自訂選字鍵

在設定的「操作方式」中，現在可以更換「選字鍵」。習慣把手放在鍵盤中排的使用者，可以直接用字母鍵選取候選字。

| 選字鍵 | 使用方式 |
| --- | --- |
| `123456789`（預設） | 沿用數字鍵，按 `2` 選第二個候選字。 |
| `asdfghjkl` | 使用鍵盤中排，按 `s` 選第二個候選字。 |
| `asdfgzxcvb` | 使用鍵盤左側兩排，按 `z` 選第六個候選字。 |
| 自訂 | 依選字順序填入 9 個不重複的英文字母或數字，大小寫視為同一鍵。 |

一般打字時，候選列仍顯示數字，字母鍵可繼續輸入注音或拼音。進入選字模式後，候選列才會顯示設定的按鍵。若自訂鍵數量不足、重複或含有其他符號，設定視窗會提示需要修改的地方。

[#56](https://github.com/KoukeNeko/Project-Key/issues/56) · [`abb2ba6`](https://github.com/KoukeNeko/Project-Key/commit/abb2ba6)

#### ⌨️ 全形標點可選 Shift 或 Ctrl

在「設定 → 快捷鍵 → 標點組合鍵」選擇中文模式下使用的按鍵。**Windows 和 Linux 預設為 Ctrl，macOS 預設為 Shift**。選擇 Ctrl 時，Shift 搭配標點鍵會輸入半形符號，以下組合鍵則輸入全形標點。

| 快捷鍵 | 輸入結果 |
| --- | --- |
| `Ctrl` + `,` | ，逗號 |
| `Ctrl` + `.` | 。句號 |
| `Ctrl` + `'` | 、頓號 |
| `Ctrl` + `;` | ；分號 |
| `Ctrl` + `/` | ？問號 |
| `Ctrl` + `Shift` + `1` | ！驚嘆號 |
| `Ctrl` + `Shift` + `/` | ？問號 |
| `Ctrl` + `Shift` + `;` | ：冒號 |

若常用的應用程式也使用這些 Ctrl 快捷鍵，可改選 Shift。Linux 的 Fcitx 5 使用者若曾以舊版的 `True` 或 `False` 儲存此設定，升級後會套用預設值，建議確認一次。

[#47](https://github.com/KoukeNeko/Project-Key/issues/47) · [`e30c7fb`](https://github.com/KoukeNeko/Project-Key/commit/e30c7fb) · [`fec97a9`](https://github.com/KoukeNeko/Project-Key/commit/fec97a9) · [`a023d85`](https://github.com/KoukeNeko/Project-Key/commit/a023d85)

#### 🔤 雙拼顯示按鍵

在「設定 → 打字」開啟「雙拼顯示按鍵」後，組字區會依序顯示實際按下的雙拼鍵，例如 `lqxmug`。此選項預設關閉，組字區會照常顯示展開的漢語拼音。

以微軟雙拼輸入 `lqxmug` 為例，關閉時顯示 `liu xian sheng`，開啟後顯示 `lqxmug`。若接著按下聲調鍵 `4`，組字區會顯示 `lqxmug4`。按一次 `Backspace` 先刪除聲調，再按一次回到 `lqxmu`。

[#45](https://github.com/KoukeNeko/Project-Key/issues/45) · [`b5ca043`](https://github.com/KoukeNeko/Project-Key/commit/b5ca043)

#### 💡 自訂輸入模式切換提示

「設定 → 候選視窗 → 顯示切換提示」預設開啟。若不想在切換語言、全半形或繁簡時看到游標旁的提示，可關閉此選項。提示顏色、全半形填色及聚焦時顯示輸入模式等設定也會一併停用。

若只想取消切換視窗或點入輸入框時的提示，可保留「顯示切換提示」，再到「設定 → 輸入方式」關閉「聚焦時顯示輸入模式」。手動切換語言時仍能看見提示。

[`22bdb91`](https://github.com/KoukeNeko/Project-Key/commit/22bdb91)

#### 🔠 英文大小寫提示

英文模式以 `Ａ` 表示大寫、`ａ` 表示小寫。若 Caps Lock 已設為中英文切換鍵，指示器會依實際輸入狀態顯示。

[`8facafb`](https://github.com/KoukeNeko/Project-Key/commit/8facafb)

#### 🪟 Windows 圖形化安裝程式

執行 `ProjectKeySetup.exe` 即可透過圖形介面安裝並加入輸入法。需要移除時，可從 Windows「已安裝的應用程式」開啟解除安裝介面。

安裝程式會先將內附的檔案解壓縮到暫存目錄，再開啟安裝介面。安裝完成後，系統會登錄解除安裝項目，日後移除時不用找回原始安裝檔。

[`112d90c`](https://github.com/KoukeNeko/Project-Key/commit/112d90c)

### 🚀 輸入與效能改善

#### 🔠 單字候選優先列出 Big5 收錄的字

查詢同一讀音時，部分簡體字或罕見異體字原本會排在常用繁體字之間。現在單字候選會先列出 Big5 收錄的字。例如輸入 `ㄒㄧㄝˇ` 時，「寫」會排在「写」「㝍」之前，後兩者仍可選取。

這項調整只影響單字。像「游錫堃」「核苷酸」這類多字詞仍依原有分數排序，不會因其中一個字未收錄於 Big5 而整詞往後移。

[`7408313`](https://github.com/KoukeNeko/Project-Key/commit/7408313)

#### 🔤 拼音切分與選字學習

拼音引擎會依詞彙判斷音節交界的 `n`、`g`、`r` 歸屬。其他切法的雙字詞仍可選取，已確認的音節邊界也會保留。

拼音選字偏好改存於 `pinyin-choices.txt`，與注音分開記錄。接受預設候選字時，不會額外記成個人偏好。

新版拼音引擎直接處理原始按鍵，每輸入一個字母就重新評估尚未確認的音節。這對連續輸入、沒有手動分隔音節的拼音特別有用。

| 連續輸入 | 引擎判斷的音節 | 判斷重點 |
| --- | --- | --- |
| `sange` | `san ge` | 將 `g` 留給後面的 `ge` |
| `quanxiangei` | `quan xian gei` | 讓 `xian` 和 `gei` 分成兩個完整音節 |

無聲調的單音節選字偏好對整句的影響也有所限制，避免單次選字過度左右後續整句判斷。

[#48](https://github.com/KoukeNeko/Project-Key/pull/48) · [#52](https://github.com/KoukeNeko/Project-Key/pull/52) · [#54](https://github.com/KoukeNeko/Project-Key/issues/54) · [`a2de2bc`](https://github.com/KoukeNeko/Project-Key/commit/a2de2bc) · [`0106a06`](https://github.com/KoukeNeko/Project-Key/commit/0106a06) · [`54ea933`](https://github.com/KoukeNeko/Project-Key/commit/54ea933)

#### 🍎 降低 macOS 常駐記憶體用量

設定與歡迎畫面按需載入 SwiftUI。語音辨識改由獨立程序執行，關閉聽寫後即可釋放語音模型記憶體。整句模型與檔案讀取快取也同步縮小。

| 使用情境 | 記憶體管理方式 |
| --- | --- |
| 一般打字 | 設定與歡迎畫面由獨立的「Project Key 設定」應用程式負責，輸入法主程序不必常駐載入 SwiftUI |
| 開啟聽寫 | 主程序負責收音與音量顯示，獨立程序負責語音模型推論 |
| 停用聽寫 | 結束推論程序，將語音模型占用的記憶體交還系統 |
| 處理整句 | 檔案讀取快取縮至 1 MiB，整句模型的 KV 快取縮至 128 個節點，並釋放用完的模型資料頁面 |

[`e1f7d13`](https://github.com/KoukeNeko/Project-Key/commit/e1f7d13) · [`68c1483`](https://github.com/KoukeNeko/Project-Key/commit/68c1483)

#### 💨 減少候選字排版開銷

桌面版減少未顯示候選字的字型測量。打字預覽列會略過 Emoji，展開候選列表後仍可選取。

對單一字元、單一 Emoji 及全形漢字、假名、注音等內容，輸入法可直接估算所需欄寬。這樣即使候選列表包含許多表情符號，也能減少為尚未顯示的候選詞載入彩色圖像的次數。

[`68c1483`](https://github.com/KoukeNeko/Project-Key/commit/68c1483)

#### ⚡ Windows 高負載下的輸入反應

提高按鍵處理、候選視窗與整句模型的執行優先權。輸入服務回應逾時後不再重送同一按鍵，減少重複輸入與組字中斷。

以前，輸入服務若在 500 毫秒內沒有回應，前端會重新連線並重送按鍵。這可能中斷正在組的句子，也可能讓同一個字出現兩次。現在第一次最長等待 2 秒，逾時後不重送按鍵。服務恢復回應前，後續等待上限為 500 毫秒。

[#53](https://github.com/KoukeNeko/Project-Key/pull/53) · [`5cfcd2a`](https://github.com/KoukeNeko/Project-Key/commit/5cfcd2a)

### 🐛 問題修正

#### 🎵 注音與拼音候選字保留已指定的聲調

先前即使沒有開啟模糊音或省略聲調，候選列仍會在符合讀音的詞後面，補入其他聲調的詞。現在輸入 `ㄒㄧˋ ㄅㄢˋ` 或 `xi4ban4`，從詞尾選字時，前六個候選字如下。

| 修正前 | 修正後 |
| --- | --- |
| 系辦、戲班、西半、攜伴、辦、半 | 系辦、辦、半、伴、扮、拌 |

只省略部分聲調時，已指定的音節仍會保留原來的聲調。以漢語拼音為例，以下列出四個詞在不同輸入方式下的結果。

| 輸入 | 系辦 | 戲班 | 西半 | 攜伴 |
| --- | --- | --- | --- | --- |
| `xi4ban4` | ✓ | — | — | — |
| `xi4ban` | ✓ | ✓ | — | — |
| `xiban4` | ✓ | — | ✓ | ✓ |
| `xiban` | ✓ | ✓ | ✓ | ✓ |

從詞首或詞尾選字都適用這項修正。模糊音仍依原有設定運作。

[`61352ea`](https://github.com/KoukeNeko/Project-Key/commit/61352ea)

#### 🔤 拼音選字優先列出完整音節的候選字

輸入 `huan` 時，先前引擎可能把按鍵拆成 `hua` 和 `n`，再把 `n` 當成下一個音節的開頭。這會讓「花鳥」、「化膿」等需要補猜讀音的詞排在「換」前面。

現在，完整音節能直接對應的候選字會排在這類推測結果之前。其他能完整切分的讀音仍會參與原本的排序。

| 輸入 | 可能的切分 | 更新後的候選順序 |
| --- | --- | --- |
| `huan` | `huan` 或 `hua n…` | 「換」排在「花鳥」、「化膿」之前，後兩者仍可選取 |
| `xian` | `xian` 或 `xi an` | `xi` 和 `an` 都是完整音節，「西安」保留原本的排序 |

[`f7eb870`](https://github.com/KoukeNeko/Project-Key/commit/f7eb870)

#### 🧠 減少整句重排時誤改詞尾的情況

輸入 `houxuanzichuangkou` 時，輸入法原先已選出「候選字窗口」，但整句模型重新評估上下文後，可能把「候選字」拆成「候選」和「資」，導致畫面上的「字」變成「資」。

現在，若模型想把三個音節以上的完整詞拆開，保留前半部、只替換最後一個音節對應的字，就需要更強的上下文證據。這項調整適用於其他符合相同條件的詞彙，仍允許模型根據上下文修正選字。

| 輸入 `houxuanzichuangkou` | 修正前 | 修正後 |
| --- | --- | --- |
| 初始組字 | 候選字窗口 | 候選字窗口 |
| 整句重排後 | 候選**資**窗口 | 候選**字**窗口 |
| 按空白鍵送出 | 候選**資**窗口 | 候選**字**窗口 |

使用 2026-12-11 版正式語言模型在 Linux 測試，未載入個人選字偏好。修正後，包含「候選字」、「輸入法候選字」與「候選字窗口」在內的 6 組拼音案例都符合預期。另比對 798 句注音語料，修正前後每句輸出均相同，其中 724 句與標準答案完全一致。

[`625d6fe`](https://github.com/KoukeNeko/Project-Key/commit/625d6fe)

#### ␣ 按空白鍵送出時保留整句預覽的選字結果

連續輸入拼音時，整句模型會根據上下文調整選字。先前若最後一個音節還沒確認，按下空白鍵送出整句時，引擎會重新計算組字結果，可能把畫面上已經修正的字換回去。

現在，空白鍵同時確認最後一個音節並送出整句時，會保留整句模型已顯示的結果。新增的回歸測試會比對按鍵前的組字預覽與實際送出的文字，確認兩者一致。

[`806304a`](https://github.com/KoukeNeko/Project-Key/commit/806304a)

#### 🌐 中英混打時可直接改音，也能保留注音順序容錯

修正中英混打時，順序顛倒的注音被當成英文或遺失的問題。輸入 `ㄠㄧㄅˇ` 仍可得到「表」，在 `USB` 後輸入 `ㄧㄒㄢˋ` 也能得到「USB線」。同時改善「AI課」的中英文分界，並保留 `GitHub Copilot` 這類名稱中的空格。

關閉「簡拼」與「省略聲調」時，打錯韻母也能直接改音。例如已輸入 `ㄏㄠ`，接著按 `ㄡ` 和四聲，會以 `ㄏㄡˋ` 得到「後」。先前若前兩個按鍵剛好能組成英文，這串輸入可能會被拆成 `cl` 和「噢」。

[`d538cca`](https://github.com/KoukeNeko/Project-Key/commit/d538cca) · [#40](https://github.com/KoukeNeko/Project-Key/issues/40) · [`0efb06f`](https://github.com/KoukeNeko/Project-Key/commit/0efb06f)

#### 📍 直式候選視窗位置

直式候選視窗顯示在游標上方時，單頁候選詞會貼近文字。需要翻頁時才預留整頁高度，讓第一個候選詞在翻頁時維持原位。

[#33](https://github.com/KoukeNeko/Project-Key/issues/33) · [`aba6f0f`](https://github.com/KoukeNeko/Project-Key/commit/aba6f0f)

#### 🪟 Windows 版本說明自動換行

加高 Windows 設定視窗，並讓較長的版本說明自動換行，方便閱讀。

[`873c523`](https://github.com/KoukeNeko/Project-Key/commit/873c523)

#### 🛡️ 顯示、穩定性與檔案驗證

| 平台 | 改善內容 |
| --- | --- |
| Windows | 候選視窗以系統彩色字型顯示 Emoji，修正高 DPI 下的尺寸計算，並加強安裝檔 SHA-256 驗證。 |
| macOS | 切換視窗時若尚未取得游標位置，略過模式提示，避免它在螢幕左下角閃現。修正 GIF 面板與歡迎畫面的資源釋放問題。 |
| Linux | 修正 GTK 側邊欄未顯示打字統計圖示的問題。修正 GTK 色彩選擇器與非同步操作可能引發的崩潰，改善 Hyprland 通訊逾時與 Qt 更新程式的處理。 |
| iOS | 統一省略聲調的預設值，修正連續刪除計時器未釋放的問題，並改善觸控快取。 |
| 共用核心 | 改善整句模型的多執行緒管理、使用者詞彙查詢、GGUF 模型驗證與私人檔案權限。 |

[`39b3da2`](https://github.com/KoukeNeko/Project-Key/commit/39b3da2) · [`f97a289`](https://github.com/KoukeNeko/Project-Key/commit/f97a289) · [`44cc32b`](https://github.com/KoukeNeko/Project-Key/commit/44cc32b) · [`69ce93d`](https://github.com/KoukeNeko/Project-Key/commit/69ce93d)

### 🛠️ 建置與專案維護

#### 🧩 拆分輸入引擎與控制器

注音、拼音與日文各自處理輸入規則，共用詞庫與解碼器。注音與日文也共用候選範圍計算及記憶體管理。控制器按按鍵處理、模式切換、候選排列、畫面顯示與聽寫拆分，並統一整句送出流程。

| 模組 | 負責內容 |
| --- | --- |
| 注音 | 注音符號、音節組合與中英混合輸入 |
| 拼音與雙拼 | 11 種拼音與 8 種雙拼方案的按鍵解析、音節切分及選字紀錄 |
| 日文 | 羅馬字、假名、JIS 假名及 F6–F10 文字轉換 |
| 共用核心 | 詞庫查詢、使用者詞彙、候選詞評分、字元模型與整句模型 |

[`7044817`](https://github.com/KoukeNeko/Project-Key/commit/7044817) · [`f41525b`](https://github.com/KoukeNeko/Project-Key/commit/f41525b) · [`3d4941c`](https://github.com/KoukeNeko/Project-Key/commit/3d4941c) · [`5d48be3`](https://github.com/KoukeNeko/Project-Key/commit/5d48be3) · [`29405f2`](https://github.com/KoukeNeko/Project-Key/commit/29405f2) · [`52f9341`](https://github.com/KoukeNeko/Project-Key/commit/52f9341) · [`f7d50e5`](https://github.com/KoukeNeko/Project-Key/commit/f7d50e5)

#### 🧪 測試與下載資訊

更新 macOS 測試，使用實際模式文字驗證提示，並在仍有讀音待組字時檢查浮動通知。版本說明與 README 的下載清單改為只列安裝程式，下載徽章也只統計安裝檔。

[`e107bea`](https://github.com/KoukeNeko/Project-Key/commit/e107bea) · [`f29b6bf`](https://github.com/KoukeNeko/Project-Key/commit/f29b6bf) · [`b08f19d`](https://github.com/KoukeNeko/Project-Key/commit/b08f19d) · [`17a8552`](https://github.com/KoukeNeko/Project-Key/commit/17a8552)

**完整變更紀錄**　[v0.18.2 → 76a49e7](https://github.com/KoukeNeko/Project-Key/compare/v0.18.2...76a49e735b156a489263a206bc52d90644cf2a04)

---

## ❤️ 貢獻者

### 程式碼貢獻

- @KoukeNeko — 中英混合輸入、自訂選字鍵、候選字聲調與排序修正、整句重排與送出修正、自訂詞彙與檔頭遷移、雙拼顯示、快捷鍵、輸入引擎重構、Windows 安裝程式，以及跨平台效能與穩定性改善。
- @MaoliWolf — 改善拼音音節切分，讓引擎尊重手動分隔符號與排除詞，並修正 Windows 高負載時重複輸入的問題。 [#48](https://github.com/KoukeNeko/Project-Key/pull/48) · [#52](https://github.com/KoukeNeko/Project-Key/pull/52) · [#53](https://github.com/KoukeNeko/Project-Key/pull/53)

### 功能建議與問題回報

- @babushika — 回報直式候選字視窗位置隨選字變動，建議固定顯示位置。 [#33](https://github.com/KoukeNeko/Project-Key/issues/33)
- @cross1469 — 建議在注音模式下直接選取英文，選完後接著輸入中文。 [#40](https://github.com/KoukeNeko/Project-Key/issues/40)
- @loliboso — 回報微軟雙拼組字區自動展開為全拼，無法直接核對原始按鍵。 [#45](https://github.com/KoukeNeko/Project-Key/issues/45)
- @ausir0726 — 建議支援以 `Ctrl` 搭配逗號、句號等按鍵輸入全形標點。 [#47](https://github.com/KoukeNeko/Project-Key/issues/47)
- @KoukeNeko — 提出加入自訂詞後保留組字畫面、只填詞彙即可加詞的需求，並回報 macOS 模式提示重複顯示及英文辨識依賴系統字典的問題。 [#50](https://github.com/KoukeNeko/Project-Key/issues/50) · [#51](https://github.com/KoukeNeko/Project-Key/issues/51) · [#55](https://github.com/KoukeNeko/Project-Key/issues/55) · [#57](https://github.com/KoukeNeko/Project-Key/issues/57)
- @MaoliWolf — 建議讓拼音獨立處理組字與音節切分，並與注音共用解碼器。 [#54](https://github.com/KoukeNeko/Project-Key/issues/54)
- @edwardfeng75 — 建議支援以鍵盤左側的字母鍵選取候選字。 [#56](https://github.com/KoukeNeko/Project-Key/issues/56)
