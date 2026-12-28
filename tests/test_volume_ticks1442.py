# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for 1442, independent of editor startup and native evidence.

Require one read per frame, no advancement for absent, repeated or older ticks,
and errors for malformed or skipped input. Poll a real sender publication loop,
looking for gaps or torn values. Force a write failure and a Windows sharing
conflict, and check that retries stop without losing the previous marker.
"""
import ast
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import unittest
from unittest.mock import Mock, call

PROBES = Path(__file__).resolve().parents[1] / "tools/ll125/volumes/probes"


def load_poll():
    # The rest of this script requires the Unreal Python runtime.
    path = PROBES / "live.py"
    tree = ast.parse(path.read_text(encoding="utf-8"))
    imports = [ast.Import([alias]) for node in tree.body if isinstance(node, ast.Import)
               for alias in node.names if alias.name in ("errno", "os")]
    tree.body = imports + [f for f in tree.body
                           if isinstance(f, ast.FunctionDef) and f.name == "next_tick"]
    ast.fix_missing_locations(tree)
    scope = {}
    exec(compile(tree, str(path), "exec"), scope)
    return scope["next_tick"]


next_tick = load_poll()


class PollTests(unittest.TestCase):
    def test_exactly_one_read(self):
        for data, expected in [(b"1\n", 3), (b"3\n", 3), (b"4\r\n", 4), (b"4\n", 4)]:
            path = Mock(spec=Path)
            path.read_bytes.return_value = data
            self.assertEqual(next_tick(path, 3), expected)
            self.assertEqual(path.method_calls, [call.read_bytes()])

    def test_transient_errors_do_not_acknowledge(self):
        path = Mock(spec=Path)
        errors = [FileNotFoundError()]
        for code in (32, 33):
            exc = PermissionError()
            exc.winerror = code
            errors.append(exc)
        denied = PermissionError(13, "access denied")
        denied.winerror = 5
        path.read_bytes.side_effect = [*errors, b"4\n", OSError("disk error"), denied]
        for _ in errors:
            self.assertEqual(next_tick(path, 3), 3)
        self.assertEqual(next_tick(path, 3), 4)
        with self.assertRaises(OSError):
            next_tick(path, 4)
        with self.assertRaises(PermissionError):
            next_tick(path, 4)

    def test_reject_corruption_and_skipped_ticks(self):
        path = Mock(spec=Path)
        for data in (b"", b"4", b"4\r", b"4\r\r\n", b"04\n", b"0\n", b"+4\n", b"4 \n", b"4\n\n",
                     b"\xff\n", b"5\n", b"4\n3\n", b"4\x00\n", b"-4\n", b"4_0\n"):
            with self.subTest(data=data), self.assertRaises(ValueError):
                path.read_bytes.return_value = data
                next_tick(path, 3)

    @unittest.skipUnless(os.name == "nt", "Windows exclusive read lock")
    def test_exclusive_lock_then_retry(self):
        import ctypes
        from ctypes import wintypes
        api = ctypes.WinDLL("kernel32", use_last_error=True)
        api.CreateFileW.restype = wintypes.HANDLE
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "tick.txt"
            path.write_bytes(b"4\n")
            handle = api.CreateFileW(str(path), 0x80000000, 0, None, 3, 128, None)
            self.assertNotEqual(handle, wintypes.HANDLE(-1).value)
            try:
                self.assertEqual(next_tick(path, 3), 3)
            finally:
                api.CloseHandle(wintypes.HANDLE(handle))
            self.assertEqual(next_tick(path, 3), 4)


HARNESS = r"""
#include <iostream>
int main(int argc, char **argv) {
    using namespace volume_marker;
    if (argc == 1) {
        int calls = 0;
        if (retry_replace([&]{ ++calls; return Result::failed; }) || calls != 1) return 1;
        calls = 0;
        if (!retry_replace([&]{ return ++calls < 3 ? Result::transient : Result::success; })
            || calls != 3) return 2;
        calls = 0;
        if (retry_replace([&]{ ++calls; return Result::transient; }) || calls != 50) return 3;
        return 0;
    }
    if (argc == 2) return publish(argv[1], 4) ? 0 : 4;
    // The sender cannot advance until the reader acknowledges each stage.
    for (int tick = 2; tick <= 100; ++tick) {
        if (!publish(argv[1], tick)) return 5;
        int ack = 0;
        if (!(std::cin >> ack) || ack != tick) return 6;
    }
}
"""


@unittest.skipUnless(shutil.which("clang++"), "requires clang++ for standalone sender")
class PublisherTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        folder = Path(tmp.name)
        source = (PROBES / "sender.cpp").read_text(encoding="utf-8")
        block = source.split("// BEGIN volume_marker", 1)[1].split("// END volume_marker", 1)[0]
        cpp = folder / "sender.cpp"
        cpp.write_text(block + HARNESS, encoding="utf-8")
        cls.exe = folder / "sender.exe"
        subprocess.run(["clang++", "-std=c++17", cpp, "-o", cls.exe], cwd=folder,
                       check=True, timeout=60)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "tick.txt"
        self.path.write_bytes(b"3\n")

    def test_retry_policy(self):
        subprocess.run([self.exe], check=True, timeout=10)

    def check_failed_publish(self):
        result = subprocess.run([self.exe, self.path], timeout=10)
        self.assertEqual(result.returncode, 4)
        self.assertEqual(self.path.read_bytes(), b"3\n")

    def test_failed_temp_write(self):
        self.path.with_suffix(".txt.tmp").mkdir()
        self.check_failed_publish()

    @unittest.skipUnless(os.name == "nt", "Windows delete sharing")
    def test_destination_locked(self):
        with self.path.open("rb"):
            self.check_failed_publish()
        subprocess.run([self.exe, self.path], check=True, timeout=10)
        self.assertEqual(next_tick(self.path, 3), 4)

    def test_concurrent_polling(self):
        self.path.write_bytes(b"1\n")
        deadline = time.monotonic() + 30
        with subprocess.Popen([self.exe, self.path, "loop"], stdin=subprocess.PIPE) as sender:
            last = 1
            while last < 100:
                self.assertIsNone(sender.poll())
                self.assertLess(time.monotonic(), deadline, "publisher stalled")
                # Unlike next_tick, this read must also expose any unlink gap.
                self.assertIn(self.path.read_text(), (f"{last}\n", f"{last+1}\n"))
                tick = next_tick(self.path, last)
                if tick != last:
                    sender.stdin.write(f"{tick}\n".encode())
                    sender.stdin.flush()
                    last = tick
                else:
                    time.sleep(0.001)
            self.assertEqual(sender.wait(timeout=10), 0)


if __name__ == "__main__":
    unittest.main()
