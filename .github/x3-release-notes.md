# Xteink X3 test firmware

This test release includes Chinese/Japanese UI fonts, automatic SD-card reading-font installation, a multi-network SD `.env` file, and the updated Later Reading home screen. Later Reading is the default X3 home destination; its title is removed, Favorites and Sync use unlabeled bitmap icons, and the top menu opens the existing files/library/settings home. Sync still requires an explicit Yes confirmation before connecting to Wi-Fi. Waking from an open book continues to resume the reader.

It is provided for X3 owner testing only and has **not been flashed or accepted on physical X3 hardware**. Automated Later Reading tests and the local X3 default-target build pass. Simulator visual and button-input acceptance remain unverified.

For `.env` format and legacy `wifi.env` compatibility, see `docs/environment.md` at this release's source commit. Files can contain up to eight Wi-Fi entries and unrelated variables; they are read-only and contain plaintext passwords. This build does not start background connections from `.env`.

- Device target: Xteink X3 / ESP32-C3 (`gh_release_rc` application image)
- Installation: follow `INSTALL.md` and verify `SHA256SUMS` first
- Keep a verified backup and recovery path. Do not erase the device or write this app image at flash address zero.
- Physical Wi-Fi, SD, panel readability, full glyph coverage and OTA/reboot acceptance remain outstanding.
- Report the release tag, `BUILD.json`, symptoms and recovery steps with any issue. Do not include Wi-Fi credentials or private logs.
