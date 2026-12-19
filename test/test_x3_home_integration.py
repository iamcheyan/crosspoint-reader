#!/usr/bin/env python3
"""Run selected unmodified ActivityManager methods with host fakes and real mapped input."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
test = root / "test/mapped_input"
source = (root / "src/activities/ActivityManager.cpp").read_text()
catalog_source = (root / "src/activities/CatalogActivity.cpp").read_text()
# The existing host fixture mirrors the production translation unit because its
# quoted includes otherwise bypass the host stubs. Never silently test a stale copy.
assert (test / "MappedInputManager.cpp").read_bytes() == (root / "src/MappedInputManager.cpp").read_bytes(), \
    "test/mapped_input/MappedInputManager.cpp differs from production"

def method(signature, text=source):
    start = text.index(signature)
    opening = text.index('{', start)
    depth = 1
    pos = opening + 1
    while depth:
        if text[pos] == '{':
            depth += 1
        elif text[pos] == '}':
            depth -= 1
        pos += 1
    return text[start:pos]

signatures = ["void ActivityManager::loop()", "bool ActivityManager::allowsX3HomeGesture() const",
              "void ActivityManager::replaceActivity(", "void ActivityManager::pushActivity(",
              "void ActivityManager::popActivity()"]
with tempfile.TemporaryDirectory(prefix="x3-home-integration-") as directory:
    generated = Path(directory) / "methods.inc"
    generated.write_text('\n\n'.join(method(s) for s in signatures) + '\n' +
                         method('bool CatalogActivity::pollDownloadInput()', catalog_source))
    executable = Path(directory) / "integration"
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-DSIMULATOR",
                    "-DFREEINK_CAP_TOUCH=0", "-DCROSSPOINT_VECTOR_FONTS=0",
                    "-I", str(directory), "-I", str(test / "stubs"), "-I", str(root / "src"),
                    str(test / "MappedInputManager.cpp"), str(test / "X3HomeIntegration.cpp"),
                    "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
