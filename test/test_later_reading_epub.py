#!/usr/bin/env python3
"""Host regression for the on-device stored-ZIP/EPUB generator."""

import json
import os
import pathlib
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
ARDUINOJSON = pathlib.Path(os.environ.get("ARDUINOJSON_SRC", ROOT / ".pio/libdeps/default/ArduinoJson/src"))

SAMPLE = {
    "schema_version": "1.0.0",
    "id": "sample",
    "category": "conversation",
    "date": "2026-12-16",
    "language": "ja",
    "title": {
        "segments": [{"text": "楽", "reading": "たの"}, {"text": "しい"}],
        "translations": {"zh-Hans": "快乐的", "en": "Happy"},
    },
    "summary": {"zh-Hans": "摘要", "en": "Summary"},
    "level": "N3",
    "translations": {"zh-Hans": "第一段译文\n第二段译文", "en": "First translation"},
    "paragraphs": [
        {
            "id": "p1",
            "sentences": [
                {
                    "id": "s1",
                    "segments": [{"text": "今日", "reading": "きょう"}, {"text": "は"}],
                    "translations": {"zh-Hans": "今天是", "en": "Today is"},
                }
            ],
        }
    ],
    "vocabulary": [
        {
            "id": "v1",
            "expression": "予定どおり",
            "reading": "よていどおり",
            "part_of_speech": ["adverb"],
            "meanings": {"zh-Hans": "按计划", "en": "as planned"},
        }
    ],
    "grammar": [
        {
            "id": "g1",
            "pattern": "〜てもいいですか",
            "explanation": {"zh-Hans": "请求许可", "en": "Ask permission"},
            "formation": {"zh-Hans": "动词て形", "en": "Verb te-form"},
            "examples": [
                {
                    "segments": [{"text": "少", "reading": "すこ"}, {"text": "し"}],
                    "translations": {"zh-Hans": "稍微", "en": "A little"},
                }
            ],
        }
    ],
    "metadata": {},
}


def build():
    with tempfile.TemporaryDirectory(prefix="later-epub-test-") as tmp:
        tmp_path = pathlib.Path(tmp)
        harness = ROOT / "test/later_reading/EpubTestMain.cpp"
        exe = tmp_path / "epub_harness"
        cmd = [
            os.environ.get("CXX", "g++"),
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-pedantic",
            f"-I{ROOT / 'test/later_reading/stubs'}",
            f"-I{ROOT / 'src/later'}",
            f"-I{ROOT / 'src'}",
            f"-I{ARDUINOJSON}",
            str(harness),
            str(ROOT / "src/later/LaterReadingEpub.cpp"),
            str(ROOT / "src/later/LaterReadingCore.cpp"),
            "-o",
            str(exe),
        ]
        subprocess.run(cmd, check=True)
        json_path = tmp_path / "sample.json"
        json_path.write_text(json.dumps(dict(SAMPLE, unused="x" * 145000), ensure_ascii=False), encoding="utf-8")
        subprocess.run([str(exe), tmp, str(json_path)], check=True)
        books = {p.stem: p for p in tmp_path.glob("*.epub")}
        assert set(books) == {"body", "body-ruby", "translation", "partial", "vocabulary", "grammar", "grammar-ja"}
        results = {}
        for name, path in books.items():
            raw = path.read_bytes()
            assert raw[:4] == b"PK\x03\x04"
            assert raw[30:38] == b"mimetype"
            # Stored, no extra field, known size: strict EPUB mimetype placement.
            assert raw[8:10] == b"\x00\x00" and raw[28:30] == b"\x00\x00"
            assert raw[38:58] == b"application/epub+zip"
            with zipfile.ZipFile(path) as archive:
                assert archive.testzip() is None
                assert archive.namelist()[0] == "mimetype"
                assert archive.getinfo("mimetype").compress_type == zipfile.ZIP_STORED
                for name_part in ("META-INF/container.xml", "OEBPS/content.opf", "OEBPS/toc.ncx", "OEBPS/text.xhtml"):
                    ET.fromstring(archive.read(name_part))
                    if name.startswith('body') and name_part.startswith('OEBPS/'):
                        text = archive.read(name_part).decode()
                        assert '楽しい' in text and '快乐的' not in text
                results[name] = archive.read("OEBPS/text.xhtml").decode("utf-8")
        assert '文法' in results['grammar-ja'] and 'Ask permission' in results['grammar-ja']
        assert '请求许可' not in results['grammar-ja'] and '稍微' not in results['grammar-ja']
        assert "<rt>" not in results["body"]
        assert "今日" in results["body"] and "第一段译文" not in results["body"]
        assert "<ruby>今日<rt>きょう</rt></ruby>" in results["body-ruby"]
        assert "第一段译文" in results["translation"] and "<p>第二段译文</p>" in results["translation"]
        assert "<p>前句</p><p>［此句缺少译文］</p><p>后句</p>" in results["partial"]
        assert "予定どおり" in results["vocabulary"] and "按计划" in results["vocabulary"]
        assert "〜てもいいですか" in results["grammar"] and "请求许可" in results["grammar"]
        assert "今日" not in results["vocabulary"]


if __name__ == "__main__":
    build()
    print("LaterReading EPUB generator: OK")
