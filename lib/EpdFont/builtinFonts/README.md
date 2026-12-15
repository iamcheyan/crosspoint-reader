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

CJK UI faces use `--group-max-bytes 4096`: the decompressor retains a hot
compression group across redraws, including download progress redraws while
TLS is active. Smaller groups bound that allocation to 4 KB instead of up to
64 KB. This slightly increases flash usage but does not change glyph coverage,
metrics, or the SD font format. `test/test_cjk_ui_memory.py` checks all six
faces against this budget and verifies each raw DEFLATE stream.
