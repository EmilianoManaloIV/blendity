# SPDX-License-Identifier: GPL-2.0-or-later
"""Run from any directory. Optional new output directory keeps Room fixtures for Unreal."""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import sys
import tempfile


def pair(name, flags=0, red=2, width=1):
    page = struct.pack("<4sIII4Q6f", b"BAP1", width, 2, flags, 0, 0, 0, 0, red, 0, 0, 0, 1, 0)
    digest = 14695981039346656037
    for byte in page:
        digest = ((digest ^ byte) * 1099511628211) % (1 << 64)
    if name == "Room":
        assert digest == 0x0F75D26558CA5EA1
    binding = struct.pack("<4s4Q5f", b"BAB1", digest, 11, 12, 13, 16, 1, 1, 0, 0)
    Path(name + ".bap").write_bytes(page)
    Path(name + ".bab").write_bytes(binding)


source = Path(__file__).resolve().with_name("check.cpp")
output = Path(sys.argv[1]).resolve() if len(sys.argv) == 2 else None
with tempfile.TemporaryDirectory(dir=source.parent) as folder:
    previous = Path.cwd()
    try:
        os.chdir(folder)
        pair("Room")
        pair("Direct", flags=4)
        pair("Mask", flags=2)
        pair("Infinite", red=float("inf"))
        pair("Negative", red=-1)
        pair("Oversized", width=2049)
        subprocess.run([os.getenv("CXX", "clang++"), "-std=c++20", "-Wall", "-Wextra",
                        "-Werror", str(source), "-o", "check.exe"], check=True)
        subprocess.run([str(Path("check.exe").resolve())], check=True)
        for flags in ([], ["-ffast-math"]):
            subprocess.run([os.getenv("CXX", "clang++"), "-std=c++20", "-O2", *flags,
                            str(source.parent / "independent/check.cpp"), "-o", "oracle.exe"], check=True)
            subprocess.run([str(Path("oracle.exe").resolve())], check=True)
        if output:
            output.mkdir()
            for path in Path.cwd().glob("*.ba?"):
                shutil.copy(path, output)
    finally:
        os.chdir(previous)
print("1103 eligibility, colour, rejection, cancellation and reopen passed")
