# X3 稍后阅读 Wi-Fi 同步 TLS 内存不足问题分析与修复记录

本文记录 Xteink X3 上「稍后阅读（Later Reading）」通过 Wi-Fi 同步 GitHub 文章时持续出现 **TLS 握手内存不足** 的排查过程、根因分析、修复实现以及验证结果。

---

## 1. 故障现象

在 Xteink X3（ESP32-C3，无 PSRAM，约 380 KB 可用内部 RAM）上触发稍后阅读同步时，Wi-Fi 可以正常连上路由器，但每次在下载索引阶段（`articles/index.json`）都会稳定失败，界面提示「索引下载失败：TLS 握手内存不足；旧文章已保留」。

实机导出的 `/later-reading-sync.log` 关键内容如下：

```text
sync started: 2026-12-18T14:38:24Z
sync begin
wifi: start
wifi: connected
heap: free=70628 max_alloc=26612
network: opening index request (HTTPS; URL redacted)
http: index failed: TLS 握手内存不足
连接诊断：TLS=32512 标志=0x0 Socket=0 设备时间=1797604715
error: transfer or validation failed (details redacted)
result=failed phase=index download total=8 pre_ui_visible=8 free=69504 max_alloc=26612
ui: total=8 visible=8 scope=0 category=all resume=no settings=unchanged
sync end
```

关键诊断数据：
- `heap: free=70628 max_alloc=26612`：总空闲堆内存约 **70 KB**，最大连续可分配块约 **26 KB**。
- `TLS=32512`：十进制 `32512` 即十六进制 `0x7F00`，对应 mbedTLS 错误码 `MBEDTLS_ERR_SSL_ALLOC_FAILED`（`-0x7F00`），明确表示 **TLS 握手阶段内存分配失败**。
- `Socket=0`：底层 TCP 连接正常，问题出在 TLS 层本身。

> 附注：同期在 SD 卡中看到的另一条崩溃日志头部版本为 `2.1.0-dev-main-681a3802`（早于本次排查基线 `52ea6d4f`），记录的是旧版本在低功耗恢复后 `EpubReaderActivity` 读取 SD 卡页面缓存失败时的旧崩溃，与本次 Wi-Fi TLS 握手失败无关。

---

## 2. 根因分析

### 2.1 为什么总空闲有 70 KB 仍然触发 TLS 内存不足？

在 ESP32-C3 上，开启 Wi-Fi + 界面框架 + 帧缓冲后，剩余 ~70 KB 空闲堆、~26 KB 最大连续块属于正常水平（实际上已经高于固件的预检门槛 `MIN_TLS_FREE_HEAP = 40000` 和 `MIN_TLS_MAX_ALLOC = 20000`）。

真正导致必现 OOM 的原因在于 **TLS 栈不统一**：

1. **全固件其余所有 HTTPS 客户端都已使用 wolfSSL**：
   - `HttpDownloader`（字体下载、OPDS、OTA 等）、`PluginHttp`、`PluginCatalogActivity`、`KOReaderSyncClient`、`SyncRequest`、`CrossPointWebServer` 等全部走 FreeInk SDK 的 `freeink::SecureHttpClient`（底层为源码编译并针对 ESP32-C3 深度裁剪调优的 **wolfSSL**）。
2. **`LaterReadingStore.cpp` 是仓库中唯一还在使用系统预编译 `esp_http_client` + `mbedTLS` 的模块**：
   - 旧代码在 `src/later/LaterReadingStore.cpp` 中直接调用 `esp_http_client_init` / `esp_http_client_open`，并挂载 `esp_crt_bundle_attach`。
   - pioarduino / ESP-IDF 预编译的系统 `mbedTLS` 在握手阶段需要同时分配 **16 KB RX 缓冲**（`MBEDTLS_SSL_IN_CONTENT_LEN`）+ **4 KB TX 缓冲**（`MBEDTLS_SSL_OUT_CONTENT_LEN`）+ `esp_crt_bundle` 证书链解析 + 握手上下文与临时大数缓冲。
   - 当最大连续块仅剩 26 KB 时，一旦分配出 16 KB RX 缓冲，该连续块仅余 ~10 KB，后续握手缓冲立即分配失败，返回 `MBEDTLS_ERR_SSL_ALLOC_FAILED`（`32512`）。
   - 此前尝试通过缩小 `esp_http_client` 的 `buffer_size = 1024` / `buffer_size_tx = 512` 以及设置 `HTTP_TLS_DYN_BUF_RX_STATIC` 来缓解，但这些选项无法消除系统 `mbedTLS` 在握手瞬间的连续内存峰值（且预编译 `.a` 中 `CONFIG_MBEDTLS_DYNAMIC_BUFFER` 未启用或对 RX 静态策略无效）。
3. **旧实现存在额外的内存与网络开销**：
   - 下载 `articles/index.json` 和每一篇 `articles/<id>.json` 时都会重新创建客户端并执行完整的 TLS 握手，没有复用 Keep-Alive 连接。
   - 没有使用 `WifiPowerSaveGuard` 关闭 Wi-Fi Modem Sleep，容易在 DTIM 休眠间隔上拖慢握手或造成传输抖动。
   - 解析 `index.json` 时先整文件读入 `std::string indexText`（上限 32 KB），再交由 `ArduinoJson` 解析，造成不必要的堆峰值叠加。

---

## 3. 修复方案与实现细节

核心思路：**彻底移除 `LaterReadingStore.cpp` 对 `esp_http_client` / 系统 `mbedTLS` 的依赖，统一改用固件现有的 wolfSSL `freeink::SecureHttpClient`，并针对 ESP32-C3 峰值内存和文件生命周期做加固。**

### 3.1 统一使用 wolfSSL（`freeink::SecureHttpClient`）

固件通过 `scripts/patch_wolfssl.py` 和 `freeink-sdk/libs/network/SecureNet/src/SecureClient.cpp` 为 ESP32-C3 做了专门优化：
- 启用 `WOLFSSL_SMALL_STACK` 并将 `FP_MAX_BITS` 限制为 `8192`，大幅降低握手和验证阶段的堆峰值；
- TLS 1.3 `key_share` 优先使用 `WOLFSSL_ECC_X25519`（固定 32 字节域运算，无大数临时堆分配）；
- 主动发送 `WOLFSSL_MFL_2_11`（2 KB max_fragment_length 扩展）；
- 单条 TLS record 读取完成后动态收缩输入缓冲，空闲连接占用极低。

### 3.2 `SyncHttpSession`：单次握手复用 + 严格作用域释放

在 `src/later/LaterReadingStore.cpp` 中引入仅存活于网络下载阶段的 `SyncHttpSession`：
- 持有 `WifiPowerSaveGuard`（下载期间临时关闭 Wi-Fi 省电模式，退出作用域自动恢复）与 `std::unique_ptr<freeink::SecureHttpClient>`（使用 `makeUniqueNoThrow` 分配在堆上，不占用任务栈）。
- 配置：
  - `setTimeout(15000)`：单次 socket 操作超时 15 秒；
  - `setFollowRedirects(0)`：保持原有安全约束，禁止自动跟随重定向；
  - `setReuse(true)`：启用 HTTP/1.1 Keep-Alive，索引与所有文章共用同一个 TLS 会话，整次同步只需一次 TLS 握手；
  - `setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION)`：与 `HttpDownloader` 保持一致；
  - `setInsecure()`：与固件中所有其他 wolfSSL 客户端（`HttpDownloader`、`PluginHttp`、`KOReaderSyncClient`、`SyncRequest`、`CrossPointWebServer`）保持一致。
- **峰值隔离**：文章下载循环结束后立即销毁 `SyncHttpSession`（关闭 socket、释放 wolfSSL 会话、恢复 Wi-Fi 省电），随后才创建 `LaterReadingStore staged` 执行全量目录校验（`staged.readGeneration`），确保 TLS 会话内存与目录校验内存**绝不同时存在**。

> **关于 `setInsecure()` 的设计权衡**：
> 固件当前 wolfSSL 传输层未接入系统 CA bundle（见 `freeink-sdk/libs/network/SecureNet/include/SecureHttpClient.h` 注释），且在无 PSRAM 的 ESP32-C3 上对 RSA-4096 根证书（如 `raw.githubusercontent.com` 当前使用的 ISRG Root X1）执行证书链校验会触发显著的大数堆峰值，硬编码单个根证书也会在 CDN 轮换 CA 时失效。稍后阅读仅拉取公开 GitHub 仓库的文章 JSON，不发送任何 token 或用户凭据，并且所有下载文件均先写入独立暂存目录，经严格的路径、大小和 JSON 结构校验通过后才会切换 `current.txt`。

### 3.3 流式写入、流式解析与嵌入式边界加固

结合 4 项独立固件审查（正确性、架构、嵌入式资源、i18n/文档），本次还同步完善了以下细节：

1. **文章下载循环的双重内存门槛**（`LaterReadingStore.cpp`）：
   - 保留握手前预检 `MIN_TLS_FREE_HEAP = 40000` / `MIN_TLS_MAX_ALLOC = 20000`。
   - 进入文章下载循环时，因 Keep-Alive 的 wolfSSL 会话已在内存中，改为检查 `kMinArticleFreeHeap = 24000` 与 `kMinArticleMaxAlloc = 18000`——既不会因已建立的会话占用而误报，又能覆盖 `raw.githubusercontent.com`（Fastly）忽略 2 KB MFL 扩展时 wolfSSL 按需分配的约 16.7 KB 连续 record 缓冲。
2. **流式解析 `index.json` 消除堆叠加**：
   - 用 256 字节栈缓冲的 `IndexReader` 直接从 `HalFile` 流式喂给 `deserializeJson(indexDoc, reader)`，消除了 wolfSSL 会话存活期间额外分配最多 32 KB `std::string indexText` 的峰值。
3. **显式先关文件再清理暂存目录**：
   - 在 `index.json` 解析代码块结束时立即调用 `indexFile.close()`，确保任何失败分支调用 `fail()` -> `Storage.removeDir(base)` 时不会有未关闭的 SdFat 文件句柄阻止目录删除。
4. **避免断网时的重复阻塞 DNS 查询**：
   - 当 `http.GET()` 返回 `status < 0` 时，先检查 `WiFi.status() != WL_CONNECTED`（直接归类为 `FetchFailure::Transfer`），避免在已断网状态下再次阻塞调用 `freeink::hostResolves`。
5. **流式限长下载**：
   - `fetchJson()` 在 `GET` 回调中收到 `HTTP 200` 才打开目标文件并逐块写入 SD 卡，同时校验 `Content-Length` 与累计字节数不超过上限（索引 32 KB / 文章 160 KB），非 200 响应立即中止；下载完成后检查 `responseComplete()` 与字节数完整性。

---

## 4. 改动文件清单

- `src/later/LaterReadingStore.cpp`：将 HTTPS 下载从 `esp_http_client`（mbedTLS）迁移至 `freeink::SecureHttpClient`（wolfSSL），实现 Keep-Alive 会话复用、`WifiPowerSaveGuard`、`IndexReader` 流式解析、文章循环 `max_alloc` 守护及诊断日志更新。
- `test/test_later_reading_ui.py`：更新同步实现契约断言，覆盖 `SecureHttpClient`、`WifiPowerSaveGuard`、`setFollowRedirects(0)`、`setReuse(true)` 及移除 `esp_http_client`。
- `docs/later-reading.md`：更新 HTTPS 客户端说明与同步日志诊断字段说明。

---

## 5. 验证结果

- **宿主机测试**：
  - `python3 test/test_later_reading_store.py`：通过（`LaterReading Store sync/persistence: OK`）。
  - `python3 test/test_later_reading_ui.py`：11/11 全部通过。
- **X3 固件编译**：
  - `pio run -e default`：**SUCCESS**（RAM 21.0%，Flash 85.0%）。
- **Xteink X3 实机验证**：
  - 刷入新编译的 X3 固件后，Wi-Fi 连接及 GitHub 稍后阅读文章同步已恢复正常。
