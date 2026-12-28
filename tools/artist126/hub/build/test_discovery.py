# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with Python, Bash, CMake and a C++17 compiler. Windows also exercises cmd."""
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[4]
WINDOWS = os.name == "nt"


def section(file, start, end):
    text = (ROOT / file).read_text()
    return text[text.index(start):text.index(end, text.index(start))]


class Discovery(unittest.TestCase):
    def run_tool(self, *args):
        subprocess.run(args, cwd=self.base, check=True)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.write("tests/test_main.cpp", (ROOT / "tests/test_main.cpp").read_text())
        self.write("tools/dev/test_shards.py", (ROOT / "tools/dev/test_shards.py").read_text())
        self.write("list.sh", "set -eu\nOBJ=shell\nFLAGS=\nLIB_SRC=\nmkdir -p shell\n"
                   + section("build.sh", 'STRESS_SRC="stress/', "# The Workshop")
                   + 'echo "$TEST_SRC" > shell/tests\necho "$STRESS_SRC" > shell/stress\n'
                     'echo "$LIB_SRC" > shell/sources\n')
        self.write("CMakeLists.txt", "cmake_minimum_required(VERSION 3.16)\nproject(check NONE)\n"
                   + section("CMakeLists.txt", "file(GLOB BLENDITY_SOURCES", "# Blender's own bundled")
                   + section("CMakeLists.txt", "file(GLOB BL_A126_STRESS", "string(MD5 BL_STRESS_KEY")
                   + section("CMakeLists.txt", "file(GLOB BL_A126_TESTS", "add_executable(blendity_tests")
                   + 'file(WRITE cmake/tests "${BLENDITY_TEST_SOURCES}")\n'
                     'file(WRITE cmake/stress "${BL_A126_STRESS}")\n'
                     'file(WRITE cmake/sources "${BLENDITY_SOURCES}")\n')
        if WINDOWS:
            self.write("list.bat", "@echo off\nsetlocal enabledelayedexpansion\nset CONFIG=test\n"
                       "set OBJ=batch\nif not exist batch mkdir batch\n"
                       + section("build.bat", 'set "AC_DIR=', "set LIBSRC=@")
                       + "exit /b 0\n" + section("build.bat", ":artist_root\n", ":object_lists\n"))

    def write(self, path, contents=""):
        target = self.base / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(contents)
        return target

    def check_lists(self, owners, tests=(), stress=(), sources=()):
        bash = r"C:\Program Files\Git\bin\bash.exe" if WINDOWS else "bash"
        self.run_tool(bash, "list.sh")
        self.run_tool("cmake", "-S", ".", "-B", "cmake")
        folders = ["shell", "cmake"]
        if WINDOWS:
            self.run_tool("cmd", "/d", "/c", "list.bat")
            folders.append("batch")
        for folder in folders:
            target = self.base / folder
            inc = self.base / "build/ac123_test" if folder == "batch" else target
            self.assertEqual((inc / "a126_groups.inc").read_text().splitlines(),
                             [f"A126_TEST({owner})" for owner in owners], folder)
            for name, expected in (("tests", tests), ("stress", stress), ("sources", sources)):
                file = target / (name + ".rsp" if folder == "batch" else name)
                paths = file.read_text().replace(";", " ").split()
                if folder == "batch":
                    wrappers = [self.base / p for p in paths if "_a126_" in p]
                    self.assertEqual(len(set(wrappers)), len(wrappers))
                    paths = [p.read_text().split('"')[1][6:] for p in wrappers]
                actual = [Path(p).as_posix().removeprefix(self.base.as_posix() + "/")
                          for p in paths if "artist126" in p]
                self.assertEqual(actual, list(expected), (folder, name))
        shards = runpy.run_path(str(self.base / "tools/dev/test_shards.py"))
        self.assertEqual([g for row in shards["SHARDS"] for g in row if g.startswith("a126_")],
                         ["a126_" + owner for owner in owners])
        self.assertEqual(shards["problems"](shards["groups_in_source"](), shards["SHARDS"]), [])

    def test_image_and_codec_roots(self):
        sources = ["src/image/artist126/a126_image_resize.cpp",
                   "src/texture/artist126/a126_codec_convert.cpp"]
        for path in sources:
            self.write(path)
        self.check_lists([], sources=sources)

    def test_discovery_and_dispatch(self):
        self.check_lists([])
        tests = ["tests/artist126/alpha/a126_alpha_a.cpp", "tests/artist126/alpha/a126_alpha_b.cpp",
                 "tests/artist126/zeta/a126_zeta_run.cpp"]
        stress = ["stress/artist126/alpha/a126_alpha_a.cpp"]
        sources = [f"src/{part}/artist126/alpha/a126_alpha_a.cpp" for part in ("editor", "image", "texture")]
        for path in stress + sources + ["tests/artist126/ignored/other.cpp", "tests/artist126/a126_flat.cpp"]:
            self.write(path)
        self.write(tests[2], "extern int n; void test_a126_zeta(){ n = n * 10 + 2; }")
        self.write(tests[1], "extern int n; void helper(){ n = n * 10 + 1; }")
        self.write(tests[0], "void helper(); void test_a126_alpha(){ helper(); }")
        self.check_lists(["alpha", "zeta"], tests, stress, sources)
        self.write("runner.cpp", section("tests/test_main.cpp", "struct TestGroup", "static const TestGroup")
                   + "int n; TestGroup groups[] = {\n"
                   + section("tests/test_main.cpp", "#define A126_TEST", "#undef A126_TEST")
                   + "};\nint main(){ for(auto g : groups) g.run(); return n != 12; }\n")
        if WINDOWS and shutil.which("cl"):
            command = ["cl", "/nologo", "/std:c++17", "/Ibuild/ac123_test", "runner.cpp"]
            command.extend(p for p in (self.base / "batch/tests.rsp").read_text().split() if "_a126_" in p)
        else:
            command = [os.environ.get("CXX", "c++"), "-std=c++17", "-Ishell", "runner.cpp", *tests, "-o", "runner.exe"]
        self.run_tool(*command)
        self.run_tool(str(self.base / "runner.exe"))
        self.write(tests[2], "void unrelated(){}")
        failure = subprocess.run(command, cwd=self.base, capture_output=True)
        self.assertNotEqual(failure.returncode, 0)
        self.assertIn(b"test_a126_zeta", failure.stdout + failure.stderr)
        (self.base / tests[2]).unlink()
        self.check_lists(["alpha"], tests[:2], stress, sources)


if __name__ == "__main__":
    unittest.main()
