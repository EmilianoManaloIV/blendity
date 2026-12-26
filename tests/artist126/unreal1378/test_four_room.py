# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic barrier and staging controls. Never start the editor or sender."""
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tools.artist126.hub.four.unreal1378 import adapter as lane
import test_persistence as fixture

RUN = "abcd1234"
read = lane.smoke.read


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf8")


class FourRoom(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.base = Path(temp.name).resolve()
        cls.template = cls.base / "template"
        lane.stage(cls.template)
        cls.exe = cls.base / "Engine/Binaries/Win64/UnrealEditor.exe"
        cls.exe.parent.mkdir(parents=True)
        cls.exe.write_bytes(b"mock editor")
        cls.version = cls.base / "Engine/Build/Build.version"
        cls.version.parent.mkdir()
        for root in (Path("Live"), lane.PLUGIN):
            folder = cls.template / root / "Binaries/Win64"
            folder.mkdir(parents=True, exist_ok=True)
            (folder / "UnrealEditor.modules").write_bytes(b"mock modules")
            (folder / "UnrealEditor-Mock.dll").write_bytes(b"mock binary")

    def setUp(self):
        env = patch.dict(os.environ, BLENDITY_UE1378_STAGE=str(self.template))
        env.start()
        self.addCleanup(env.stop)
        write(self.version, dict(MajorVersion=5, MinorVersion=8))
        folder = self.base / self._testMethodName
        folder.mkdir()
        self.live, self.clean, self.prefs = (folder / k for k in ("live", "clean", "prefs"))
        for path in (self.live, self.clean, self.prefs, folder / "source"):
            path.mkdir()
        original = read(lane.SOURCE / "room.json")
        write(folder / "source/room.json", original)
        ceiling = original["images"].pop(lane.smoke.CEILING)
        ceiling["pixels_rgb"] = [[[255-c for c in rgb] for rgb in row] for row in ceiling["pixels_rgb"]]
        original["images"][lane.NEW] = ceiling
        original["materials"]["2"]["maps"]["Base_Map"] = lane.NEW
        write(folder / "changed.json", original)
        self.changed = lane.p4.pixels(ceiling)

    def launch(self, mode):
        root = self.clean if mode == "clean" else self.live
        argv, cwd, env = lane.launch(root, mode, self.exe, self.prefs, RUN)
        self.assertEqual(cwd, root)
        self.assertEqual(argv[:2], [str(self.exe), str(root / "Live/Lobby.uproject")])
        self.assertIn("-FourMode=" + mode, argv)
        self.assertIn("-FourRun=" + RUN, argv)
        prefs = Path(env["BLENDITY_PREFS_DIR"])
        if mode == "offline":
            self.assertEqual(argv[2], lane.p4.MAP)
            self.assertIn("-RoomOffline=" + RUN, argv)
            self.assertNotIn("-RoomSave", argv)
            self.assertTrue(prefs.is_dir() and prefs.is_relative_to(root))
        else:
            self.assertEqual(argv[2], "/Engine/Maps/Entry")
            self.assertEqual(prefs, self.prefs)
            self.assertIn("-RoomSave", argv)

    def test_version_freshness_and_staged_observer(self):
        write(self.version, dict(MajorVersion=5, MinorVersion=7))
        with self.assertRaisesRegex(ValueError, "5.8"):
            self.launch("live")
        write(self.version, dict(MajorVersion=5, MinorVersion=8))
        self.launch("live")
        with self.assertRaisesRegex(ValueError, "stale"):
            self.launch("live")
        probe = self.live / lane.PROBE
        source = probe.read_text(encoding="utf8")
        self.assertLess(source.index("EditorReady()"), source.index("Write(Startup"))
        self.assertIn("!Client.HasSocket()", source)
        probe.write_text("drift")
        with self.assertRaisesRegex(ValueError, "drift"):
            lane.check_stage(self.live)

    def barrier(self, phase, report):
        root = self.clean if phase == "clean" else self.live
        cold = phase == "reopened"
        request = dict(run=RUN, phase=phase, sender=0 if cold else 2, port=0 if cold else 12345)
        write(root / (phase + ".request.json"), request)
        write(root / (phase + ".result.json"), dict(report, run=RUN, phase=phase, request=request))

    def change_ceiling(self, rows):
        for row in rows:
            for part in row.get('sections', []):
                if part['slot'] == 2:
                    part['pixels'] = self.changed

    def capture(self):
        self.launch("live")
        self.launch("clean")
        for root, mode, pid in ((self.live, "live", 1), (self.clean, "clean", 5)):
            write(root / (mode + ".ready"), dict(run=RUN, pid=pid))
        data = fixture.Persistence()
        data.setUp()
        for phase, stage, messages, count, sky in (
                ("initial", 0, 50, 1, "A"), ("changed", 0, 51, 1, "A"),
                ("reconnect", 1, 50, 2, "B"), ("deleted", 2, 52, 2, "B"),
                ("clean", 2, 49, 1, "C")):
            rows = fixture.world(max(1, stage))
            if phase != "initial":
                self.change_ceiling(rows)
            self.barrier(phase, dict(pid=5 if phase == "clean" else 1, items=rows, stage=stage,
                                     messages=messages, connections=count, environment=sky*32,
                                     extras=[], cameras=data.final["cameras"], sync=1,
                                     deletes=int(phase == "deleted")))
        for report in (data.baked, data.report):
            report["run"] = RUN
            self.change_ceiling(report["items"])
        self.barrier("saved", data.baked)
        write(self.live / "baked.json", data.baked)
        (self.live / "saved.txt").write_text(RUN)
        final = read(self.live / "deleted.result.json")
        paths = lane.p4.durable(self.live / "expected", final, data.baked)
        for name in [lane.p4.LEVEL, *paths.values()]:
            path = self.live / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"mock content")
        self.launch("offline")
        write(self.live / "offline.ready", dict(run=RUN, pid=4))
        write(self.live / "offline.json", data.report)
        self.barrier("reopened", data.report)
        self.assertTrue(lane.verify(self.live, self.clean, RUN))

    def test_full_sequence_and_rejections(self):
        self.capture()
        for phase, key, value in (
                ("initial", "run", "dead"), ("changed", "messages", 50),
                ("reconnect", "connections", 1), ("reconnect", "environment", "A"*32),
                ("deleted", "deletes", 0), ("saved", "pid", 7),
                ("clean", "extras", ["Preview"]), ("clean", "cameras", []),
                ("reopened", "connections", 1), ("reopened", "map", "/Game/Wrong"),
                ("reopened", "extras", ["Preview"])):
            root = self.clean if phase == "clean" else self.live
            path = root / (phase + ".result.json")
            old = read(path)
            write(path, dict(old, **{key: value}))
            cold = self.live / "offline.json"
            raw = read(cold)
            if phase == "reopened":
                write(cold, dict(raw, **{key: value}))
            with self.subTest(phase=phase, key=key), self.assertRaises(ValueError):
                lane.verify(self.live, self.clean, RUN)
            write(path, old)
            write(cold, raw)
        path = self.live.parent / "changed.json"
        manifest = read(path)
        manifest["materials"]["2"]["maps"]["Base_Map"] = lane.smoke.CEILING
        write(path, manifest)
        with self.assertRaisesRegex(ValueError, "wrong ceiling path"):
            lane.verify(self.live, self.clean, RUN)
        manifest["materials"]["2"]["maps"]["Base_Map"] = lane.NEW
        write(path, manifest)
        request = self.clean / "clean.request.json"
        result = self.clean / "clean.result.json"
        for sender in (6, 2):
            write(request, dict(read(request), sender=sender))
            write(result, dict(read(result), request=read(request)))
            if sender == 6:
                with self.assertRaisesRegex(ValueError, "different sender"):
                    lane.verify(self.live, self.clean, RUN)
        (self.live / lane.p4.LEVEL).write_bytes(b"late save")
        with self.assertRaisesRegex(ValueError, "changed Content"):
            lane.verify(self.live, self.clean, RUN)

    def test_native_mutations(self):
        self.capture()
        for phase in ("changed", "reconnect", "deleted", "clean", "reopened"):
            root = self.clean if phase == "clean" else self.live
            path = root / (phase + ".result.json")
            old = read(path)
            for field in ("pixels", "copy", "uv", "actor", "owners"):
                result = read(path)
                rows = result["items"]
                if field == "copy":
                    copy = next(row for row in rows if row["id"] == 20)
                    next(part for part in copy["sections"] if part["slot"] == 2)["pixels"] = "white"
                elif field == "pixels":
                    fixture.section(rows, 2)["pixels"] = fixture.section(fixture.world(1), 2)["pixels"]
                elif field == "uv":
                    fixture.section(rows, 2)["corners"][0][3] += 1
                elif field == "actor":
                    rows[0]["actor"] = "F"*32
                    if phase == "clean":
                        rows[0]["actor"] = rows[1]["actor"]
                else:
                    rows.remove(next(row for row in rows if row["id"] == 23))
                write(path, result)
                cold = self.live / "offline.json"
                raw = read(cold)
                if phase == "reopened":
                    write(cold, dict(raw, items=rows))
                with self.subTest(phase=phase, field=field), self.assertRaises(ValueError):
                    lane.verify(self.live, self.clean, RUN)
                write(path, old)
                write(cold, raw)
