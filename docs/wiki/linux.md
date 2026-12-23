# Linux（Fcitx5）

Linux 版是 Fcitx5 的附加元件 `projectkey.so`，在 Fcitx5 行程內執行共用引擎，並自行繪製候選視窗。視窗如何放到游標旁取決於桌面環境，因此 X11、Wayland 與 GNOME 各有一個後端；設定則由 GTK 與 Qt 兩個獨立程式提供。

## 組成

```mermaid
flowchart TD
  A["應用程式"] --> B["Fcitx5"]
  B --> C["Engine 與 Session（projectkey.so）"]
  C --> D["Controller 與共用引擎"]
  C --> E["Panel"]
  E --> F["X11Screen"]
  E --> G["WaylandScreen"]
  E --> H["GnomeScreen"]
  H -->|"D-Bus"| I["GNOME Shell 擴充功能"]
  J["GTK 或 Qt 設定程式"] -->|"D-Bus"| B
  C -->|"管線"| K["projectkey-speech"]
```

| 位置 | 內容 |
|---|---|
| `Sources/ProjectKey.cpp` | Fcitx5 介面、設定、選單、語音輸入與更新檢查 |
| `Sources/Panel.cpp` | 候選視窗、模式標記、提示與螢幕鍵盤的繪製 |
| `Sources/*Screen.cpp` | 三種顯示環境的視窗後端 |
| `Sources/Storage.cpp` | 學習資料的加密 |
| `gnome-shell` | 在 GNOME 顯示視窗的擴充功能 |
| `Settings` | 兩個設定程式與共用的設定列定義 |

`CMakeLists.txt` 建置附加元件、設定程式、測試與扁平詞庫。提供 llama.cpp 原始碼時才建置語音支援；系統具備 libadwaita 1.5、libsoup 3 與 json-glib 時才建置 GTK 視窗。

來源：[platforms/linux/Sources/ProjectKey.cpp:2-7]() [platforms/linux/CMakeLists.txt:45-142]() [platforms/linux/projectkey-addon.conf.in]()

## 附加元件

`Engine` 是 Fcitx5 建立的輸入法物件，持有各輸入欄共用的模型、設定與候選視窗。每個輸入欄有一個 `Session`，內含自己的 `Controller`，並把控制器要求的動作轉成 Fcitx5 的提交、組字區與面板操作。按鍵邏輯與其他平台相同，見 [按鍵控制器](controller.md)。

`keyEvent` 先判斷輸入欄是否為密碼或敏感欄位；這些欄位停用個人化學習。之後處理語音鍵與修飾鍵，再把按鍵交給 `Controller`。句子模型的重排延後執行：按鍵先完成，背景結果透過 Fcitx5 的主迴圈送回。

Fcitx5 會在輸入法之前處理左 Shift 等切換鍵，因此附加元件在更早的事件階段監看 Shift 與設定為語音鍵的 Alt。Project Key 使用中時，Shift 只用於它自己的模式切換或語音輸入。

語音輸入在獨立的 `projectkey-speech` 行程執行，錄音留在 Fcitx5，兩者以管線溝通。約 1 GB 的語音模型不會進入 Fcitx5 的記憶體，關閉語音輸入後也能完整歸還系統。詳見 [語音輸入](speech.md)。

來源：[platforms/linux/Sources/ProjectKey.cpp:463-811]() [platforms/linux/Sources/ProjectKey.cpp:851-1096]() [platforms/linux/Sources/ProjectKey.cpp:1135-1316]() [platforms/linux/Sources/ProjectKey.cpp:1318-1430]() [platforms/linux/CMakeLists.txt:75-80]()

## 候選視窗與顯示後端

`Panel` 以 Cairo 與 Pango 繪製，尺寸與色彩和 Windows 版一致，內容規則見 [候選視窗](candidates.md)。它只依賴 `Screen` 與 `Window` 兩個介面，由後端決定視窗如何建立、定位與模糊背景。

啟動時依環境變數建立後端清單，顯示時選用第一個能到達該輸入欄的後端：

```mermaid
flowchart TD
  A["Panel 啟動"] --> B{"有 WAYLAND_DISPLAY"}
  B -->|"否"| C["X11Screen"]
  B -->|"是"| D{"桌面為 GNOME"}
  D -->|"是"| E["GnomeScreen"]
  D -->|"否"| F["WaylandScreen"]
  F --> G{"有 DISPLAY"}
  G -->|"是"| H["另加 X11Screen，供 XWayland 應用程式使用"]
```

| 後端 | 視窗 | 定位 |
|---|---|---|
| X11 | 不取得焦點的 override-redirect 視窗 | `Panel` 依游標的螢幕座標計算 |
| Wayland | `input-method-unstable-v2` 的 popup | 合成器放在游標旁 |
| Plasma（輸入法 v1） | KWin 的 overlay 輸入面板 | KWin 放在游標旁 |
| GNOME | 擴充功能建立的 Shell 元件 | `Panel` 依擴充功能回報的座標計算 |

沒有後端可用時，例如應用程式經 `GTK_IM_MODULE=fcitx` 連線的 Wayland 工作階段，候選字改顯示在 Fcitx5 自己的面板。使用螢幕鍵盤時，候選字放在鍵盤內。

Wayland 後端沿用 Fcitx5 的連線，因為 popup 必須屬於 Fcitx5 綁定的輸入法物件。各合成器的行為不同：部分 Smithay 合成器只讓最新的 popup 跟著游標，KWin 則只保留最新的輸入面板，所以視窗在顯示時會重新建立對應的物件。模糊背景由合成器決定，後端查詢其支援情況，不支援時以一般底色顯示。

來源：[platforms/linux/Sources/Screen.h:1-133]() [platforms/linux/Sources/Panel.cpp:258-373]() [platforms/linux/Sources/X11Screen.cpp:91-156]() [platforms/linux/Sources/WaylandScreen.cpp:1-8]() [platforms/linux/Sources/WaylandScreen.cpp:149-240]() [platforms/linux/Sources/WaylandScreen.cpp:626-682]() [platforms/linux/Sources/ProjectKey.cpp:542-660]()

## GNOME Shell 擴充功能

GNOME 的 Mutter 不提供輸入法 popup，Wayland 用戶端也無法自行決定位置，因此由 Shell 內的擴充功能代為顯示。`GnomeScreen` 負責繪製，擴充功能負責把影像放到畫面上，兩者以 D-Bus 介面 `org.projectkey.Panel3` 與 `org.projectkey.PanelHost3` 溝通。

影像以原始像素檔傳遞，檔案位於 `$XDG_RUNTIME_DIR`，權限為 0600，每個視窗輪流使用兩個檔案，寫入時不會改到正在顯示的內容。擴充功能在讀取前檢查路徑、大小與符號連結，不接受任意檔案。

擴充功能回傳焦點視窗的位置、螢幕工作區與縮放比例，附加元件據此換算游標座標；點擊、捲動與指標移動也由它送回。收到這份資料前，候選字使用 Fcitx5 的面板。介面名稱帶有版本號，更新後若 Shell 仍執行舊版擴充功能，兩者不會互通，重新登入後才恢復。

GNOME 42 至 44 無法載入 ES 模組，CMake 依建置環境的 GLib 版本改寫成舊式擴充功能。

來源：[platforms/linux/Sources/GnomeScreen.cpp:33-112]() [platforms/linux/Sources/GnomeScreen.cpp:160-282]() [platforms/linux/gnome-shell/project-key@koukeneko.github.io/extension.js:22-199]() [platforms/linux/gnome-shell/project-key@koukeneko.github.io/extension.js:262-296]() [platforms/linux/CMakeLists.txt:170-192]()

## 設定程式

設定存於 Fcitx5 的 `conf/projectkey.conf`，由附加元件擁有。兩個設定程式都透過 Fcitx5 控制器的 `GetConfig` 與 `SetConfig` 讀寫，每次只送出變更的項目，不直接改寫檔案；Fcitx5 沒有回應時，控制項恢復原值並顯示錯誤。

`projectkey-settings` 指令碼依 `XDG_CURRENT_DESKTOP` 選擇程式：KDE 與 LXQt 使用 Qt，其他桌面優先使用 GTK（libadwaita），未建置時改用 Qt。設定列、選項與說明集中定義於 `Rows.h`，兩個視窗只負責以各自的元件呈現；`RowsTest` 檢查這份定義。整體設定模型見 [設定](settings.md)。

不屬於設定值的操作經由附加元件的 D-Bus 物件 `/projectkey` 執行：

| 方法 | 作用 |
|---|---|
| `RefreshLanguage` | 重新讀取介面語言 |
| `ClearChoices` | 清除記憶中的選字紀錄 |
| `ResetSettings` | 恢復預設設定 |
| `ReloadModels` | 重新載入下載的模型 |

設定程式也提供模型下載、歡迎視窗、新功能與學習紀錄的檢視。模型下載到使用者資料目錄的 `models`，引擎使用其中與隨附模型裡最新的一份。

來源：[platforms/linux/projectkey-settings]() [platforms/linux/Settings/Rows.h:1-42]() [platforms/linux/Settings/Rows.h:76-105]() [platforms/linux/Settings/Gtk.cpp:40-89]() [platforms/linux/Settings/Qt.cpp:200-222]() [platforms/linux/Sources/ProjectKey.cpp:1098-1127]()

## 學習資料的加密

附加元件與設定程式啟動時都呼叫 `EnableStorage`，為學習檔設定 AES-256-GCM 編解碼。金鑰共用一把，保存在 Secret Service（例如 GNOME Keyring），首次加密時建立。建立過程以檔案鎖避免多個行程同時產生金鑰；解密時若找不到金鑰，操作直接失敗，不建立替代的金鑰，以免舊資料再也無法讀取。

金鑰服務無法使用時，附加元件以桌面通知告知。學習資料的內容與保存規則見 [個人化學習](personalization.md)。

來源：[platforms/linux/Sources/Storage.cpp:12-76]() [platforms/linux/Sources/ProjectKey.cpp:1153-1173]() [platforms/linux/test-storage.sh]()

## 安裝與套件

`install.sh` 可直接以管線執行。內容包在 `main` 函式內，整份下載完成後才開始執行。它依發行版選擇來源：

| 發行版 | 方式 |
|---|---|
| Debian 13、Ubuntu 24.04 與 22.04（x86_64） | 專案的 apt 套件庫 |
| Fedora 43（x86_64） | 專案的 dnf 套件庫 |
| 其他 apt、dnf 與 openSUSE 系統 | 從原始碼建置 deb 或 rpm |
| Arch Linux、Gentoo | 建置各自格式的套件 |

程式與資料分成兩個套件。詞庫與模型超過 100 MB 且較少變動，因此附在 GitHub 發行版，不放進套件庫；安裝前核對 GPG 簽章，發行版沒有簽章時改從原始碼建置。

套件安裝後，指令碼設定使用者環境：把 Fcitx5 設為輸入法框架、在 KDE 設定虛擬鍵盤、建立自動啟動項目、將 Project Key 加入 Fcitx5 的輸入法清單，最後透過 D-Bus 重新啟動 Fcitx5，並在 GNOME 啟用擴充功能。使用 D-Bus 重新啟動可讓 Fcitx5 留在原本的工作階段，不隨終端機一起結束。

`uninstall.sh` 移除套件、套件庫設定與 GNOME 的啟用項目，保留使用者詞彙、選字紀錄、設定，以及 Fcitx5 作為輸入法框架的設定。套件的產生與發布見 [發行流程](release.md)。

來源：[platforms/linux/install.sh:86-160]() [platforms/linux/install.sh:290-328]() [platforms/linux/install.sh:353-506]() [platforms/linux/uninstall.sh:1-99]() [platforms/linux/debian/control]() [platforms/linux/publish-repos.sh:1-42]()

## 建置與測試

`build.sh` 取得固定版本的 McBopomofo 後以 CMake 與 Ninja 建置，並配合 Fcitx5 所用的 C++ 標準函式庫，因為兩者不同時 Fcitx5 無法載入附加元件。`test.sh` 先建置，再執行引擎、控制器、扁平詞庫、設定列、語音鍵與執行緒池測試，最後以範例檔檢查安裝指令碼對 Fcitx5 設定檔的修改。加密與 Gentoo 安裝各有獨立的測試指令碼，不包含在 `test.sh` 中。

已安裝的環境可從 Fcitx5 選單執行「檢查 Project Key 安裝」，由 `checkInstall` 以通知回報詞庫、字型、設定程式與候選視窗後端的問題。

來源：[platforms/linux/build.sh]() [platforms/linux/test.sh]() [platforms/linux/test-gentoo.sh:1-11]() [platforms/linux/Sources/ProjectKey.cpp:1645-1677]() [platforms/linux/Sources/Panel.cpp:318-334]()
