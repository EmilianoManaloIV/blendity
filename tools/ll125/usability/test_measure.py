"""Synthetic trace checks. Native execution requires the Hub machine slot."""
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

import run


class Measurements(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.trace = self.root / "events.tsv"
        (self.root / "diagnostics.txt").write_text("Live Link compatibility v1\n1. mock")
        self.views = self.root / "views.json"
        self.views.write_text(json.dumps({"views": [
            {"app": a, "status": "Missing"} for a in run.APPS]}))

        def chunk(tag, data):
            return (struct.pack(">I", len(data)) + tag + data +
                    struct.pack(">I", zlib.crc32(tag + data)))

        header = struct.pack(">IIBBBBB", 320, 600, 8, 0, 0, 0, 0)
        image = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                 chunk(b"IDAT", zlib.compress(bytes(321 * 600))) + chunk(b"IEND", b""))
        for name in run.TARGETS + ["recovered"]:
            for suffix in (".png", "-gray.png"):
                (self.root / (name + suffix)).write_bytes(image)

    def fixture(self, device):
        lines = ["case\tDark\t100\t320\t" + device,
                 "observed\tlivelink:client Unity 6000 (bridge 1.2.4)"]
        frame = 0

        def emit(*actions):
            nonlocal frame
            for action in actions:
                frame += 1
                focus = "0\t0\t0\t0" if action == "clear" else "4\t5\t6\t7"
                lines.append(f"{frame}\t{action}\t0\t0\t6\t7\t0\t{focus}\t1")

        for name in run.TARGETS:
            emit("tab", "back") if device == "keyboard" else emit("wheel")
            lines.append(f"target\t{name}\t{frame}\t4\t5\t6\t7")
            if device == "keyboard":
                emit("enter", "release")
            else:
                emit("move", "down", "up")
            if name == "reconnect":
                lines.append("observed\tlivelink:client Unity 6001 (bridge 1.2.5)")
        if device == "keyboard":
            emit("escape", "release", "clear", "focus", "release", "idle")
        lines.extend(["undo\t9", "redo\t9", "offline\t9", f"complete\t{frame}"])
        return "\n".join(lines).replace("\tclear\t", "\tidle\t")

    def test_input_and_recovery(self):
        for device in ("keyboard", "pointer"):
            case = "Dark-100-320-" + device
            trace = self.fixture(device)
            self.trace.write_text(trace)
            self.assertEqual(len(run.inspect_run(self.root, case)["sha256"]), 27)
            for token in ["offline", "6001", "undo", "godot",
                          "enter" if device == "keyboard" else "down"]:
                self.trace.write_text(trace.replace(token, "idle"))
                with self.assertRaises(ValueError, msg=token):
                    run.inspect_run(self.root, case)

    def test_truncated_capture(self):
        self.trace.write_text(self.fixture("keyboard"))
        shot = self.root / "export.png"
        shot.write_bytes(shot.read_bytes()[:24])
        with self.assertRaisesRegex(ValueError, "incomplete"):
            run.inspect_run(self.root, "Dark-100-320-keyboard")

    def test_scratch(self):
        env = run.environment(self.root)
        for name in ("PROJECT", "PREFS_DIR", "TRASH", "CACHE_DIR", "AI_DIR"):
            self.assertEqual(Path(env["BLENDITY_" + name]).parent, self.root)
