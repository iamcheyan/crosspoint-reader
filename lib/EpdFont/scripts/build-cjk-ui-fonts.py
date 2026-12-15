#!/usr/bin/env python3
"""Generate the compact built-in CJK UI fallback faces from translation strings."""

from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import urllib.request
from pathlib import Path

import yaml
import freetype

ROOT = Path(__file__).resolve().parents[3]
FONT_DIR = ROOT / "lib/EpdFont/builtinFonts"
SOURCE_DIR = ROOT / "lib/EpdFont/fontsrc/cjk-ui"
CONVERTER = ROOT / "lib/EpdFont/scripts/fontconvert.py"
TRANSLATIONS = ROOT / "lib/I18n/translations"

SOURCES = {
    "sc": {
        "yaml": "chinese-simplified.yaml",
        "filename": "NotoSansCJKsc-Regular.otf",
        "url": "https://raw.githubusercontent.com/notofonts/noto-cjk/165c01b46ea533872e002e0785ff17e44f6d97d8/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf",
        "sha256": "2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b",
    },
    "jp": {
        "yaml": "japanese.yaml",
        "filename": "NotoSansCJKjp-Regular.otf",
        "url": "https://raw.githubusercontent.com/notofonts/noto-cjk/165c01b46ea533872e002e0785ff17e44f6d97d8/Sans/OTF/Japanese/NotoSansCJKjp-Regular.otf",
        "sha256": "68a3fc98800b2a27b371f2fb79991daf3633bd89309d4ffaa6946fd587f375b5",
    },
}


def source_font(spec: dict[str, str]) -> Path:
    SOURCE_DIR.mkdir(parents=True, exist_ok=True)
    path = SOURCE_DIR / spec["filename"]
    if not path.exists():
        print(f"Downloading {path.name}", file=sys.stderr)
        urllib.request.urlretrieve(spec["url"], path)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if digest != spec["sha256"]:
        path.unlink(missing_ok=True)
        raise SystemExit(f"Unexpected SHA-256 for {path.name}: {digest}")
    return path


def intervals_for_translation(path: Path) -> list[tuple[int, int]]:
    data = yaml.safe_load(path.read_text(encoding="utf-8"))
    codepoints = {
        ord(character)
        for key, value in data.items()
        if not key.startswith("_") or key == "_language_name"
        for character in str(value)
    }
    intervals: list[tuple[int, int]] = []
    for codepoint in sorted(codepoints):
        if intervals and codepoint <= intervals[-1][1] + 1:
            intervals[-1] = (intervals[-1][0], max(intervals[-1][1], codepoint))
        else:
            intervals.append((codepoint, codepoint))
    return intervals


def generate(language: str, spec: dict[str, str]) -> list[str]:
    font_path = source_font(spec)
    intervals = intervals_for_translation(TRANSLATIONS / spec["yaml"])
    generated = []
    for size in (8, 10, 12):
        name = f"cjk_ui_{language}_{size}"
        output = FONT_DIR / f"{name}.h"
        command = [
            sys.executable,
            CONVERTER.name,
            name,
            str(size),
            os.path.relpath(font_path, CONVERTER.parent),
            "--2bit",
            "--compress",
            # A redraw during HTTPS must not retain a 30–65 KB CJK hot group.
            "--group-max-bytes", "4096",
            "--force-autohint",
        ]
        for start, end in intervals:
            command.extend(("--additional-intervals", f"0x{start:X},0x{end:X}"))
        temporary = output.with_suffix(output.suffix + ".tmp")
        try:
            with temporary.open("w", encoding="utf-8") as stream:
                subprocess.run(command, cwd=CONVERTER.parent, stdout=stream, check=True)
            temporary.replace(output)
        finally:
            temporary.unlink(missing_ok=True)
        generated.append(output.name)
    return generated


def main() -> None:
    if freetype.version() != (2, 13, 2):
        raise RuntimeError(f"Font generation requires FreeType 2.13.2; found {freetype.version()}")
    generated = []
    for language, spec in SOURCES.items():
        generated.extend(generate(language, spec))
    aggregate = FONT_DIR / "cjk_ui_all.h"
    aggregate.write_text(
        "#pragma once\n\n" + "".join(f"#include <builtinFonts/{name}>\n" for name in generated),
        encoding="utf-8",
    )
    print(f"Generated {len(generated)} CJK UI faces in {FONT_DIR}")


if __name__ == "__main__":
    main()
