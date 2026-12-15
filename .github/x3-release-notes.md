# Xteink X3 test firmware

This development build combines the Chinese/Japanese UI font memory bound with automatic SD-card reading-font installation. It is provided for X3 owner testing only and has **not been validated on physical X3 hardware**.

- Device target: Xteink X3 / ESP32-C3 (`gh_release_rc` application image)
- Installation: follow `INSTALL.md` and verify `SHA256SUMS` first
- Keep a verified backup and recovery path. Do not erase the device or write this app image at flash address zero.
- Chinese/Japanese UI and full reading-font download were exercised in an emulator. Physical Wi-Fi, SD, panel readability, full glyph coverage and OTA/reboot acceptance remain outstanding.
- Report the release tag, `BUILD.json`, symptoms and recovery steps with any issue. Do not include Wi-Fi credentials or private logs.
