# CrossPoint website

A static trilingual introduction to CrossPoint firmware for 阅星瞳 X3 / Xteink X3. The v5 page includes a proportionally drawn X3 mockup with an interactive Japanese reading UI, an Agent-managed four-step workflow diagram, configurable per-user reading repositories, SD-card `.env` setup, capability notes, and release links.

The device sample keeps its Japanese UI in every site language. Visitors can open any of eight sample articles, browse categories, and view a manual-sync status. The sample content is illustrative. English, Simplified Chinese, and Japanese copy switches locally and is saved in local storage; `?lang=en|zh|ja` selects an initial language. The `.env` Copy button has clipboard and fallback support.

## Files

- `index.html` — page structure and guide/release links.
- `styles.css` — warm paper, linen and sage palette; responsive layouts and X3 shell.
- `site.js` — translations and no-dependency device interactions.
- `assets/icons/` — existing site icon artwork.

## Local preview

```sh
python3 -m http.server 8000 --directory site
```

No external framework or font dependency is used. Never include real Wi-Fi passwords in the site or screenshots.
