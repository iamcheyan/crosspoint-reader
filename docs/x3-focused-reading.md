# X3 focused reading interface — design and acceptance

This is the target design, not a claim of hardware verification. Reuse the existing catalog, EPUB engine, navigation and deep-sleep path. Do not add a second home screen, background sync or a clock timer.

## Layout

- No time or date in the reading interface. Keep the source date for sorting, not for display. Use black on white with thin rules, no decorative panels. Put Recent, Category, star (favorites), refresh (sync) and menu on one line. Indicate the current tab with an underline. The menu keeps files, library, fonts, network and settings reachable.
- Reserve the bottom band once. A typical 528 × 792 portrait layout has a 52 px navigation band, 704 px of content and a 36 px status band. Respect actual safe areas and font metrics, including larger text and rotation.
- With usable height H and minimum row height M (title, optional metadata and breathing room), use N = max(1, floor(H/M)). Row boundary i is top + floor(i × H/N), for i = 0…N. With M = 88, eight rows use 704 px. Never render a partial row. Distribute leftover pixels across rows; heights differ by at most one pixel. Vertically center the text block. Clip long titles with an ellipsis. Invert the selected row without moving it.
- A page starts at floor(selectedIndex/N) × N. Do not backfill a short last page, stretch its rows, or change capacity based on item count. Apply this to Recent, category lists, articles and Favorites. Empty lists have no phantom page. Keep navigation and drawing on the same grid.

## State and controls

- Replace permanent key diagrams with a context line. Left: count or active category, reading mode, sync stage/result or a short action hint. Right: page/total when meaningful and a battery icon. Only show a percentage when low, charging or off. Use an unread count only if backed by actual read state. Do not infer it from the number of articles.
- Open an article directly in its body. Keep translation, furigana, vocabulary, grammar, favorite and typography controls available in the reader. Keep return positions separate. Never connect just by focusing Sync. Default the confirmation to No. Keep the last valid offline catalog on failure.
- Normal use and Off are the two visible power states. Power key or inactivity (target default five minutes; preserve explicit preferences) saves progress, keeps content and replaces only the bottom band with white-on-black Off and a battery snapshot. No periodic updates. Use deep sleep, not a claim of electrical disconnection. If a lock mode is used, label it Locked, not Off. Never retain passwords, private entry screens or unsafe overlays. Keep existing protections during transfers, updates and critical battery shutdown.
- On wake restore the prior list, selection or reading view if still available. Prefer no splash. Missing or invalid saved state must fall back safely without a reboot loop.

## Acceptance

Check 0, 1, N−1, N, N+1 and multiple full pages, including a long title and larger fonts. Check that the last row ends at the rule, the next page starts at row one and Back restores focus. Compare pixels above the footer before and after power-off. Check battery contrast, cancel sync, open a book and wake, and test with an unavailable SD card. Emulator images verify layout only; physical partial refresh, ghosting, power draw and wake reliability require an X3.
