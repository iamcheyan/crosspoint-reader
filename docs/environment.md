# SD-card environment configuration

Copy [env.example](env.example) to the SD card root as **`.env`**. The leading
dot is part of the filename; do not save it as `.env.txt`. Finder hides dotfiles
by default on macOS; press Command-Shift-period to show them.

## Remember multiple Wi-Fi passwords

```dotenv
WIFI_SSID_1=your-home-network
WIFI_PASSWORD_1=your-home-password
WIFI_SSID_2=your-other-network
WIFI_PASSWORD_2=your-other-password
```

Use up to eight pairs, numbered `1` through `8`. Gaps and a different line order
are allowed. Each network must have exactly one SSID and one password; do not
repeat the same SSID under another number. The numbers identify entries, not a
background retry order. Xteink X3 requires a compatible 2.4 GHz network.

Open **Settings → Wi-Fi Networks**, let scanning finish, and select a network.
If its SSID matches a configured entry exactly, the reader tries that password
without opening the keyboard. On connection failure or timeout, the keyboard
opens for a manual replacement. Cancelling returns to the network list; another
failed manual attempt shows the normal error instead of reopening the keyboard
in a loop. Hidden networks use the same lookup after entering their SSID.

The environment file does **not** start background connections or an automatic
round-robin when opening this screen. Existing device-saved auto-connect behavior
in other network flows is unchanged. For a manually selected network, the file
entry takes precedence over the device-saved password. Without a matching entry,
the existing saved-password/manual-entry flow applies.

The firmware does not rewrite `.env` or automatically import its entries into
`/.crosspoint/wifi.json`. A successful manual replacement offers the existing
save-password prompt for that device-managed store. Update `.env` yourself if
its password was wrong; until then, a matching file entry still takes precedence
when you select that network. Reopen Wi-Fi Networks after editing the file.

## Format and other settings

- The entire file is limited to 4096 bytes. Use UTF-8; a UTF-8 BOM and LF/CRLF
  line endings are accepted.
- Keys use letters, digits and underscores, and must not start with a digit.
  Use `KEY=value`, with no spaces around `=`. Blank lines and full-line `#`
  comments are allowed, including indented comments.
- Values are literal. Do not add quotes, escapes or trailing comments. `#`, `=`
  and spaces inside a password are retained; `$NAME` is not expanded.
- SSIDs must contain 1–32 bytes. Passwords must contain 8–64 bytes, or be empty
  for an open network. Limits apply to UTF-8 bytes, not displayed characters.
- Other well-formed variables may coexist but are currently ignored. They do
  not set system environment variables or activate future settings yet.
- Missing pairs, duplicate Wi-Fi keys/SSIDs, invalid indices or malformed lines
  reject the whole Wi-Fi configuration; no partial list is used. Normal saved
  credentials and manual selection remain available.

## Compatibility and privacy

When `.env` is absent, the reader also accepts the old **`wifi.env`** filename.
The original single `WIFI_SSID` / `WIFI_PASSWORD` pair remains supported. Do not
mix that unnumbered format with numbered pairs. If `.env` exists but is empty,
unreadable, oversized or invalid, the reader does not fall back to `wifi.env`.
This avoids connecting with a stale second file unexpectedly.

Both files contain plaintext passwords. Do not publish them or include them in
screenshots, logs or issue reports. Keep backups private. Removing the file also
removes those file-provided passwords from future Wi-Fi selection sessions;
it does not erase credentials you explicitly saved using the reader's UI.
