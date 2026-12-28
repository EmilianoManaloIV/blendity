# SPDX-License-Identifier: GPL-2.0-or-later
"""1132 consumer controls. Synthetic observations never establish application results."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import qualify as q

HEAD = "b" * 40
SOURCE = "input/1132"
FIRST = "profile/Northlight/Unity/Built-in"
VR = "profile/VR environment/Blender/Cycles"
SIX = (0, 60, 120, 180, 240, 300)
TICKS = dict(northlight=(0, 123), freight=(0, 371), festival=(0, 503), mansion=(0, 66),
             mixed=(0, 300), outdoor=(300, 360, 420), night=SIX, underwater=SIX + (360, 420, 480),
             character=SIX, vr=SIX)


def digest(text):
    return hashlib.sha256(text.encode()).hexdigest()


def schedule(gallery, scene):
    eyes = ("Left", "Right") if scene == "vr" else ("Mono",)
    return {}, {tick: {eye: dict(tick=tick) for eye in eyes} for tick in TICKS[scene]}


def shot(folder, target, gallery, scene, profile, revision, inputs, pose, eye, live, wire=None):
    tick = pose["tick"]
    run = dict(frame=tick, time_us=round(tick * 1000000 / 60), revision="scene-42")
    return dict(status="review", failures=[], missing=[], calibrated=True, route="native",
                manifest=digest(str(folder)), run=run, revision="scene-42", reason="",
                metrics={"p95": 0.2}, pose=eye, exceptions=[])


class Gallery(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.raw = self.root / "raw"
        with patch.object(q.COLLECT, "schedule", schedule), patch.object(q.COLLECT, "collect", shot):
            self.cells = list(q.COLLECT.matrix(self.root, self.raw, HEAD, self.root / "out"))
        self.doc = dict(revision=HEAD, cells=self.cells)
        self.first = self.cells[0]["frames"][0]["eyes"]["Mono"]
        self.last = self.cells[-1]["frames"][-1]["eyes"]
        self.rows = {key: dict(status="pass", report=digest(key), sha256=digest(key))
                     for key in q.inventory() if key.startswith("profile/")}
        self.sources = {}
        self.replayed = []

    def replay(self, base, scene, profile, tick, eye, revision):
        self.assertEqual((base, revision), (self.root, HEAD))
        job = self.raw / scene / profile / str(tick) / eye
        self.replayed.append(job)
        # The producer and replay agree even for deliberately bad captures.
        result = next(frame["eyes"][eye] for cell in self.cells
                      if cell["scene"] == scene and cell["profile"] == profile
                      for frame in cell["frames"] if frame["tick"] == tick)
        return result, self.sources.get(job, digest("source" + str(job)))

    def errors(self):
        raw = json.dumps(self.doc)
        (self.root / "report").write_bytes(raw.encode())
        self.rows[SOURCE] = dict(report="report", sha256=digest(raw))
        errors = {}
        with patch.object(q, "PRODUCERS", {"profile": SOURCE}), patch.object(q, "replay_eye", self.replay):
            q.reconcile(self.rows, self.root, HEAD, errors)
        return errors

    def test_exact_producer_matrix_and_joined_pin(self):
        self.assertEqual(self.errors(), {})
        self.assertEqual(len(self.rows) - 1, 110)
        self.assertEqual(len(set(self.replayed)), 506)
        self.doc["revision"] = HEAD[:-1] + "a"
        self.assertIn(SOURCE, self.errors())

    def test_duplicate_extra_missing_and_substituted_cells(self):
        original = self.cells
        for cells in (original[:-1], original + original[:1], original[:-1] + original[:1],
                      [dict(original[0], profile="Other")] + original[1:]):
            self.doc["cells"] = cells
            self.assertIn(SOURCE, self.errors())

    def test_exact_ticks_and_eyes(self):
        frames = self.cells[-1]["frames"]
        last = frames[-1]
        for tick in (240, 301, 300.0):
            frames[-1] = dict(last, tick=tick)
            self.assertIn(SOURCE, self.errors())
        for names in (["Left"], ["Left", "Mono"], ["Left", "Right", "Mono"]):
            frames[-1] = dict(last, eyes={k: self.last["Left"] for k in names})
            self.assertIn(SOURCE, self.errors())
        frames.pop()
        self.assertIn(SOURCE, self.errors())
        frames.extend([last, last])
        self.assertIn(SOURCE, self.errors())

    def test_distinct_manifests_sources_and_review_reports(self):
        with patch.dict(self.last["Right"], manifest=self.first["manifest"]):
            self.assertIn(SOURCE, self.errors())
        self.sources = {job: digest("one receipt") for job in self.replayed}
        self.assertIn(SOURCE, self.errors())
        self.sources.clear()
        first_job = self.raw / "northlight/UnityBuiltin/0/Mono"
        with patch.dict(self.rows[FIRST], report=str(first_job / "reference.log")):
            self.assertIn(SOURCE, self.errors())
        for other in (self.rows[FIRST]["sha256"], self.rows[SOURCE]["sha256"],
                      self.first["manifest"], digest("source" + str(first_job))):
            self.rows[VR]["sha256"] = other
            self.assertIn(SOURCE, self.errors())

    def test_diagnostic_and_incomplete_measurements_never_pass(self):
        for change in (dict(route="preview"), dict(route="diagnostic"), dict(calibrated=False),
                       dict(failures=["sky"]), dict(missing=["shadow"]), dict(revision="other"),
                       dict(status="blocked", reason="diagnostic")):
            with self.subTest(change=change), patch.dict(self.first, change):
                self.assertIn(FIRST, self.errors())
        for change in (dict(frame=1), dict(time_us=1)):
            with patch.dict(self.first["run"], change):
                self.assertIn(FIRST, self.errors())

    def test_stereo_requires_distinct_pose_and_identical_run(self):
        with patch.dict(self.last["Right"], pose=self.last["Left"]["pose"]):
            self.assertIn(VR, self.errors())
        with patch.dict(self.last["Right"]["run"], seed=5):
            self.assertIn(VR, self.errors())

    def test_metrics_must_match_replay(self):
        original = self.replay

        def changed(*args):
            result, receipt = original(*args)
            return dict(result, metrics={"p95": 99}), receipt

        with patch.object(self, "replay", changed):
            self.assertIn(FIRST, self.errors())

    def test_absence_must_be_uniform_and_have_no_partial_job(self):
        row = self.rows[FIRST]
        row.update(status="unavailable", observation="no device", reason="GPU", warning="unsupported",
                   fallback="keep")
        self.assertTrue(q.validate_row(FIRST, row, {}))
        row.update(approved_by="reviewer")
        self.assertIsNone(q.validate_row(FIRST, row, {}))
        self.cells[0]["status"] = "blocked"
        for frame in self.cells[0]["frames"]:
            job = self.raw / "northlight/UnityBuiltin" / str(frame["tick"]) / "Mono"
            with self.assertRaises(FileNotFoundError) as missing:
                (job / "observations.json").read_bytes()
            frame.update(status="blocked", eyes={"Mono": dict(status="blocked", reason=str(missing.exception))})
            if frame["tick"] == 0:
                self.assertIn(FIRST, self.errors())
        self.assertEqual(self.errors(), {})
        with patch.dict(frame["eyes"]["Mono"], status="failed", failures=["shadow"]):
            self.assertIn(FIRST, self.errors())
        job.mkdir(parents=True)
        (job / "reference.json").write_bytes(b"partial")
        self.assertIn(FIRST, self.errors())

class RawReplay(unittest.TestCase):
    def test_read_only_replay_checks_pinned_inputs_join_and_raw_receipts(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        gallery = root / "gallery"
        gallery.mkdir()
        (gallery / "night.scene").write_bytes(b"synthetic")
        plan = dict(id="night", hz=60, version=1, camera={"resolution": [1920, 1080]},
                    sha256=digest("synthetic"), captures=[dict(tick=t) for t in SIX])
        pin = gallery / "night.json"
        pin.write_bytes(json.dumps(plan).encode())
        inputs, poses = q.COLLECT.schedule(gallery, "night")
        job = root / "raw/night/GodotMobile/60/Mono"
        native = job / "native"
        native.mkdir(parents=True)
        identity = dict(scene="night", profile="GodotMobile", eye="Mono", joined=HEAD,
                        shot=poses[60]["Mono"], inputs=inputs)
        stamp = json.dumps(dict(identity, filename="night.scene"))
        (job / "reference.json").write_bytes(stamp.encode())
        (job / "reference.log").write_bytes(b"Opened night.scene (2 objects)\nActive Camera: sky\n")
        (job / "reference.png").write_bytes(b"reference")
        image = native / "image.png"
        image.write_bytes(b"destination")
        display = dict(camera="sky", time_us=1000000)
        manifest = dict(display, profile="GodotMobile", image=digest("destination"))
        (native / "manifest.json").write_bytes(json.dumps(manifest).encode())
        pair = dict(identity, stage="initial", exceptions=[], reference=dict(Display=display),
                    destination=dict(Display=display), files=q.COLLECT.receipts(job, "GodotMobile"))
        (job / "observations.json").write_bytes(json.dumps(pair).encode())

        def replay(revision=HEAD):
            return q.replay_eye(root, "night", "GodotMobile", 60, "Mono", revision)

        def snapshot():
            return {p: p.read_bytes() for p in root.rglob("*") if p.is_file()}

        # Only the image codec and pixel comparison are synthetic. Use the real
        # observation parser, schedule, receipts, reference and bridge checks.
        before = snapshot()
        with patch.dict(q.GALLERY, night=(SIX, inputs["json"])), \
                patch.object(q.COLLECT, "png", lambda p: p.read_bytes()), \
                patch.object(q.COLLECT.visual, "compare", return_value={"run": {}}) as compare:
            self.assertEqual(replay(), ({"run": {"stage": "initial"}}, digest(stamp)))
            self.assertFalse(compare.call_args.args[0].exists())
            self.assertEqual(snapshot(), before)
            with self.assertRaises(ValueError):
                replay("e" * 40)
            pin.write_bytes(before[pin] + b" ")
            with self.assertRaises(ValueError):
                replay()
            pin.write_bytes(before[pin])
            image.write_bytes(b"changed")
            with self.assertRaises(ValueError):
                replay()
            image.unlink()
            with self.assertRaises(OSError):
                replay()


if __name__ == "__main__":
    unittest.main()
