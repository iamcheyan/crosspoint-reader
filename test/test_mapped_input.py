#!/usr/bin/env python3
"""Run host tests against the production MappedInputManager implementation."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
test = root / "test/mapped_input"
with tempfile.TemporaryDirectory(prefix="mapped-input-") as directory:
    executable = Path(directory) / "mapped-input-test"
    subprocess.run([
        "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-DSIMULATOR", "-DFREEINK_CAP_TOUCH=0",
        "-I", str(test / "stubs"), "-I", str(root / "src"),
        str(test / "MappedInputManager.cpp"), str(test / "MappedInputTest.cpp"), "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], check=True)
