#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise discovery alone in scratch trees, without compiling or touching build outputs."""
import os
from pathlib import Path
import subprocess
import tempfile

from check import EXPECTED, ROOT, inventory_errors


def exercise(tree, generator, output):
    files = EXPECTED.read_text().splitlines()
    suites = [name for name in files if name.startswith("tests/")]
    modules = set(files) - set(suites)
    for name in files + ["tests/test_main.cpp", "tests/ll125/test_bad.cpp"]:
        path = tree / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()
    assert list(inventory_errors(tree, files)) == ["unregistered tests/ll125/test_bad.cpp"]
    for removed in (None, suites[-1]):
        if removed:
            (tree / removed).unlink()
            suites.remove(removed)
        generator()
        expected = sorted("LL125_TEST(" + Path(name).stem[5:] + ")" for name in files
                          if name.startswith("tests/") and name != removed)
        assert (output / "ll125_groups.inc").read_text().splitlines() == expected
        paths = (tree / "sources.rsp").read_text().replace("\\", "/").split()
        tests = (tree / "tests.rsp").read_text().replace("\\", "/").split()
        for name in modules | set(suites):
            if output.name == "ac123_fixture":
                prefix = "ll125_" + (name.split("/")[1] + "_" if name in modules else "")
                wrapper = output / (prefix + Path(name).name)
                assert name in wrapper.read_text().replace("\\", "/")
                name = wrapper.relative_to(tree).as_posix()
            assert (tests if "test_" in name else paths).count(name) == 1, name
        assert len([p for p in tests if "ll125" in p]) == len(expected)
    assert "missing " + removed in list(inventory_errors(tree, files))
    print(output.name, "passed")


def windows(tree):
    script = (ROOT / "build.bat").read_text()
    body = script[script.index('set "AC_DIR='):script.index("set LIBSRC=@%SRCRSP%")]
    (tree / "fixture.bat").write_text("@echo off\nsetlocal EnableDelayedExpansion\nset CONFIG=fixture\nset OBJ=.\n" + body)
    exercise(tree, lambda: subprocess.run(["cmd", "/d", "/c", "fixture.bat"], cwd=tree, check=True),
             tree / "build/ac123_fixture")


def posix(tree):
    script = (ROOT / "build.sh").read_text()
    body = script[script.index('STRESS_SRC="stress/stress_main.cpp"'):script.index("# The Workshop rounds")]
    (tree / "fixture.sh").write_bytes(('set -e\nOBJ=obj\nmkdir -p obj\n' + body +
                                       'echo "$LIB_SRC" > sources.rsp\necho "$TEST_SRC" > tests.rsp\n').encode())
    exercise(tree, lambda: subprocess.run(["bash", "fixture.sh"], cwd=tree, check=True), tree / "obj")


def cmake(tree):
    script = (ROOT / "CMakeLists.txt").read_text()
    body = script[script.index("file(GLOB BLENDITY_SOURCES"):script.index("# Blender's own bundled dependencies")]
    body += script[script.index("file(GLOB BL_LL125_TESTS"):script.index("add_executable(blendity_tests")]
    (tree / "CMakeLists.txt").write_text("""cmake_minimum_required(VERSION 3.20)
project(discovery NONE)
""" + body + """
foreach(source IN LISTS BLENDITY_SOURCES BLENDITY_TEST_SOURCES)
  file(RELATIVE_PATH path "${CMAKE_CURRENT_SOURCE_DIR}" "${source}")
  if(path MATCHES "^tests/")
    string(APPEND tests "${path} ")
  else()
    string(APPEND sources "${path} ")
  endif()
endforeach()
file(WRITE tests.rsp "${tests}")
file(WRITE sources.rsp "${sources}")
""")
    exercise(tree, lambda: subprocess.run(["cmake", "-S", ".", "-B", "generated", "-G", "Ninja"],
                                          cwd=tree, check=True), tree / "generated")


if __name__ == "__main__":
    for case in ([windows] if os.name == "nt" else []) + [posix, cmake]:
        with tempfile.TemporaryDirectory() as scratch:
            case(Path(scratch))
