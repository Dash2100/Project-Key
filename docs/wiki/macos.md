# macOS

macOS 版是以 InputMethodKit 實作的沙盒化輸入法 App，另有獨立的設定 App 與數個輔助程式。本頁說明這些程式的分工、按鍵處理流程、候選字定位，以及沙盒與更新機制。

## 程式組成

| 程式 | 位置 | 職責 | 沙盒 |
| --- | --- | --- | --- |
| `ProjectKey` | 輸入法套件主程式 | 引擎、組字、候選字視窗、錄音 | 有 |
| Project Key 設定 | `~/Applications` 與輸入法的 `Contents/Helpers` | 設定、詞彙編輯、歡迎畫面 | 有 |
| `ProjectKeySpeech` | `Contents/Helpers` | 語音辨識 | 繼承輸入法 |
| `ProjectKeyRegister` | `Contents/Helpers` | 向系統註冊輸入來源 | 無 |
| `org.projectkey.Updater` | XPC 服務 | 檢查新版本 | 有 |

輸入法最低支援 macOS 13，以 `LSUIElement` 執行，不出現在 Dock。只有設定 App 連結 SwiftUI，常駐的輸入法不必載入它。語音辨識程式只在建置時提供 `PROJECTKEY_LLAMA` 才會產生。

來源：[platforms/macos/build.sh:43-80]() [platforms/macos/build.sh:109-155]() [platforms/macos/Resources/Info.plist:64-82]() [platforms/macos/Sources/Updater/Client.h:3-25]()

## 啟動與記憶體

`main.mm` 先處理 `--selftest`、`--preview` 等命令列模式，再啟用檔案加密、建立 `IMKServer` 並註冊預設值。從輸入法資料夾以外開啟時，程式只提供下載安裝檔，不啟動輸入服務。輸入來源尚未啟用時會開啟設定 App 的歡迎畫面。

共用的 `Environment` 由 `SharedEnvironment()` 在首次使用時建立，內容包括套件內的詞庫與模型。個人資料由 `PrepareLearning()` 另外接上：取得鑰匙圈金鑰之前，引擎沒有檔案路徑，學習結果只留在記憶體。金鑰可用後，`AttachLearning()` 載入檔案並合併先前累積的紀錄。

macOS 的組字物件在兩次組字之間保留讀過的模型頁面。最後一次按鍵後 60 秒，或系統回報記憶體不足時，`ReleaseModelPages()` 會釋放這些頁面。

來源：[platforms/macos/Sources/main.mm:51-90]() [platforms/macos/Sources/main.mm:242-261]() [platforms/macos/Sources/InputController.mm:674-707]() [platforms/macos/Sources/InputController.mm:745-751]() [core/engine/controller/Environment.cpp:178-197]()

## 按鍵處理

每個 IMK 工作階段有一個 `PKInputController`，持有各自的 `ClientAdapter` 與 `Controller`。

```mermaid
flowchart TD
  A["handleEvent:client:"] --> B["syncContextPolicy：隱私與應用程式類型"]
  B --> C{"事件類型"}
  C -->|"修飾鍵"| D["handleFlagsChanged"]
  C -->|"語音或繁簡快捷鍵"| E["對應的 Controller 方法"]
  C -->|"一般按鍵"| F["handleReadingKey"]
  F --> G["Controller::handleKey"]
  G --> H["ClientAdapter 更新文字與候選字"]
  G --> I["refineAfterKey：下一輪主佇列"]
```

`syncContextPolicy` 每次都檢查安全輸入狀態。應用程式識別碼需要同步的跨行程呼叫，因此依用戶端快取，並在啟用輸入時更新。聊天軟體使用對話用的排序設定，其他應用程式使用一般文字設定。

`handleReadingKey` 處理瀏覽器在網頁更換輸入欄位時留下第一個注音符號的情況。它比對時間、游標位置與欄位內容，確認符合後才接續原本的音節，無法確認時照一般按鍵處理。

切換焦點時，`deactivateServer` 先重新檢查隱私條件，再讓引擎送出組字內容，避免在敏感欄位學習。

來源：[platforms/macos/Sources/InputController.mm:1486-1529]() [platforms/macos/Sources/InputController.mm:1566-1578]() [platforms/macos/Sources/InputController.mm:1899-1977]() [platforms/macos/Sources/InputController.mm:1979-2057]()

## 寫入文字的相容處理

`ClientAdapter` 將引擎的 `Composition` 轉成標記文字，並標示正在選字的區段。部分操作需要取代游標前已送出的字，例如把誤打的英文還原成注音，此時以取代範圍交給 `setMarkedText:`。

終端機無法收回已送給 shell 的文字，清單中的終端機因此不提供這類操作。iTerm2 是例外：它忽略取代範圍，但會把插入的文字原樣送到終端機，所以改送對應數量的 `DEL` 字元。

來源：[platforms/macos/Sources/InputController.mm:913-981]() [platforms/macos/Sources/InputController.mm:1122-1162]()

## 候選字視窗與定位

候選字、組字預覽與 Tab 提示各有一個 `PKCandidatePanel`，由所有工作階段共用。視窗使用不搶焦點的 `NSPanel`，層級高於彈出式選單。外觀可以是深色、淺色、跟隨系統，在 macOS 26 以上還可選擇 Liquid Glass。尺寸設為自動時依輸入欄位的文字大小縮放，限制在 0.8 至 1.25 倍。

定位依序嘗試以下來源：

1. `firstRectForCharacterRange:` 回報的游標位置，或前一個字的右緣。
2. 行內字元的位置資訊。
3. 往前尋找有位置資訊的字，再依字寬推算。

Electron、Qt 等應用程式可能在按鍵事件結束後才完成版面配置。`scheduleAnchorRefresh` 因此在 24 毫秒後重新查詢，並以修訂編號捨棄過期結果，避免移動其他輸入欄位的視窗。

來源：[platforms/macos/Sources/CandidatePanel.mm:90-122]() [platforms/macos/Sources/CandidatePanel.mm:800-811]() [platforms/macos/Sources/InputController.mm:983-1076]() [platforms/macos/Sources/InputController.mm:1168-1298]()

## Tab 事件攔截

Chromium 類應用程式即使在輸入法處理 Tab 後，仍可能收到同一個按鍵。`TabEventTap` 以系統層級的事件攔截處理這個問題，預設關閉，且需要輔助使用權限。

攔截函式只檢查記憶體中的狀態，並把實際工作排到主佇列，避免阻塞系統的按鍵傳遞。引擎最後沒有使用該次 Tab 時，程式會送出帶有標記的合成按鍵，讓應用程式照常收到。

來源：[platforms/macos/Sources/InputController.mm:431-460]() [platforms/macos/Sources/InputController.mm:579-655]() [platforms/macos/Sources/SettingsWindow.mm:541-546]()

## 沙盒與行程間通訊

輸入法沒有網路權限，權限檔只開放共用偏好設定、個人資料資料夾、讀取設定 App、註冊 IMK 連線名稱與麥克風。

```mermaid
flowchart TD
  S["Project Key 設定"] -->|"寫入"| P["共用偏好設定"]
  S -->|"寫入"| D["個人資料資料夾"]
  S -->|"分散式通知"| I["ProjectKey 輸入法"]
  P -->|"讀取"| I
  D -->|"讀寫"| I
  I -->|"XPC"| U["更新檢查服務"]
  I -->|"標準輸入輸出管道"| V["ProjectKeySpeech"]
```

任何程式都能發送分散式通知，所以通知本身不視為授權。收到清除紀錄的通知時，輸入法先確認 `personal.txt` 已不存在；收到儲存空間可用的通知時，也只以不顯示提示的方式重試鑰匙圈。

來源：[platforms/macos/Resources/ProjectKey.entitlements:5-29]() [platforms/macos/Sources/InputController.mm:708-725]() [platforms/macos/Sources/InputController.mm:302-337]() [platforms/macos/Sources/SettingsWindow.h:94-107]()

## 建置、安裝與更新

`build.sh` 編譯引擎與兩個 App，將可用的模型放入套件，並由內而外簽章。`install.sh` 先把新版本複製到目的地旁的暫存位置，再替換舊版，避免系統啟動只複製到一半的套件。`package.sh` 產生安裝到使用者家目錄的 `.pkg`，不需要管理員密碼。

輸入法在沙盒內無法更新系統的輸入來源快取，註冊因此交給 `ProjectKeyRegister`。相依套件與模型的準備方式見[從原始碼建置](build.md)。

輸入法啟動時與之後每 24 小時檢查一次新版本，可在設定中關閉。更新服務的介面不接受呼叫端提供的網址或路徑，並驗證版本格式、下載網址、SHA-256 與檔案大小欄位。結果用於輸入法選單中的更新項目。發行流程見[發行與更新](release.md)。

來源：[platforms/macos/build.sh:75-107]() [platforms/macos/install.sh:10-35]() [platforms/macos/package.sh:1-5]() [platforms/macos/Sources/main.mm:74-86]() [platforms/macos/Sources/InputController.mm:399-407]() [platforms/macos/Sources/InputController.mm:2103-2107]() [platforms/macos/Sources/Updater/main.m:45-56]()
