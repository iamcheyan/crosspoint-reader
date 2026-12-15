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

## Limits and device checks

There is no complete Xteink X3 simulator in this repository. The host suite exercises native code and parsers, not the rendered language picker, e-paper refresh, SD-card font loading, or Wi-Fi association. Those require an X3 device.

On a device, install a CJK SD-card font and select it as the reader font while the interface is still in English; keep UI Font set to Default, then select Simplified Chinese or Japanese. To verify `wifi.env`, place the example-formatted file at the SD-card root, open Wi-Fi selection, and confirm the configured network is attempted before the saved/manual fallback. Remove the plaintext password file afterward. These hardware steps were not run as part of computer-based checks.
