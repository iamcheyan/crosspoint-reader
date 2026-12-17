#!/usr/bin/env python3
"""Host regression for generation commit, failure retention, and persisted state."""

import os
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
ARDUINOJSON = ROOT / ".pio/libdeps/default/ArduinoJson/src"

SAMPLE = {
    "schema_version": "1.0.0",
    "id": "sample",
    "category": "news",
    "date": "2026-12-16",
    "language": "ja",
    "title": "Old title",
    "summary": {"zh-Hans": "摘要"},
    "paragraphs": [
        {"id": "p1", "sentences": [
            {"id": "s1", "segments": [{"text": "本文"}]},
            {"id": "s2", "segments": [{"text": "続き"}]},
        ]},
        {"id": "p2", "sentences": [
            {"id": "s3", "segments": [{"text": "別段落"}]},
        ]},
    ],
    "vocabulary": [],
    "grammar": [],
}


def main():
    with tempfile.TemporaryDirectory(prefix="later-store-test-") as tmp:
        root = pathlib.Path(tmp)
        source = root / "source"
        (source / "articles").mkdir(parents=True)
        (root / ".env").write_text("", encoding="utf-8")
        (source / "articles/index.json").write_text('["articles/sample.json","articles/second.json"]')
        (source / "articles/sample.json").write_text(__import__("json").dumps(SAMPLE, ensure_ascii=False), encoding="utf-8")
        second = dict(SAMPLE, id="second", date="2026-12-10",
                      title={"segments": [{"text": "朝の"}, {"text": "散歩"}],
                             "translations": {"zh-Hans": "晨间散步", "en": "Walk"}},
                      summary={"ja": "朝の話", "zh-Hans": "摘要", "en": "Summary"})
        (source / "articles/second.json").write_text(__import__("json").dumps(second, ensure_ascii=False), encoding="utf-8")
        exe = root / "store_harness"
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
            str(ROOT / "test/later_reading/StoreTestMain.cpp"),
            str(ROOT / "src/later/LaterReadingStore.cpp"),
            str(ROOT / "src/later/LaterReadingCore.cpp"),
            "-o",
            str(exe),
        ]
        subprocess.run(cmd, check=True)
        subprocess.run([str(exe), str(root), str(source)], check=True)


if __name__ == "__main__":
    main()
