# Xteink X3 test firmware

This test release combines the Later Reading home-screen update with the focused-reading layout and X3 power behavior. Later Reading is the default X3 home destination; use its menu tab to open files, library and settings. The Sync page shows the configured repository, branch, saved article count and last Wi-Fi name. Checking for updates starts Wi-Fi without an extra confirmation. While reading a Later Reading article body or translation, use the reader menu or More panel to add or remove its favorite. Waking from an open book continues to resume the reader.

For fresh X3 settings, short Power turns off the reader and the inactivity timeout defaults to five minutes. Existing saved timeouts and button mappings take priority. Later Reading restores its tab, sort and row selection across deep sleep. Article reading uses the X3 status bar and monochrome text. Screens that can contain credentials or setup codes are cleared before a retained sleep frame is shown. Bluetooth Page Turner is disabled in X3 builds to reclaim static RAM and Flash.

It is provided for X3 owner testing only and has **not been flashed or accepted on physical X3 hardware**. Host Later Reading tests and the X3 default/RC builds pass. Simulator visual and button-input acceptance remain unverified.

For `.env` format and legacy `wifi.env` compatibility, see `docs/environment.md` at this release's source commit. Files can contain up to eight Wi-Fi entries and unrelated variables; they are read-only and contain plaintext passwords. This build does not start background connections from `.env`.

- Device target: Xteink X3 / ESP32-C3 (`gh_release_rc` application image)
- Installation: follow `INSTALL.md` and verify `SHA256SUMS` first
- Keep a verified backup and recovery path. Do not erase the device or write this app image at flash address zero.
- Physical Wi-Fi, SD, panel readability, sleep/wake, full glyph coverage and OTA/reboot acceptance remain outstanding.
- Report the release tag, `BUILD.json`, symptoms and recovery steps with any issue. Do not include Wi-Fi credentials or private logs.
