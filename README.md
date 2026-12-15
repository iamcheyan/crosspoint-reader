# CrossPoint Reader for Xteink X3

[English](#english) · [简体中文](#简体中文) · [日本語](#日本語)

> **Fork status:** this is an independent, Xteink X3-focused fork of CrossPoint Reader. Its primary branch is `main`. It is maintained as its own project and does not synchronise from the upstream project.

![CrossPoint Reader on Xteink X3](./docs/images/cover.jpg)

---

## English

### A focused reader for Xteink X3

CrossPoint Reader is open-source e-reader firmware maintained for the **Xteink X3**. The X3 uses an ESP32-C3 with 16 MB flash, about 320 KB RAM available to the platform, and no PSRAM. This fork prioritises readable EPUBs, dependable local storage, and features that fit those limits.

- Project site: <https://crosspoint.iamcheyan.com/>
- Releases: <https://github.com/iamcheyan/crosspoint-reader/releases>
- X3 firmware downloads and installation: [docs/x3-firmware-download.md](docs/x3-firmware-download.md)
- Source and issues: <https://github.com/iamcheyan/crosspoint-reader>

### What this fork supports

The exact feature set is defined by each release. Read the release notes for the firmware you install.

- EPUB 2/3, TXT, XTC/XTCH, and BMP reading.
- Local library, bookmarks, clippings, dictionary lookup, reading progress, and SD-card storage.
- Wi-Fi file transfer, WebDAV, Calibre wireless connection, OPDS, and OTA update workflows where supported by the release.
- Custom `.cpfont` families on the SD card, which are the appropriate format for the no-PSRAM X3.
- Simplified Chinese and Japanese UI translations in the source tree.

### CJK status

Chinese and Japanese translations are complete in source. The compact built-in CJK UI font and automatic download of full CJK reading fonts to the SD card are **under development**. They are not yet a verified device-release feature. Full reading fonts belong on the SD card rather than in the X3 firmware image.

### Install and build

Use a firmware release when one is available for your X3. For development, clone recursively and use the repository's PlatformIO environment:

```sh
git clone --recursive https://github.com/iamcheyan/crosspoint-reader.git
cd crosspoint-reader
.venv/bin/pio run -e default
```

The default build targets the ESP32-C3 X3 profile. Before flashing a physical device, confirm the board, serial port, recovery path, and the release or local commit being written.

Useful checks:

```sh
./bin/clang-format-fix -g
ctest --test-dir build/test --output-on-failure
ctest --test-dir build/unit-tests --output-on-failure
.venv/bin/pio run -e default
```

### Fonts and language

Install published font families from **Settings → Reader → Manage Fonts**, or copy `.cpfont` families to `/fonts/` or `/.fonts/` on the SD card. See [the SD-card font guide](docs/sd-card-fonts.md). The on-device font browser only offers families published in its manifest; it does not make the CJK auto-install workflow a released feature.

For SD-card `.env` configuration with up to eight Wi-Fi passwords, see [the environment guide](docs/environment.md) and [example](docs/env.example). Select a network to use its configured password; failed attempts open manual entry. The old `wifi.env` filename is supported when `.env` is absent. Keep these files private.

### Project direction

This is an independent fork. Work is evaluated for X3 compatibility, flash/RAM cost, legible reading, and maintainability. Changes must not assume PSRAM. The project does not pull or merge upstream changes as part of its maintenance workflow.

---

## 简体中文

### 为 Xteink X3 保持专注的阅读器

CrossPoint Reader 是面向 **Xteink X3** 维护的开源电子阅读器固件。X3 使用 ESP32-C3、16 MB Flash、约 320 KB 平台可用 RAM，且没有 PSRAM。本 fork 优先保证 EPUB 阅读、本地存储可靠性，以及符合这些硬件限制的功能。

- 项目网站：<https://crosspoint.iamcheyan.com/>
- 发布版本：<https://github.com/iamcheyan/crosspoint-reader/releases>
- X3 固件下载与安装说明：[docs/x3-firmware-download.md](docs/x3-firmware-download.md)
- 源码与问题追踪：<https://github.com/iamcheyan/crosspoint-reader>

### 当前能力

具体功能以你安装的每个发布版本为准，请先阅读对应 release notes。

- 支持 EPUB 2/3、TXT、XTC/XTCH 与 BMP。
- 本地图书馆、书签、摘录、词典查询、阅读进度和 SD 卡存储。
- 在对应发布版本支持时，提供 Wi-Fi 传书、WebDAV、Calibre 无线连接、OPDS 与 OTA 更新流程。
- X3 使用适合无 PSRAM 设备的 SD 卡 `.cpfont` 字体 family。
- 源码已含简体中文与日文 UI 翻译。

### 中日文字体状态

简体中文和日文翻译已在源码中完成。精简的 CJK 内置 UI 字体，以及将完整 CJK 阅读字体自动下载到 SD 卡的流程仍在**开发中**，尚不是已经过真机验证的正式发布功能。完整阅读字体应放在 SD 卡，而不是占用 X3 固件镜像空间。

### 安装与构建

有适用于 X3 的发布版本时，请优先使用它。开发构建请递归克隆仓库，并使用仓库虚拟环境中的 PlatformIO：

```sh
git clone --recursive https://github.com/iamcheyan/crosspoint-reader.git
cd crosspoint-reader
.venv/bin/pio run -e default
```

默认构建目标是 ESP32-C3 X3。向真实设备写入前，请确认板型、串口、恢复方式，以及即将写入的 release 或本地提交。

常用验证：

```sh
./bin/clang-format-fix -g
ctest --test-dir build/test --output-on-failure
ctest --test-dir build/unit-tests --output-on-failure
.venv/bin/pio run -e default
```

### 字体与语言

可在 **Settings → Reader → Manage Fonts** 下载 manifest 中当前已发布的字体，也可将 `.cpfont` family 复制到 SD 卡的 `/fonts/` 或 `/.fonts/`。请阅读 [SD 卡字体指南](docs/sd-card-fonts.md)。设备端字体浏览器只提供 manifest 已发布的字体，并不代表 CJK 自动安装已作为正式功能发布。

SD 卡根目录的 `.env` 可保存最多 8 组 Wi-Fi 密码，详见[配置说明](docs/environment.md)和[示例](docs/env.example)。选中网络后会使用对应密码，失败才打开手工输入；没有 `.env` 时兼容旧 `wifi.env`。文件含明文密码，请妥善保管。

### 项目方向

这是独立维护的 fork。所有改动都以 X3 兼容性、Flash/RAM 成本、阅读体验与长期可维护性为准，不得假设存在 PSRAM。本项目不再以同步或合并上游代码作为维护流程。

---

## 日本語

### Xteink X3 に集中したリーダー

CrossPoint Reader は、**Xteink X3** 向けに保守するオープンソースの電子書籍リーダー・ファームウェアです。X3 は ESP32-C3、16 MB フラッシュ、プラットフォームで利用できる約 320 KB RAM を搭載し、PSRAM はありません。この fork は EPUB の読みやすさ、ローカル保存の信頼性、そしてこの制約に収まる機能を優先します。

- プロジェクトサイト：<https://crosspoint.iamcheyan.com/>
- リリース：<https://github.com/iamcheyan/crosspoint-reader/releases>
- X3 ファームウェアのダウンロードと導入方法：[docs/x3-firmware-download.md](docs/x3-firmware-download.md)
- ソースと Issue：<https://github.com/iamcheyan/crosspoint-reader>

### 現在の機能

実際に利用できる機能は、インストールしたリリースごとに異なります。ご利用前にその版のリリースノートをご確認ください。

- EPUB 2/3、TXT、XTC/XTCH、BMP の読書。
- ローカルライブラリ、しおり、抜き書き、辞書検索、読書位置、SD カード保存。
- そのリリースで対応する Wi-Fi 転送、WebDAV、Calibre 無線接続、OPDS、OTA 更新。
- PSRAM のない X3 に適した SD カード上の `.cpfont` family。
- ソースに含まれる簡体字中国語と日本語の UI 翻訳。

### CJK フォントの状況

簡体字中国語と日本語の翻訳はソースにあります。小さな CJK UI 用内蔵フォントと、本文用 CJK フォントを SD カードへ自動導入する機能は**開発中**です。実機で検証済みの正式リリース機能ではありません。本文用フォントは X3 のファームウェア領域ではなく SD カードに置く設計です。

### インストールとビルド

X3 向けのリリースがある場合は、まずそれを使ってください。開発ビルドではサブモジュールを含めて clone し、リポジトリの PlatformIO 環境を使います。

```sh
git clone --recursive https://github.com/iamcheyan/crosspoint-reader.git
cd crosspoint-reader
.venv/bin/pio run -e default
```

デフォルトのビルド対象は ESP32-C3 X3 です。実機へ書き込む前に、ボード、シリアルポート、復旧手段、書き込む release または commit を確認してください。

主な検証コマンド：

```sh
./bin/clang-format-fix -g
ctest --test-dir build/test --output-on-failure
ctest --test-dir build/unit-tests --output-on-failure
.venv/bin/pio run -e default
```

### フォントと言語

**Settings → Reader → Manage Fonts** から manifest に公開済みの font family をダウンロードするか、`.cpfont` family を SD カードの `/fonts/` または `/.fonts/` にコピーします。詳しくは [SD カードフォントガイド](docs/sd-card-fonts.md) をご覧ください。端末の font browser は manifest に公開済みの family だけを扱います。CJK 自動導入機能が正式リリース済みという意味ではありません。

SD カードのルートに置く `.env` には最大 8 件の Wi-Fi パスワードを設定できます。[設定ガイド](docs/environment.md)と[例](docs/env.example)を参照してください。ネットワークを選ぶと設定済みパスワードで接続し、失敗時は手動入力に進みます。`.env` がない場合は従来の `wifi.env` にも対応します。平文パスワードを含むため公開しないでください。

### プロジェクト方針

これは独立して保守する fork です。変更は X3 互換性、Flash/RAM コスト、読書体験、長期保守性で判断し、PSRAM を前提にしません。このプロジェクトは今後、上流コードの同期・マージを保守フローに含めません。
