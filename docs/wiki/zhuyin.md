# 注音引擎

`ZhuyinComposer` 把注音按鍵組成音節，放進 `ReadingGrid`，再解碼成詞。本頁說明音節的輸入與容錯、詞庫查詢的包裝層、解碼與背景重排，以及選字與修正；行內英文的判斷見[中英混打與模式切換](mixed-input.md)。

## 資料結構

引擎同時保存幾份平行的資料。`grid_` 是 McBopomofo 的讀音格，`meta_` 為每一格記錄原始按鍵與狀態，`typed_` 記錄輸入時的字母，`segments_` 是最近一次解碼的結果。正在輸入的音節放在 `reading_`，按下的鍵則累積在 `pendingKeys_`。

`meta_` 的 `SlotMeta` 是容錯與中英混打的基礎：

| 欄位 | 意義 |
|---|---|
| `rawKeys` | 產生這個音節的按鍵；標點與文字為空，成為重新判讀的邊界 |
| `toned` | 是否已輸入聲調 |
| `overwritten` | 組音過程中是否有符號被後來的鍵取代 |
| `locked` | 使用者已選字，不再自動改變 |
| `isMixed`、`mixed` | 這一格是英文或中英混合詞 |

插入與刪除都經過 `insertReading`、`deleteReadingBeforeCursor` 等函式，讓幾份資料的索引保持一致。鍵盤排列由 `BopomofoKeyboardLayout` 決定，支援大千、倚天、許氏、倚天 26 鍵與 IBM。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.h:119-142]() [core/engine/engines/zhuyin/ZhuyinComposer.h:188-200]() [core/engine/controller/Controller.cpp:68-78]() [core/engine/engines/GridComposer.h:64-73]()

## 輸入一個音節

`typeReadingKey` 收到讀音鍵後，把它併入 `reading_`。加上聲調時嘗試把音節插入讀音格；尚未加聲調時則視情況先顯示預測。

```mermaid
flowchart TD
  K["讀音鍵"] --> S{"是否開始新音節"}
  S -->|"是"| E["收尾目前音節"]
  S -->|"否"| M["併入 reading_"]
  E --> M
  M --> T{"已有聲調"}
  T -->|"否"| P["保留為未完成音節"]
  T -->|"是"| I["insertPendingSyllable()"]
  I --> J{"可與前面未加聲調<br/>的音節合併"}
  J -->|"是"| W["取代該音節並解碼"]
  J -->|"否"| G{"詞庫有此讀音"}
  G -->|"有"| W2["插入讀音格並解碼"]
  G -->|"沒有"| F["還原未完成音節，回報無效"]
```

幾種常見的輸入誤差在這裡吸收：

- 二聲查無讀音時改試三聲；輕聲查無讀音時，若前面已有音節，則以不限聲調的方式插入。
- 前面一、二個音節尚未加聲調時，若能與目前的符號合成有效讀音，`joinPrevious` 會把它們合併成一格，處理打字順序顛倒的情況。簡拼開啟時不合併。
- 空白鍵等於一聲，由 `completeWithFirstTone` 處理。

`backspace` 在音節未完成時刪除一個符號，完成後則刪除整個音節。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.cpp:388-480]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:482-521]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:540-616]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:846-915]()

## 簡拼、省略聲調與近似音

三個開關放寬音節的要求，都以「讀音的萬用形式」表示，不另外建立詞庫。

- **簡拼**：單一符號就能代表一個音節。不能延續目前音節的鍵會開始下一個音節。
- **省略聲調**：沒有聲調的音節也能結束。落在已填位置的符號開始新音節，而不是取代原符號。
- **近似音**：同時查詢 ㄓ／ㄗ、ㄔ／ㄘ、ㄕ／ㄙ、ㄣ／ㄥ、ㄢ／ㄤ 互換後的讀音，每個讀音最多 16 種變化，並扣分以排在原讀音之後。

沒有聲調的讀音以結尾的 `*` 儲存，查詢時符合任何聲調。`startsSyllable` 判斷一個鍵是否開始新音節，它會先看併入後的符號是否仍是詞庫有的讀音，避免把一個合法音節拆成兩個。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.cpp:24-32]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:120-166]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:618-645]() [core/engine/common/Settings.h:17-19]()

## 詞庫包裝層 ZhuyinModel

`ReadingGrid` 透過 `LanguageModel` 介面查詞，引擎在詞庫外包了一層 `ZhuyinModel`。它把不限聲調、簡拼、近似音、使用者學到的新詞與中英混合詞的顯示文字，都轉成讀音格能理解的 unigram，因此讀音格與解碼器不需要知道這些功能。查詢結果有快取，學習資料改變時會重新查詢。

學到的新詞以固定分數 -1.0 加入。混合詞使用以 `_mixed_` 開頭的特殊讀音，只對應一個顯示字串，不會進入詞庫。詞庫本身的格式與查詢見[詞庫](lexicon.md)。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.cpp:168-359]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:2646-2652]()

## 解碼與背景重排

每次讀音改變後，`walk` 把讀音格轉成 `Lattice` 並交給 `decoder_`，結果更新 `segments_` 與可疑標記。連續輸入多個鍵的 `typeKeys` 會延後到最後才解碼一次，結果相同但較快。

整句模型的重排使用另一個解碼器 `refiner_`。`refineJob` 先複製一份 `Lattice` 快照，並持有讀音格節點的擁有權，使背景工作不受之後的編輯影響。工作完成後比對 `revision_`，組字已經改變就捨棄結果。

```mermaid
flowchart TD
  A["讀音改變"] --> B["walk() 用 decoder_ 即時解碼"]
  B --> C["顯示結果"]
  C --> D["refineJob() 複製 Lattice"]
  D --> E["背景執行緒用 refiner_ 解碼"]
  E --> F{"revision_ 相同"}
  F -->|"相同"| G["show() 套用重排"]
  F -->|"不同"| H["捨棄"]
```

`refiner_` 由引擎與工作以 `shared_ptr` 共享，所以工作可以比引擎活得更久。分數的組成見[格狀解碼器與 n-gram](decoder.md)與[整句模型與背景重排](sentence-model.md)。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.cpp:523-531]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:942-981]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:1028-1052]() [core/engine/engines/zhuyin/ZhuyinComposer.h:190-194]()

## 候選與選字

候選以某一段為中心，依跨度由長到短列出；`fromEnd` 為真時改列在該段結尾結束的詞，用於「候選在游標前」的設定。引擎預測的字不會因較長的詞而被擠到後面。

`applyChoice` 執行選字：

1. 若候選的讀音與輸入不同（省略聲調、近似音），先把讀音格改成該詞的讀音。
2. 覆寫讀音格的選擇，並鎖定對應的格子，之後的重新判讀不會動到它。
3. 重新解碼整句，讓前後的詞依新選擇調整。
4. 更新短期的覆寫模型與長期的選字紀錄。確認原本就預測的字不算修正，不會學習。

連續對相鄰位置各選一個單字時，引擎會把二到四個字合起來學成新詞；詞庫已有高分詞的讀音會另外標示給學習模組判斷。詳見[個人化與學習紀錄](personalization.md)。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.cpp:1077-1137]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:1587-1668]() [core/engine/engines/GridComposer.cpp:57-88]()

## 讀音修正

讀音打錯時不必刪除重打。`corrections` 以該音節的按鍵為基礎，產生幾類變化並查詢詞庫：更換聲調、把一個鍵換成鄰近鍵、刪除一個鍵、插入一個鍵。它最多檢查 32 種讀音、回傳 48 筆結果，每種讀音最多三個例字。

每筆結果都記下產生時的組字版本與游標，`correct` 套用前先核對，組字已變就不執行。套用後走 `applyChoice` 的同一條路徑，但會保留原來的讀音與按鍵，供失敗時還原。

來源：[core/engine/engines/zhuyin/ZhuyinComposer.h:46-55]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:1340-1447]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:1600-1608]() [core/engine/engines/zhuyin/ZhuyinComposer.cpp:1661-1667]()
