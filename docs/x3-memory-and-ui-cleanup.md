# X3 内存优化与界面重构清理记录

本文记录针对 Xteink X3（ESP32-C3，无 PSRAM，约 380 KB 可用内部 SRAM）的内存审计结果、已落地的内存优化与界面重构缺陷修复，以及后续可选的深度瘦身方向。

---

## 1. X3 内存基线（实测 `firmware.elf`）

- **静态 SRAM 占用（开机前）**：约 **135.4 KB**（`.iram0.text` 68.0 KB + `.dram0.data` 21.6 KB + `.dram0.bss` 45.7 KB）
  - Wi-Fi / lwIP / PHY 静态缓冲：15.4 KB
  - BLE / NimBLE 静态内存：7.3 KB（即使设置里关闭蓝牙也常驻 DRAM，另占 149 KB Flash）
  - 字体/图形静态对象：4.5 KB；日志环形缓冲 `logMessages`：4.0 KB
- **固定动态基线**：单帧缓冲 51.0 KB + `loopTask` 8 KB + `ActivityManagerRender` 8 KB + 系统任务 ~7.5 KB
- **开启 Wi-Fi STA 后（~45–55 KB）**：设备实测空闲堆约 70 KB，最大连续可分配块约 26.6 KB，距离 wolfSSL 16.7 KB TLS record 缓冲余量紧张，因此任何堆碎片、字体缓存残留或双份对象叠加都容易触发 OOM。

---

## 2. 本次已完成的优化与修复

### 2.1 内存与堆碎片优化（以下字节/KB 收益为基于结构与峰值分析的理论估算，实机表现以 X3 实测为准）

1. **同步校验前提前关闭 Wi-Fi（省 ~45–55 KB 峰值 RAM）**
   - 文件：`src/activities/later/LaterReadingActivity.cpp`（`runSync()`）
   - 原因：`LaterReadingStore::sync()` 在 `CatalogValidation` 阶段会创建临时 `LaterReadingStore staged` 校验新版本目录；此前 Wi-Fi STA 直到整个 `sync()` 结束才关闭，导致 Wi-Fi（~50 KB）与旧目录 + 新目录峰值同时叠加。
   - 改动：在收到 `SyncStage::CatalogValidation` 回调时（此时所有网络下载和 `SyncHttpSession` 已关闭）立即调用 `shutdownWifi()`，释放 Wi-Fi STA 堆内存后再进行目录校验。

2. **本地目录加载改为流式解析 `index.json`（省最多 32 KB 堆峰值）**
   - 文件：`src/later/LaterReadingStore.cpp`（`readIndexJson()`、`readGeneration()`、`sync()`）
   - 原因：`readGeneration()` 此前将整份 `index.json`（上限 32 KB）一次性读入 `std::string indexText`，且在逐篇执行 `ArticleAllocator`（32 KB 上限）期间未释放。
   - 改动：抽取共享的 `readIndexJson()` 辅助函数，使用 256 字节栈缓冲 `IndexReader` 直接从 `HalFile` 流式喂给 `ArduinoJson`，解析完成后立即关闭文件，供 `readGeneration()` 和 `sync()` 共用。

3. **进入文章阅读时释放首页列表容器 + 删除废弃 `OptionPopup`（省 ~3.7–14 KB）**
   - 文件：`src/activities/later/LaterReadingActivity.h`、`src/activities/later/LaterReadingActivity.cpp`
   - 改动：
     - `openArticle()` 压入 `LaterArticleActivity` 前主动 `.swap()` 释放 `rows_`、`subtitles_`、`visibleArticles_`（返回回调原本就会调用 `rebuildRows()` 重建），避免阅读期间在栈底白占最多 ~13 KB。
     - 删除已完全不可达的死成员 `OptionPopup popup_`（~712 B 内联 RAM）、`actionsActive_` 及 `showSettings()`、`showCategories()`、`applySetting()`、`SCOPES[]`。

4. **X3 透明跳转桥跳过重复构造列表字符串（省 ~2–3 KB）**
   - 文件：`src/activities/later/LaterArticleActivity.cpp`（`onEnter()`）
   - 改动：在 X3 上 `LaterArticleActivity` 仅作导航桥（`openBody_ || !preparedTarget_.empty()`）时不调用 `rebuildRows()`，避免分配 6 组 `RowStrings`（18 个 `std::string`，含 `article_.summary` 的第二份副本）。

5. **插件包预检临时路径释放 + 补齐 TLS 前 SD 字体缓存清理（省 15–45 KB）**
   - 文件：`src/activities/plugins/PluginCatalogActivity.cpp`、`src/main.cpp`
   - 改动：
     - `PluginCatalogActivity::downloadBundle()` 中将预检用的 `std::vector<std::string> paths` 限制在独立作用域内并提前 `reserve()`，确保 `6*N+3` 个路径字符串在进入 `downloadFile()` TLS 下载循环前全部释放；同时为 `createdParents` 提前 `reserve()`。
     - 在 `PluginCatalogActivity::loadBrowseListIndex()`、`apiRequest()`、`fetchBrowseResponse()`、`showItemDetails()`（拉取远端详情前）以及 `src/main.cpp` 的 `deliverSleepPluginEvents()`（调用 `pluginevents::drain()` 前）统一补齐 `fontCache->releaseSdFontCaches()`，避免 CJK SD 字体缓存与 wolfSSL 竞争连续内存。

6. **移除字体下载中已废弃的 `preserveExistingFiles` 死模式与栈缓冲（估算省 ~304 B `loopTask` 栈空间）**
   - 文件：`src/activities/settings/FontDownloadActivity.h`、`src/activities/settings/FontDownloadActivity.cpp`（`downloadFamily()`）
   - 改动：`preserveExistingFiles` 已无任何调用方且在函数开头直接返回错误，完整移除该死参数、`stagingPath[144]`、`backupPath[160]` 栈数组及循环内 3 处不可达分支。

7. **`LaterReadingStore` 目录按需释放（离开首页或阅读文章时估算省 30–64 KB 常驻 RAM）**
   - 文件：`src/later/LaterReadingStore.h`、`src/later/LaterReadingStore.cpp`、`src/activities/later/LaterReadingActivity.cpp`
   - 原因：`LaterReadingStore::articles_` 和 `categories_` 此前常驻堆内存，即使离开稍后阅读进入普通 EPUB、WebServer、OPDS、字体下载或插件目录也不释放；而阅读文章及阅读器菜单仅访问收藏/注音/译文语言等轻量状态，并不访问目录列表。
   - 改动：新增 `LaterReadingStore::releaseCatalog()` 释放 `articles_` 和 `categories_`（保留轻量状态）；在 `LaterReadingActivity::onExit()` 与 `openArticle()` 中主动释放，回到稍后阅读首页或从文章返回时按需重载。

8. **`CrossPointWebServer` 插件列表流式读取 + JSON 分块流式输出（估算省 10–64 KB 峰值）**
   - 文件：`src/network/CrossPointWebServer.cpp`（`sendJson()`、`handlePluginList()`）
   - 改动：`handlePluginList()` 改用 256 字节栈缓冲 `FileReader` 直接流式喂给 `ArduinoJson` 过滤解析，消除最多 64 KB 的 `manifest.json` 整文件 `std::string` 缓冲；`sendJson()` 改用文件内已有的 `ChunkedReply`（1 KB 块缓冲）直接流式输出，避免在碎片堆上申请整块连续 `String`。

9. **插件详情改为直写流式接收（消除最多 24 KB 双份拷贝峰值）**
   - 文件：`src/activities/plugins/PluginCatalogActivity.cpp`（`showItemDetails()`）
   - 改动：改用 `pluginhttp::requestStream()` 直接追加到 `spec.description`（保留 `MAX_ITEM_DETAILS_RESPONSE` 上限并提前 `reserve()`），消除 `String response` 到 `std::string spec.description` 的双倍拷贝峰值；且对不支持的格式不再发起网络请求。

10. **Wi-Fi 自动下载字体前释放扫描列表与凭据（估算省 ~3–8 KB）**
    - 文件：`src/activities/network/WifiSelectionActivity.cpp`（`onComplete()`）
    - 改动：压入 `FontDownloadActivity` 前释放 `networks`、`networkStatuses`、`networkRowItems`、`envCredentials`、`autoAttemptedSsids`（`onComplete()` 回调不会再回到 Wi-Fi 列表界面），为随后的字体 TLS 下载腾出连续堆空间。

11. **X3（C3）关闭蓝牙翻页器 `ble_page_turner`（`firmware.elf` 实测省 10.3 KB 静态 SRAM + 362.3 KB Flash）**
    - 文件：`platformio.ini`（`[firmware_tuned_c3]`）、`lib/BlePageTurner/src/Runtime.cpp`、`lib/BlePageTurner/test/NoRadioTest.cpp`、`USER_GUIDE.md`、`.github/x3-release-notes.md`
    - 改动：在 `[firmware_tuned_c3]` 中通过 `build_unflags` 移除 `-DFREEINK_CAP_BLE_HID_HOST=1`、设置 `-DFREEINK_CAP_BLE_HID_HOST=0`，将 `BleKeyboardHost` 与 `NimBLE-Arduino` 加入 `lib_ignore`（仅保留只读头文件搜索路径 `BleRemoteProfiles.h`），使 `lib/BlePageTurner` 自动切换至 `NoRadio.cpp` 空实现；同时在 `Runtime.cpp` 入口补齐 `!port::compiledIn()` 保护，确保旧版曾保存 `blePageTurnerEnabled=1` 的用户升级后不会误报 `STR_BT_FAILED` 或阻塞后台排版。
    - `firmware.elf` 编译实测对比：DRAM 从 `69,000 B (21.1%)` 降至 `60,224 B (18.4%)`（**-8.6 KB**），IRAM 从 `69,244 B` 降至 `67,520 B`（**-1.7 KB**），合计永久释放 **10.3 KB 静态内部 SRAM**；Flash 从 `5,587,647 B (85.3%)` 降至 `5,216,653 B (79.6%)`（**-362.3 KB**）。

---

### 2.2 界面重构缺陷修复

1. **修复 `OptionPopup` 多线程数据竞争**
   - 文件：`src/components/OptionPopup.h`（`show()`、`showMessage()`、`showWithExtras()`、`activate()`）
   - 原因：`show(titleStr, headlineStr, ...)` 和 `showMessage(...)` 先调用 `activate()` 将原子变量 `active` 置为 `true`，之后才写入 `headline` / `message`，渲染线程在未持 `RenderLock` 的调用点可能并发读到正在重分配的 `std::string`。
   - 改动：统一通过 `showWithExtras()` 在 `activate()` 将 `active` 置为 `true` **之前**完成 `title`、`headline`、`message`、`ownedStrings` 的全部写入。

2. **修复 `LaterReadingActivity::handleButtons()` Back 键控制流穿透**
   - 文件：`src/activities/later/LaterReadingActivity.cpp`（`handleButtons()`）
   - 原因：`else if (ringPos() != 0) moveRingTo(0);` 缺少 `return true;`，导致在非「最近」标签的列表行按 Back 时先回到标签栏、紧接着又穿透切回标签 0（非 X3 设备直接退出）。
   - 改动：命中 `ringPos() != 0` 时移回顶部标签栏并立即 `return true;`。

---

## 3. 保持现状的交互设计

- **X3 长按手势**：按用户确认，保持当前长按手势行为不变，不做改动。
