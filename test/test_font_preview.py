"""Real .cpfont glyphs must produce bounded, deterministic bitmap previews."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/font_preview.py"


class FontPreviewTest(unittest.TestCase):
    def module(self):
        self.assertTrue(SCRIPT.is_file(), "Missing preview renderer for actual .cpfont glyphs")
        spec = importlib.util.spec_from_file_location("font_preview", SCRIPT)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def font(self):
        header = struct.pack("<8sHHB19x", b"CPFONT\0\0", 4, 1, 1)
        toc = struct.pack("<B3xIIBhhHHBBBII", 0, 1, 1, 4, 2, 0, 0, 0, 0, 0, 0, 64, 0)
        interval = struct.pack("<III", ord("A"), ord("A"), 0)
        glyph = struct.pack("<BBHhhH2xI", 2, 2, 32, 0, 2, 1, 0)
        return header + toc + interval + glyph + bytes([0xC3])

    def test_renders_actual_bitmap_not_a_substitute_font(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "Test_12.cpfont"
            output = Path(directory) / "preview.bmp"
            font.write_bytes(self.font())
            module.render_preview(font, output, "A", width=32, height=24)
            data = output.read_bytes()
            self.assertEqual(data[:2], b"BM")
            self.assertEqual(struct.unpack_from("<ii", data, 18), (32, 24))
            self.assertEqual(struct.unpack_from("<H", data, 28)[0], 1)
            self.assertEqual(sum(x.bit_count() for x in data[62:]), 2)
            first = data
            module.render_preview(font, output, "A", width=32, height=24)
            self.assertEqual(output.read_bytes(), first)

    def test_rejects_missing_sample_glyph(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "Test.cpfont"
            font.write_bytes(self.font())
            with self.assertRaisesRegex(ValueError, "glyph"):
                module.render_preview(font, Path(directory) / "bad.bmp", "B")

    def test_catalog_validation_checks_every_style_and_glyph(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "Test.cpfont"
            font.write_bytes(self.font())
            self.assertEqual(module.validate_cpfont(font), ["regular"])
            damaged = bytearray(self.font())
            struct.pack_into("<I", damaged, 40, 65537)
            font.write_bytes(damaged)
            with self.assertRaisesRegex(ValueError, "count"):
                module.validate_cpfont(font)
            damaged = bytearray(self.font())
            struct.pack_into("<I", damaged, 64 + 12 + 12, 100)
            font.write_bytes(damaged)
            with self.assertRaisesRegex(ValueError, "bitmap"):
                module.validate_cpfont(font)

    def test_catalog_validation_rejects_interval_gaps_and_overlap(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "Test.cpfont"
            damaged = bytearray(self.font())
            struct.pack_into("<I", damaged, 72, 1)
            font.write_bytes(damaged)
            with self.assertRaisesRegex(ValueError, "interval"):
                module.validate_cpfont(font)

    def test_rejects_overlapping_style_sections(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "Test.cpfont"
            source = self.font()
            header = bytearray(source[:32])
            header[12] = 2
            toc = bytearray(source[32:64])
            struct.pack_into("<I", toc, 24, 96)
            second = bytearray(toc)
            second[0] = 1
            font.write_bytes(header + toc + second + source[64:])
            with self.assertRaisesRegex(ValueError, "overlap"):
                module.validate_cpfont(font)

    def test_rejects_unexpected_shaping_sections_in_this_catalog(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "Test.cpfont"
            data = bytearray(self.font())
            struct.pack_into("<I", data, 60, len(data) - 1)
            font.write_bytes(data)
            with self.assertRaisesRegex(ValueError, "shaping"):
                module.validate_cpfont(font)

    def test_rejects_bad_font_header(self):
        module = self.module()
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory) / "bad.cpfont"
            font.write_bytes(b"not a font")
            with self.assertRaises(ValueError):
                module.render_preview(font, Path(directory) / "bad.bmp", "A")


if __name__ == "__main__":
    unittest.main()
