#!/usr/bin/env python3
"""Compile and execute the X3 home-button gesture state-machine tests."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="x3-home-gesture-") as directory:
    executable = Path(directory) / "gesture-test"
    subprocess.run([
        "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(root / "src"),
        str(root / "test/later_reading/X3HomeGestureTest.cpp"), "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], check=True)
print("X3 home gesture state tests: PASS")
