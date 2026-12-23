# 控制器與按鍵處理

`Controller` 是平台與組字引擎之間的狀態機：每個按鍵都從 `handleKey` 進入，由它決定交給引擎、操作候選視窗、切換模式，或放行給應用程式。本頁說明分派順序、組字中的按鍵、送出流程，以及重排如何避免卡住按鍵。

## 職責與檔案

類別宣告集中在 `Controller.h`，實作依主題分成四個檔案。

| 檔案 | 內容 |
|---|---|
| `Controller.cpp` | 建立引擎、按鍵分派、組字中的按鍵、送出 |
| `ModeSwitch.cpp` | 中英日模式、`Tab` 轉換、全半形與繁簡切換 |
| `CandidateGrid.cpp` | 候選視窗的操作、選字、自訂詞與排除詞 |
| `Display.cpp` | 把引擎狀態轉成 `Composition` 與 `PanelContent` |

平台除了 `handleKey`，還會呼叫幾個專用入口：`handleShift`、`handleCapsLock` 與 `setOpen` 處理模式鍵，`clickCandidate`、`toggleGrid` 與 `scrollCandidates` 處理滑鼠，`deactivate` 與 `reset` 處理焦點離開，`setPersonalEnabled` 讓敏感欄位停用學習。

來源：[core/engine/controller/Controller.h:1-52]() [core/engine/controller/Controller.h:85-105]() [core/engine/controller/Controller.h:148-162]()

## 建立組字引擎

組字為空時，下一個按鍵會先呼叫 `makeComposer`。它讀取鍵盤配置與各項開關，重新檢查自訂詞與學習檔案是否變更，然後把影響引擎行為的條件收進 `ComposerSpec`。若規格與上次相同就沿用原引擎，否則丟棄並重建。因此影響引擎的設定變更只在組字為空時生效，正在輸入的句子不會中途換規則。

幾項開關互斥：ㄅ半模式會關閉簡拼、省略聲調與中英混打，簡拼開啟時省略聲調無效。編號 0 到 4 的鍵盤配置使用注音引擎，5 以上使用拼音引擎；日文模式則優先於兩者。各引擎取得的學習資料也不同：拼音使用自己的選字紀錄，日文不使用中文的個人字元模型。

```mermaid
flowchart TD
  K["組字為空時的按鍵"] --> M["makeComposer()"]
  M --> R["重新載入變更過的自訂詞與學習檔"]
  R --> S{"ComposerSpec 是否相同"}
  S -->|"相同"| U["沿用現有引擎"]
  S -->|"不同"| D["捨棄本控制器的重排"]
  D --> J{"日文模式"}
  J -->|"是"| JC["JapaneseComposer"]
  J -->|"否"| L{"鍵盤配置"}
  L -->|"0 到 4"| Z["ZhuyinComposer"]
  L -->|"5 以上"| P["PinyinComposer"]
```

來源：[core/engine/controller/Controller.cpp:134-174]() [core/engine/controller/Controller.cpp:186-216]() [core/engine/controller/Controller.h:404-421]() [core/engine/controller/Environment.h:242-252]()

## 按鍵分派順序

`handleKey` 是外層：結束上一次的送出後重選、累計打字統計、結束 Shift 連按的輪替，並設定這個鍵可以等待重排的期限，然後呼叫 `handleKeyEvent`。後者依固定順序檢查，前面的條件成立就不再往下。

1. 沒有詞庫時直接回傳未處理，按鍵交給應用程式。
2. 詞庫查詢列（`Ctrl+Shift+;`）開啟時由它接手。
3. 決定上一次重排要捨棄、同步執行或等待結算。
4. 讀音修正清單開啟時由它接手。
5. 組字為空時同步模式並重建引擎。
6. 無聲鍵、大寫鎖定與非美式配置的 Shift 正規化。
7. 帶 `Ctrl`、`Alt` 或 Win 鍵的快捷鍵先送出組字再放行，讓快捷鍵作用在已送出的文字；`Ctrl+Shift+P` 與 Ctrl 標點例外。
8. `Shift+Space` 切換全半形。
9. 英文模式的處理，見[中英混打與模式切換](mixed-input.md)。
10. `Tab` 的語言轉換與日文假名形式。
11. 選字中交給 `handleChoosing`，否則交給 `handleComposing`。

第 6 步的正規化有明確目的：大寫鎖定留著不會讓中文模式打出英文，而 AZERTY 這類需要按 Shift 才能打出數字的配置，Shift 會視為字元的一部分。

來源：[core/engine/controller/Controller.cpp:460-487]() [core/engine/controller/Controller.cpp:615-794]()

## 組字中的按鍵

`handleComposing` 處理沒有開啟候選時的按鍵。同一個鍵的作用會隨讀音是否完成與引擎種類而變。

| 按鍵 | 注音 | 拼音 |
|---|---|---|
| 空白鍵 | 有未完成讀音時補一聲；否則依設定開啟候選、輸入空白、送出整句或不動作 | 首選為英文時送出英文；否則送出整句，或確認編號列中反白的詞 |
| `Tab` | 可轉換語言時轉換，否則送出整句 | 接受英文候選或送出整句 |
| `Enter` | 依畫面送出，未加聲調的音節送出注音；可改設為送出整句 | 送出原始字母；選過字後依畫面送出 |
| `Backspace` | 刪除一個符號或一個音節 | 先還原上一次選字，否則刪除一個字母或已選詞的最後音節 |
| `Esc` | 清除未完成讀音，沒有時清除整個組字 | 清除整個組字 |
| 句尾的 `→`、`↓` | 開啟候選 | 開啟候選 |
| `Shift+←`、`Shift+→` | 選取音節，再按 `Enter` 加入自訂詞 | 相同 |

日文的空白鍵開始變換並開啟候選，細節見[日文引擎](japanese.md)。組字中按到的 `↑`、`PageUp` 與 `PageDown` 會被吃掉，避免應用程式的游標移動。

一般字元依序嘗試：從打字中的候選列選字、當作讀音鍵、開啟符號或表情清單、插入標點；都不適用時才送出目前組字，讓該字元自行輸入。組字的第一個讀音鍵會先向平台取得游標前文字，提供給引擎作為解碼前文。

來源：[core/engine/controller/Controller.cpp:914-1100]() [core/engine/controller/Controller.cpp:1113-1221]()

## 送出

送出文字的路徑主要有三條，都會視設定加上中英間空格，並完成學習與清除組字。

- `commit()` 送出引擎目前的文字，用於快捷鍵、切換模式與焦點離開。只有未完成讀音時不送出任何文字，但仍結束組字。
- `commitSentence()` 先收尾未加聲調的音節並結算重排，再送出整句，未能成字的讀音會附在最後。
- `commitText()` 送出指定文字，並在條件符合時改走可重選的送出流程。

拼音可設定組字音節上限。超過時 `commitOverflow` 只送出最前面的完整詞，後面的音節繼續組字；這段文字要等整句確認後才用於學習。

學習由 `learn` 更新個人字元模型，日文、未啟用記憶選字或敏感欄位都會略過。簡體輸出不在這一層處理：`Controller` 內部一律使用繁體，`SimplifiedClient` 包在平台的 `Client` 外，只在輸出時轉換。

來源：[core/engine/controller/Controller.cpp:218-224]() [core/engine/controller/Controller.cpp:1223-1283]() [core/engine/controller/Environment.h:304-328]()

## 重排與按鍵延遲

整句模型的重排比一次按鍵慢，控制器依按鍵種類決定是否等待。繼續輸入讀音、刪除與移動游標的鍵不需要重排結果，直接丟棄舊工作；會送出文字或開啟候選的鍵則會先呼叫 `settleRefine` 等待結果。

```mermaid
stateDiagram-v2
  state "已顯示解碼結果" as Shown
  state "背景重排中" as Running
  state "已套用重排" as Applied
  [*] --> Shown: 讀音鍵
  Shown --> Running: refine
  Running --> Shown: 新的讀音鍵或刪除，捨棄工作
  Running --> Applied: deliver 或 settleRefine
  Running --> Shown: 逾時，維持原文字
  Applied --> Shown: 新的讀音鍵
```

等待上限是每個鍵合計 30 毫秒，逾時就照目前畫面送出，之後也不再顯示遲到的結果。前端若呼叫 `requireSettledRefine`，會在這之後再等最多 500 毫秒，讓送出的文字盡量是重排後的結果。候選視窗開啟時不套用重排，避免清單在使用者眼前改變。背景執行緒本身的規則見[核心引擎架構](engine.md)。

來源：[core/engine/controller/Controller.cpp:32-59]() [core/engine/controller/Controller.cpp:508-570]() [core/engine/controller/Controller.cpp:625-645]() [core/engine/controller/Controller.h:105-138]()

## 讓應用程式保持一致

控制器有幾個處理是為了不假設應用程式的狀態。`recentText_` 記住最近送出的文字，在平台無法讀取游標前內容時充當前文；放行給應用程式的鍵會清除它，因為游標可能已經移動；平台讀不到前文且開啟中英間加空格時，只另外記下最後一個字元，供判斷是否需要空格。`handleKey` 的回傳值為假時，平台必須讓應用程式處理該鍵；在應用程式收不到退回按鍵的平台（`appTypesUnhandledKeys` 為假），組字中的這類字元由控制器自己插入。

焦點離開時，`deactivate` 送出組字並寫入統計與學習資料；`reset` 則放棄目前狀態。

來源：[core/engine/controller/Controller.cpp:309-394]() [core/engine/controller/Controller.cpp:786-794]() [core/engine/controller/Controller.cpp:1142-1154]() [core/engine/controller/Controller.cpp:1207-1220]()
