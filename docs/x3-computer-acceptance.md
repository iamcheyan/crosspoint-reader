# Xteink X3 computer-based acceptance checks

These checks run on a development computer without a reader. They cover translation generation, host regressions, and firmware compilation. They do not emulate the X3 display, SD card, or Wi-Fi radio.

From the repository root, with the project virtual environment installed:

```sh
python3 scripts/gen_i18n.py lib/I18n/translations lib/I18n/
```

Confirm the generated summary lists `简体中文` (`ZH`, `zh-Hans`) and `日本語` (`JA`, `ja`) with 683 owned strings and zero fallback strings each. Generated I18n outputs are ignored build artifacts; commit the YAML sources only.

```sh
.venv/bin/pio run -e default -t unit-tests
```

The native suite includes `WifiEnvParser`. It checks the accepted literal key/value format, CRLF input, comments, and rejection of malformed credentials.

```sh
.venv/bin/pio run -e default
```

This compiles the default ESP32-C3 firmware. It does not flash a connected board. Check the reported RAM and flash usage and retain `.pio/build/default/firmware.factory.bin` as the local factory image when needed.

## X3 simulator checks

A full Xteink X3 simulator is available from [serialx/eink-qemu](https://github.com/serialx/eink-qemu). Its CLI boots a PlatformIO build directory on an emulated ESP32-C3/X3, models the e-paper panel and FAT32 SD card, accepts button presses, saves screenshots and logs, and can copy files onto the emulated card. It is a firmware-level check, beyond native host tests or the browser UI, but it does not replace checks on the physical reader.

After installing the Linux x86_64 CLI release, run this from the repository root (adjust `EINK_QEMU` if the CLI is elsewhere):

```sh
EINK_QEMU=/path/to/eink-qemu
"$EINK_QEMU" run .pio/build/default --machine x3 --sd-size 2050 \\
  --out /tmp/crosspoint-x3 --ready-timeout 180 \\
  ready shot:home heap:home
```

`ready` waits for CrossPoint's Home screen and memory report. The output directory contains the run log, screenshots, heap report, and an HTML report. A book can be copied to the simulated SD card before boot and opened with the sequence documented by `eink-qemu run --help`; `--put HOST=/fonts` or `--put HOST=/plugins` similarly stages test files. The emulator uses a fresh copy of the SD image for each run unless instructed otherwise.

For a GUI session, use `--gui --sleep on`; for repeatable automated checks, omit the GUI and use named steps such as `press:down`, `wait-screen`, `wait-log:Page render`, `shot:reader`. QEMU's `--wifi` option provides a virtual network, but a successful Wi-Fi association and the real X3 radio behavior still need separate validation. Do not pass real Wi-Fi passwords in command lines or commit them in test files.

## What the simulator has verified for this build

The current `.pio/build/default` firmware booted to Home in `serialx/eink-qemu` on the X3 machine profile. The simulator accepted button input and rendered Settings → System → Language. The compiled language picker contains both `日本語` and `简体中文`; this build therefore exposes the new translations through the existing language-selection infrastructure. After selecting Simplified Chinese, the home/settings text rendered as missing-glyph boxes without a CJK font installed on the simulated SD card. That is consistent with the X3's built-in UI font coverage: stage a compatible CJK `.cpfont` family (including UI sizes 8, 10, and 12), select it as the reader font while menus are still in English, keep UI Font at Default, and then select Chinese or Japanese. A screenshot after that sequence is the appropriate simulator check for the SD-card font fallback.

The emulator models SD storage, so it can check SD discovery and file-backed font/plugin paths when the relevant files are staged with `--put`. It does not run a real browser against the firmware's File Transfer server; browser plugin JavaScript and web presentation need a browser check. Wi-Fi-dependent downloads and `wifi.env` association should be treated as unverified until a configured virtual access point and a successful connection attempt are demonstrated (or tested on an X3).

## Host checks and physical-device boundary

The native suite exercises parsers and firmware-independent code; it does not emulate the rendered UI or X3 hardware. The X3 simulator executes the built firmware and is suitable for boot, navigation, screen rendering, heap, and SD-image checks. Physical hardware is still needed to establish behavior that depends on the actual panel, electrical peripherals, radio, power characteristics, or production SD card.

The native suite includes `WifiEnvParser` and a production-method selection harness, covering numbered multi-network entries, unrelated variables, file precedence, selected-network lookup, and password failure/timeout fallback. It does not prove real radio association. For a device check, place the example-formatted `.env` at the SD root, open Wi-Fi selection, select each configured network, and confirm it connects without a password prompt. Repeat with a deliberately incorrect test password: the keyboard should open after failure, allow cancellation, and use a manual replacement without a retry loop. Check that unrelated variables and the original file remain unchanged. Do not use or publish real credentials in shared evidence.
