#!/usr/bin/env python3
"""Render a tiny one-bit sample using the actual v4 .cpfont glyph bitmaps."""
import argparse
from pathlib import Path
import struct

SAMPLES = {
    "chinese": "山川日月，花草星空。\n一杯清茶，一段故事。0123456789",
    "japanese": "春の風と、本の時間。\n物語を読もう。0123456789",
    "latin": "The quick brown fox\njumps over the lazy dog.\n0123456789",
}
WIDTH = 384
HEIGHT = 128


class Cpfont:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        if len(self.data) < 64 or self.data[:8] != b"CPFONT\0\0":
            raise ValueError("Invalid .cpfont header")
        _, version, flags, count = struct.unpack_from("<8sHHB", self.data)
        if version != 4 or flags != 1 or not 1 <= count <= 4:
            raise ValueError("Unsupported .cpfont format")
        regular = None
        for index in range(count):
            if 32 + (index + 1) * 32 > len(self.data):
                raise ValueError("Truncated .cpfont style table")
            record = struct.unpack_from("<B3xIIBhhHHBBBII", self.data, 32 + index * 32)
            if record[0] == 0:
                regular = record
        if regular is None:
            raise ValueError("Missing regular style")
        (_, intervals, glyphs, self.line_height, self.ascender, _, kern_l, kern_r,
         classes_l, classes_r, ligatures, offset, _) = regular
        if intervals > 4096 or not self.line_height:
            raise ValueError("Invalid .cpfont coverage or line height")
        self.glyph_offset = offset + intervals * 12
        self.bitmap_offset = (self.glyph_offset + glyphs * 16 + (kern_l + kern_r) * 3
                              + classes_l * classes_r + ligatures * 8)
        if offset < 32 + count * 32 or self.bitmap_offset > len(self.data):
            raise ValueError("Truncated .cpfont data")
        self.glyph_count = glyphs
        self.intervals = [struct.unpack_from("<III", self.data, offset + i * 12)
                          for i in range(intervals)]
        for first, last, start in self.intervals:
            if first > last or start + last - first >= glyphs:
                raise ValueError("Invalid .cpfont interval")

    def glyph(self, character):
        cp = ord(character)
        for first, last, start in self.intervals:
            if first <= cp <= last:
                index = start + cp - first
                width, height, advance, left, top, length, offset = struct.unpack_from(
                    "<BBHhhH2xI", self.data, self.glyph_offset + index * 16)
                begin = self.bitmap_offset + offset
                if length != (width * height + 3) // 4 or begin + length > len(self.data):
                    raise ValueError("Invalid .cpfont glyph bitmap")
                return width, height, advance / 16, left, top, self.data[begin:begin + length]
        raise ValueError(f"Missing sample glyph U+{cp:04X}")


def validate_cpfont(path):
    """Check all styles against the device's v4 limits before publication."""
    data = Path(path).read_bytes()
    if len(data) < 64 or data[:8] != b"CPFONT\0\0":
        raise ValueError("Invalid .cpfont header")
    _, version, flags, count = struct.unpack_from("<8sHHB", data)
    if version != 4 or flags != 1 or not 1 <= count <= 4:
        raise ValueError("Unsupported .cpfont format")
    table_end = 32 + count * 32
    if table_end > len(data):
        raise ValueError("Truncated style table")
    styles = []
    sections = []
    for index in range(count):
        record = struct.unpack_from("<B3xIIBhhHHBBBII", data, 32 + index * 32)
        (style_id, intervals, glyphs, line_height, _asc, _desc, kern_l, kern_r,
         classes_l, classes_r, ligatures, offset, shaping) = record
        if style_id > 3 or style_id in styles:
            raise ValueError("Invalid style identity")
        if not line_height or intervals > 4096 or glyphs > 65536 or kern_l > 4096 or kern_r > 4096:
            raise ValueError("Invalid .cpfont count")
        glyph_offset = offset + intervals * 12
        bitmap_offset = (glyph_offset + glyphs * 16 + (kern_l + kern_r) * 3
                         + classes_l * classes_r + ligatures * 8)
        if offset < table_end or bitmap_offset > len(data):
            raise ValueError("Truncated .cpfont data")
        # This Chinese/Japanese/Latin catalog does not ship layout-font blobs.
        if shaping:
            raise ValueError("Unexpected shaping section in this catalog")
        expected, previous = 0, -1
        for number in range(intervals):
            first, last, start = struct.unpack_from("<III", data, offset + number * 12)
            if first > last or last > 0x10FFFF or first <= previous or start != expected:
                raise ValueError("Invalid .cpfont interval layout")
            expected += last - first + 1
            if expected > glyphs:
                raise ValueError("Invalid .cpfont interval count")
            previous = last
        if expected != glyphs:
            raise ValueError("Invalid .cpfont interval glyph count")
        data_end = bitmap_offset
        for number in range(glyphs):
            width, height, _advance, _left, _top, length, bitmap = struct.unpack_from(
                "<BBHhhH2xI", data, glyph_offset + number * 16)
            if length != (width * height + 3) // 4 or bitmap_offset + bitmap + length > len(data):
                raise ValueError("Invalid .cpfont glyph bitmap")
            data_end = max(data_end, bitmap_offset + bitmap + length)
        sections.append((offset, data_end))
        styles.append(style_id)
    sections.sort()
    if any(previous[1] > current[0] for previous, current in zip(sections, sections[1:])):
        raise ValueError("Invalid overlapping style sections")
    return [("regular", "bold", "italic", "bolditalic")[style] for style in styles]


def render_preview(font_path, output_path, text, *, width=WIDTH, height=HEIGHT):
    if not 16 <= width <= WIDTH or not 16 <= height <= HEIGHT:
        raise ValueError("Preview dimensions exceed the device budget")
    font = Cpfont(font_path)
    stride = ((width + 31) // 32) * 4
    pixels = bytearray(stride * height)
    x = 8.0
    baseline = font.ascender + 8
    for character in text:
        if character == "\n":
            x = 8.0
            baseline += font.line_height + 4
            continue
        glyph_w, glyph_h, advance, left, top, bitmap = font.glyph(character)
        if x + max(advance, left + glyph_w) > width - 8:
            x = 8.0
            baseline += font.line_height + 4
        if baseline - top + glyph_h > height - 4:
            raise ValueError("Sample does not fit in the preview")
        for row in range(glyph_h):
            for col in range(glyph_w):
                index = row * glyph_w + col
                coverage = (bitmap[index // 4] >> (6 - (index % 4) * 2)) & 3
                px, py = round(x) + left + col, baseline - top + row
                if coverage >= 2 and 0 <= px < width and 0 <= py < height:
                    pixels[(height - 1 - py) * stride + px // 8] |= 1 << (7 - px % 8)
        x += advance
    offset = 62
    header = struct.pack("<2sIHHI", b"BM", offset + len(pixels), 0, 0, offset)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 1, 0, len(pixels), 2835, 2835, 2, 2)
    # Palette index zero is white; index one is black.
    palette = bytes((255, 255, 255, 0, 0, 0, 0, 0))
    output = Path(output_path)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(header + info + palette + pixels)
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--language", choices=SAMPLES, default="latin")
    args = parser.parse_args()
    render_preview(args.font, args.output, SAMPLES[args.language])


if __name__ == "__main__":
    main()
