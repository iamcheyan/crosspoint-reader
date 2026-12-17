"""The built-in CJK UI must leave room for TLS while drawing download progress."""
from pathlib import Path
import re
import unicodedata
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]


class CjkUiMemoryTest(unittest.TestCase):
    def test_translated_text_is_covered(self):
        import yaml
        for language, suffix in (("chinese-simplified", "sc"), ("japanese", "jp")):
            translations = yaml.safe_load((ROOT / "lib/I18n/translations" / f"{language}.yaml").read_text())
            needed = {ord(c) for key, value in translations.items()
                      if not key.startswith("_") or key == "_language_name"
                      for c in str(value) if unicodedata.category(c) not in ("Cf", "Cc")}
            for size in (8, 10, 12):
                with self.subTest(language=language, size=size):
                    text = (ROOT / f"lib/EpdFont/builtinFonts/cjk_ui_{suffix}_{size}.h").read_text()
                    body = text.split("EpdUnicodeInterval ", 1)[1].split("};", 1)[0]
                    ranges = [(int(a, 16), int(b, 16)) for a, b in re.findall(
                        r"\{\s*0x([0-9a-fA-F]+),\s*0x([0-9a-fA-F]+),", body)]
                    missing = {c for c in needed if not any(a <= c <= b for a, b in ranges)}
                    self.assertFalse(missing, "missing glyphs: " + "".join(chr(c) for c in sorted(missing)))

    def test_each_decompression_group_fits_the_c3_network_budget(self):
        source = ROOT / "lib/EpdFont/builtinFonts"
        for language in ("sc", "jp"):
            for size in (8, 10, 12):
                self.assertTrue((source / f"cjk_ui_{language}_{size}.h").is_file())
        for path in sorted(source.glob("cjk_ui_*_[0-9]*.h")):
            with self.subTest(face=path.name):
                text = path.read_text()
                body = re.search(r"static const EpdFontGroup \w+\[\] = \{(.*?)\n\};", text, re.S)
                self.assertIsNotNone(body)
                groups = [tuple(map(int, row)) for row in re.findall(
                    r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}", body[1])]
                self.assertTrue(groups)
                # EpdFontGroup: compressedOffset, compressedSize, uncompressedSize,
                # firstGlyphIndex, glyphCount. A redraw retains the hot group during TLS.
                self.assertLessEqual(max(g[2] for g in groups), 4096)
                bitmap = re.search(r"static const uint8_t \w+Bitmaps\[\d*\] = \{(.*?)\n\};", text, re.S)
                self.assertIsNotNone(bitmap)
                data = bytes(int(h, 16) for h in re.findall(r"0x([0-9A-Fa-f]{2})", bitmap[1]))
                for offset, size, expanded, first, count in groups:
                    self.assertEqual(len(zlib.decompress(data[offset:offset + size], -15)), expanded)


if __name__ == "__main__":
    unittest.main()
