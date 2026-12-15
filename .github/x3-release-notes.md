# Xteink X3 test firmware

This development build includes Chinese/Japanese UI fonts, automatic SD-card reading-font installation, and a multi-network SD `.env` file. Select a Wi-Fi network to try its configured password; a failed attempt opens manual password entry. It is provided for X3 owner testing only and has **not been fully validated on physical X3 hardware**.

For `.env` format and legacy `wifi.env` compatibility, see `docs/environment.md` at this release's source commit. Files can contain up to eight Wi-Fi entries and unrelated variables; they are read-only and contain plaintext passwords. This build does not start background connections from `.env`.

- Device target: Xteink X3 / ESP32-C3 (`gh_release_rc` application image)
- Installation: follow `INSTALL.md` and verify `SHA256SUMS` first
- Keep a verified backup and recovery path. Do not erase the device or write this app image at flash address zero.
- Chinese/Japanese UI and full reading-font download were exercised in an emulator. Physical Wi-Fi, SD, panel readability, full glyph coverage and OTA/reboot acceptance remain outstanding.
- Report the release tag, `BUILD.json`, symptoms and recovery steps with any issue. Do not include Wi-Fi credentials or private logs.
