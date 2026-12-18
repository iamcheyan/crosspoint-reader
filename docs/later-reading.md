# Later Reading (X3 fork)

Later Reading syncs the public JSON lessons from `iamcheyan/japanese-daily-reading`
onto the SD card and reads them through the existing EPUB reader. It is the
normal X3 startup screen; use the top menu icon to open the existing Home menu
for files, library, settings, and other features.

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
using them. No GitHub token or other credential is read or sent. HTTPS is
verified by the firmware HTTP client.

## Local data and offline behavior

- Current data lives under `/later-reading/generations/<generation>/`.
- A sync downloads and validates a complete new generation before replacing
  `/later-reading/current.txt`. Loading checks for interrupted replacements of
  the pointer and settings and restores validated `.bak` files. This is not a
  guarantee of power-loss atomicity on FAT. An uncertain pointer write leaves
  both generations in place. Old generations are not automatically deleted;
  allow space for each sync. A valid current pointer takes precedence over a bad backup.
- `/later-reading-sync.log` is overwritten when a sync starts. It records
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
omitted to give the list more room. On X3,
use Up/Down to move between the tab bar and rows. Confirm on a row opens it.
Back returns from a category to its category row or from a list to the tab bar.
Hold a direction to change tabs. The top menu icon opens the existing Home menu,
where files, library, settings, and other functions remain available.

- Recent: up to ten articles by source date. When returning from an older article, its row can replace the tenth entry for navigation.
- Categories: the first row shows all articles. Other rows open individual categories.
- Favorites: sorted by order of addition. Add or remove favorites in article details; the star tab icon has no text label and includes the current sort direction.
- Sync: the refresh tab icon has no text label. Switching tabs never starts Wi-Fi. Confirm on Sync opens a prompt with No selected. Only Yes starts Wi-Fi.

Confirm on Recent, Categories, or Favorites advances to the next tab. On the
Sync tab, Confirm opens the sync prompt; hold Confirm there to open Home. On
touch devices, tap the menu icon directly.
Hold Confirm for one second on Recent or Favorites to reverse the order. The
Recent indicator and compact star-arrow icon show the direction. Select the translation language in the reader menu
or More panel.

Opening an article shows body, translation, vocabulary, and grammar as separate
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

## Verification limits

Host tests cover configuration/path validation, filtering, HTML escaping, and
stored-ZIP/EPUB generation. The X3 firmware target builds, but real SD card,
Wi-Fi, e-ink input, and on-device heap measurements still require hardware
testing before release.
