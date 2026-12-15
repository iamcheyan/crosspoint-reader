These generated fonts keep the licenses of their source fonts.
The licenses and copyright notices are in `licenses/fonts.txt` at the repository root.
Keep those notices with font copies that you distribute.

The built-in Simplified Chinese and Japanese UI subsets are generated from the
shipped translations with `scripts/build-cjk-ui-fonts.py`. Install the pinned
host requirements from `scripts/requirements.txt`, then run the script from the
repository root. It downloads the pinned Noto Sans CJK sources and verifies
their SHA-256 before generating the headers; it also checks for FreeType
2.13.2 because rasterization depends on that version. The subset only covers
translated UI text and language names; complete reading families are separate
SD-card `.cpfont` downloads.
