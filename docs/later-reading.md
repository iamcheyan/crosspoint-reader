# Later Reading (X3 fork)

Later Reading syncs the public JSON lessons from `iamcheyan/japanese-daily-reading`
onto the SD card and reads them through the existing EPUB reader. It is the
normal X3 startup screen. The [focused reading design](x3-focused-reading.md)
describes the page grid, navigation, status bar and power states.

## Configuration

Optional keys can be placed in `/.env` on the SD card. Existing Wi-Fi keys in
that file are ignored by this feature.

```dotenv
LATER_READING_REPO=https://github.com/iamcheyan/japanese-daily-reading
LATER_READING_REF=main
```

Both keys are optional. Only a canonical `https://github.com/<owner>/<repo>`
URL is accepted. The firmware derives raw content URLs from that URL and
validates `articles/index.json` and every listed `articles/<id>.json` before
using them. No GitHub token or other credential is read or sent. Downloads use
the firmware's wolfSSL HTTPS client with keep-alive session reuse and redirects
disabled (matching the rest of the firmware, wolfSSL has no system CA bundle
wired up).

- On X3, the firmware starts on the Later Reading home/list rather than the
  legacy cover-and-menu home. Returning with Back from Settings and other
  top-level menus also returns to this Later Reading home. The legacy cover
  home remains available on other supported devices.

- Current data lives under `/later-reading/generations/<generation>/`.
- A sync downloads and validates a complete new generation before replacing
  `/later-reading/current.txt`. Loading checks for interrupted replacements of
  the pointer and settings and restores validated `.bak` files. This is not a
  guarantee of power-loss atomicity on FAT. An uncertain pointer write leaves
  both generations in place. Old generations are not automatically deleted;
  allow space for each sync. A validated backup takes precedence when both pointer
  files exist, because publication may have been interrupted. If the backup cannot
  be read but the current pointer is valid, articles remain readable and both files
  are preserved; synchronization stays blocked until the backup is resolved.
- `/later-reading-sync.log` is overwritten when a sync starts. Every line has
  a UTC timestamp to millisecond precision when the device clock is trusted,
  or an uptime-millisecond marker when wall-clock time is unavailable. It records
  human-readable sync stages, per-article progress, outcome, error category,
  connection diagnostics (TLS/socket codes and device clock when available),
  heap free/largest block, and catalog/UI counts. It does not contain URLs,
  article IDs, SSIDs, or credentials. The sync screen shows the active stage and
  download count, then keeps the success/failure summary and failure details on
  screen. Wi-Fi connection attempts and cancellation are recorded. If the card
  is unwritable, the log itself may be missing or incomplete. The visible count
  in the store result reflects filters before the UI reset. The following `ui:`
  line records the actual visible count, scope, whether a category filter is
  active, whether a resumed article is included, and whether settings saved.
- `/later-reading/state.json` persists favorites, selected scope/category,
  and furigana visibility, and the translation language (Chinese by default;
  English is also available). Existing state files default to Chinese. The sync count is derived from the active catalog.
  Unreadable or malformed settings block settings writes until a successful reload.
  Successful sync returns to Recent without changing favorites. Use Categories > All for the complete catalog.
- Generated EPUBs are stored in the active generation's `books-v2/` directory.

## Reading controls

Later Reading opens the local catalog without Wi-Fi and is the default X3 home
screen (a wake from an open book still resumes the reader). Its header title is
omitted to give the list more room. On X3, press the physical left/right side
screen left/right side buttons to cycle through the five top tabs. On the X3's
physical left-side key, short press moves left; the physical right-side key
moves right, with wraparound. Holding either key instead runs its configurable
action (Settings → Controls → Side buttons): left defaults to Favorites, right
opens the Sync page (holding again starts the check). Bottom buttons retain their previous list
navigation. A side-key short press is handled on release, so a long press never
switches tabs first. Up/Down move within the list; Confirm opens a row. Back
on a list returns to the tab band. Back again from the Recent tab stays on Later
Reading, which is the X3 home screen. Moving past the last row of a page shows
the next page from the first row; the final page keeps the same row heights.
The bottom bar shows the current count (not unread count), page and battery.
No time or source date is shown. A short list leaves unused slots empty.

On X3, hold the first physical bottom button for about 800 ms to return to the
Later Reading home screen. This gesture uses the physical button regardless of
remapping and replaces that button's ordinary hold or repeat action; its short
press is delivered after release. The shortcut is temporarily unavailable during
USB drive mode, button remapping, firmware updates and network or catalog screens
that own a transfer or require a restart on exit. Those screens keep their normal
Back behavior; finish or cancel their operation before using the shortcut.

- Recent: up to ten articles by source date. When returning from an older article, its row can replace the tenth entry for navigation.
- Categories: the first row shows all articles. Other rows open individual categories.
- Favorites: sorted by order of addition. Add or remove favorites in article details; the star tab icon has no text label and includes the current sort direction.
- Sync: the refresh tab shows the repository, branch, saved article count and last Wi-Fi name. Select **Check for updates** to start the Wi-Fi connection and sync directly, without a confirmation prompt. Switching to this tab alone does not start Wi-Fi.

Confirm on Recent, Categories, or Favorites advances to the next tab. On the
Sync tab, Confirm starts the check; hold Confirm to focus the menu tab.
Use Down and Confirm to open a menu item. The X3 menu provides files, library,
and settings; it does not navigate away to the previous Home screen. On touch
devices, the menu icon still opens the previous Home screen.
The left/right hold settings allow Do nothing, Favorites, Sync, or Menu
independently. A first Sync hold opens the page; holding again starts the check.
Recent indicator and compact star-arrow icon show the direction. Select the translation language in the reader menu
or More panel.

On X3, opening an article goes directly to its body. The reader menu and More
panel provide navigation between the body, translation, vocabulary and grammar,
as well as a favorite toggle. Back from the reader returns to the article list,
including after resuming a reader from sleep. The article views use separate
on-demand EPUBs. The body EPUB omits `<rt>` furigana while the toggle is off;
turning it on generates/opens a separate body EPUB with `<rt>`. Translations,
vocabulary, and grammar are not embedded in the body EPUB. In the reader menu,
body and translation can be switched directly, and furigana can be toggled in
the body. Each view keeps its own reading position; returning to the body
restores its saved position. Translation opens at its own saved position, not
at a matching paragraph. Sentence-based translations mark each missing sentence;
article-level translations are displayed as supplied and cannot be checked for
individual omissions. If no translation is available, the reader stays in
the body and reports the selected language is unavailable, even when an old translation cache exists.
Translation EPUBs and their reading positions are separate per language. Missing sentence
translations are marked; they do not silently fall back to English.

## Power and display on X3

Fresh X3 defaults use a five-minute inactivity timeout and short Power to turn
off. Existing saved timeouts and button mappings still apply. Off means ESP32
deep sleep. The last screen stays visible with a black strip and battery snapshot.
Keyboard, Wi-Fi selection, transfer server, plugin catalog and KOReader sign-in
screens are cleared first.
The list remembers the tab, sort and row in RTC memory for a deep-sleep wake,
not across a complete power loss. Normal reader progress still uses the SD card.
X3 article text uses monochrome rendering because a retained one-bit frame
cannot reproduce the gray edges of anti-aliased text. Ordinary books keep the
configured rendering. A matching image does not imply a hardware partial refresh.

## Verification limits

Host tests cover configuration/path validation, filtering, HTML escaping, and
stored-ZIP/EPUB generation. The X3 firmware target builds, but real SD card,
Wi-Fi, e-ink input, and on-device heap measurements still require hardware
testing before release.
