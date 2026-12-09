#!/usr/bin/env python3
"""S-Pen Phantom — Host Unit Test Runner (GCC/Clang C11).

Compiles firmware/src/gesture_engine.c + firmware/tests/test_gesture_engine.c
with strict warnings (-Wall -Wextra -Werror) and executes the host test binary.

SPDX-License-Identifier: Apache-2.0
"""

from __future__ import annotations

import pathlib
import shutil
import subprocess
import sys
import tempfile


def main() -> int:
    tests_dir = pathlib.Path(__file__).resolve().parent
    fw_dir = tests_dir.parent
    inc_dir = fw_dir / "include"
    src_file = fw_dir / "src" / "gesture_engine.c"
    test_file = tests_dir / "test_gesture_engine.c"

    compiler = shutil.which("gcc") or shutil.which("clang") or shutil.which("cc")
    if not compiler:
        print("ERROR: No C compiler (gcc/clang/cc) found in PATH.", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory(prefix="spen_host_test_") as tmp:
        out_bin = pathlib.Path(tmp) / ("test_gesture_engine.exe" if sys.platform == "win32" else "test_gesture_engine")
        cmd = [
            compiler,
            "-std=c11",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{inc_dir}",
            str(src_file),
            str(test_file),
            "-lm",
            "-o",
            str(out_bin),
        ]
        print("Compiling:", " ".join(cmd))
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            print(res.stdout)
            print(res.stderr, file=sys.stderr)
            return res.returncode

        run = subprocess.run([str(out_bin)], capture_output=True, text=True)
        print(run.stdout, end="")
        if run.stderr:
            print(run.stderr, file=sys.stderr, end="")
        return run.returncode


if __name__ == "__main__":
    raise SystemExit(main())
