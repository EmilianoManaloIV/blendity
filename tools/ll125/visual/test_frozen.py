# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic CPU regressions. These observations never qualify a real capture."""
import base64
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import collect
import frozen
import test_urp
from ll125.qualification import qualify
from ll125.calibration import calibrate


def controls():
    return dict(gain=1, exposure_ev=0, view="Standard-sRGB", order="gain,clamp01,sRGB,round8",
                measured=[.001517635]*3 + [.18116424]*3 + [.05126946, .2158605, .5271151, 1.6479406, 1, 0],
                encoded=[5]*3 + [118]*3 + [64, 128, 192, 255, 255, 0],
                doubleGain=[10]*3 + [162]*3 + [90, 176, 255, 255, 255, 0])


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf8")


class Frozen(unittest.TestCase):
    def test_calibrated_gain_order_and_display(self):
        frozen.calibration(controls())
        for key, value in (("gain", True), ("gain", 2), ("exposure_ev", -1), ("order", "sRGB,gain"),
                           ("doubleGain", controls()["encoded"]), ("measured", [0]*12)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                frozen.calibration(dict(controls(), **{key: value}))
        linear = struct.pack("<4f", -.5, .18, .5, 4)
        frozen.check_transfer(linear, bytes([0, 118, 188, 255]))
        with self.assertRaises(ValueError):
            frozen.check_transfer(linear, bytes([0, 118, 187, 255]))

    def test_measurements_retain_material_landmark_and_pixel_failures(self):
        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp) / "out"
            proof = dict(reference=dict(landmarks=dict(door=[1, 1])),
                         destination=dict(landmarks=dict(door=[3, 1])), calibrated=True,
                         probes={k: [[i, 0]] for i, k in enumerate(frozen.visual.GROUPS)})
            inventory = dict(reference={"stone", "brick"}, destination={"stone"})
            coords, ranges = frozen.visual.probe_points(proof["probes"])
            samples = {("reference", "Display"): [(0, 0, 0)]*5,
                       ("destination", "Display"): [(95, 0, 0)]*5,
                       ("reference", "Linear"): [1]*5, ("destination", "Linear"): [2]*5}
            metrics, failures, missing = frozen.visual.measure(proof, inventory, samples, ranges, False)
            self.assertEqual(missing, ["brick"])
            self.assertEqual(metrics["landmark_px"], 2)
            self.assertEqual(set(failures), {"landmark_px", "exposure", "missing_material",
                                             "color", "neutral", "sky"})
            proof["probes"]["sky"] = [coords[0]]
            with self.assertRaisesRegex(ValueError, "duplicate probe"):
                frozen.measure(target, {}, {}, proof, inventory)
            self.assertFalse(target.exists())

    @unittest.skipUnless(frozen.validate_run, "requires joined 1365 transaction validator")
    def test_two_native_receipts_and_original_files_are_required(self):
        fixture = test_urp.UrpEvidence()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        root = fixture.root
        plan = collect.verify.read(root / "mansion.json")
        plan["captures"] = [dict(plan["captures"][0], tick=t) for t in frozen.TICKS]
        write(root / "mansion.json", plan)
        logs = []
        for i, tick in enumerate(frozen.TICKS):
            folder = root / str(tick)
            folder.mkdir()
            binding = dict(version=1, capture_id=str(i+1)*32, revision=str(i+1)*64, scene="mansion",
                           session="live", sequence=50+i, camera="12", tick=tick, rate_num=60,
                           rate_den=1, time_us=tick*1000000//60, eye="Mono", policy="center1-ev0-v1")
            source = fixture.source
            source["camera"]["id"] = "12"
            source["sampling"].update(samples=1, target=1, algorithm="path-center", seed=1, jitter="center")
            source.update(run=binding["capture_id"], job=i+1, animation_frame=tick, play_time_s=tick/60)
            fixture.log(source)
            logs.extend((root / "reference.log").read_text().splitlines()[2:])
            for name in ("reference.png", "reference.exr"):
                (folder / name).write_bytes((root / name).read_bytes())
            collect.image_compare.write_png(str(folder / "receiver.png"), 1920, 1080, bytes(1920*1080*3))
            (folder / "receiver.linear.rgb").write_bytes(bytes(1920*1080*12))
            info = dict(fixture.info, camera=f"Gallery_mansion_{tick}_Mono", image="receiver.png",
                        output="Derived Standard-sRGB")
            write(folder / "receiver.png.json", info)
            data = dict(fixture.unity, capture_id=binding["capture_id"], schema=2,
                        image="receiver.linear.rgb", controls=controls(),
                        sha256=frozen.digest(folder / "receiver.linear.rgb"),
                        displaySha256=frozen.digest(folder / "receiver.png"),
                        displayMetadataSha256=frozen.digest(folder / "receiver.png.json"))
            for key in ("display", "locked", "stage"):
                del data[key]
            data["linear"]["camera"] = dict(info, image=data["image"], output="Scene Linear")
            write(folder / "receiver.linear.json", data)
            states = dict(sender="ab"[i]*64, receiver="cd"[i]*64)
            wall = base64.b64encode(bytes([i])*32).decode()
            retained = base64.b64encode(bytes([255])*32).decode()
            write(folder / "receiver-state.json", dict(camera=info["camera"], scene="wire",
                  session="live", capture_id=binding["capture_id"], sequence=binding["sequence"],
                  state=states["receiver"], evaluated_tick=tick, shader_time_us=binding["time_us"],
                  material="f"*64, materialKey=1, wall=wall, retained=retained, lights=1,
                  westX=-.5 if tick else -.25,
                  retainedPage=0, wallPage=-1 if tick else 0, bake="42/" + retained + "/0"))
            for role in frozen.PHASES:
                receipt = binding.copy()
                if role in ("sender", "receiver"):
                    sender = role == "sender"
                    receipt.update(state_before=states[role], state_after=states[role], samples=1,
                                   evaluated_tick=tick, shader_time_us=binding["time_us"],
                                   algorithm="path-center" if sender else "urp-center",
                                   seed=1 if sender else None, exposure_ev=0, view="Standard-sRGB",
                                   display_sha256=fixture.digest("reference.png") if sender else data["displaySha256"],
                                   linear_sha256=fixture.digest("reference.exr") if sender else data["sha256"])
                write(folder / (role + ".json"), receipt)
        (root / "reference.log").write_text("\n".join(logs), encoding="utf8")
        report = frozen.audit(root, root)
        self.assertEqual(report["status"], "blocked")
        self.assertEqual(len(report["frames"]), 2)
        self.assertEqual(report["version"], 2)
        legacy = frozen.audit(root, root, version=1)
        self.assertEqual(legacy["version"], 1)
        for frame, old in zip(report["frames"], legacy["frames"]):
            self.assertNotIn("sampler", old)
            self.assertEqual(frame, dict(old, sampler=frozen.visual.sampler_evidence(old["transaction"])))
        self.assertIsNone(report["frames"][1]["transaction"]["receiver"]["seed"])
        self.assertFalse((root / "pair.json").exists())
        for role in ("sender", "receiver"):
            path = root / "66" / (role + ".json")
            original = collect.verify.read(path)
            stale = collect.verify.read(root / "0" / path.name)["state_before"]
            write(path, dict(original, state_before=stale, state_after=stale))
            state_path = root / "66/receiver-state.json"
            state = collect.verify.read(state_path)
            if role == "receiver":
                write(state_path, dict(state, state=stale))
            with self.subTest(role=role), self.assertRaisesRegex(ValueError, "stale " + role):
                frozen.audit(root, root)
            write(path, original)
            write(state_path, state)
        for name, change in (("66/receiver.json", dict(shader_time_us=0)), ("0/ready.json", dict(session="old")),
                             ("0/receiver-state.json", dict(wallPage=-1)),
                             ("0/receiver-state.json", dict(wall="unobserved")),
                             ("0/receiver-state.json", dict(retained="!"*44)),
                             ("0/receiver-state.json", dict(bake="42/" + retained + "/4294967296")),
                             ("0/sender.json", dict(state_before="bad", state_after="bad")),
                             ("0/ack.json", dict(capture_id="2"*32)), ("0/sender.json", dict(state_after="edited"))):
            path = root / name
            original = collect.verify.read(path)
            write(path, dict(original, **change))
            with self.subTest(name=name), self.assertRaises(ValueError):
                frozen.audit(root, root)
            write(path, original)
        (root / "0/reference.png").write_bytes(b"tamper")
        with self.assertRaisesRegex(ValueError, "original digest"):
            frozen.audit(root, root)

    def test_reference_rejects_unobserved_clock_and_sampling(self):
        fixture = test_urp.UrpEvidence()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        source = fixture.source
        source["camera"]["id"] = "12"
        source["sampling"].update(samples=1, target=1, algorithm="path-center", seed=1, jitter="center")
        source.update(animation_frame=66, play_time_s=1.1)
        sender = dict(capture_id=source["run"], tick=66, time_us=1100000, camera="12")

        def check(**changes):
            fixture.log(dict(source, **changes))
            records = [json.loads(line.split(" ", 1)[1]) for line in
                       (fixture.root / "reference.log").read_text().splitlines()[2:]]
            frozen.reference(records, sender, collect.receipts(fixture.root, "UnityUrp"),
                             fixture.pair["requested_camera"])

        check()
        for changes in (dict(play_time_s=0), dict(animation_frame=0), dict(filters=["bloom"]),
                        dict(exposure_ev=1), dict(run="2"*32)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check(**changes)
        for changes in (dict(seed=None), dict(jitter="pcg-xy"), dict(samples=2, target=2)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check(sampling=dict(source["sampling"], **changes))

    def test_provenance_and_real_pixels_replay_without_a_look_lock(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp).resolve()
            gallery = base / "gallery"
            gallery.mkdir()
            (gallery / "mansion.scene").write_bytes(b"test")
            pose = dict(tick=0)
            write(gallery / "mansion.json", dict(id="mansion", version=1, hz=60,
                  sha256=frozen.digest(gallery / "mansion.scene"), captures=[pose, dict(tick=66)],
                  camera=dict(resolution=[1920, 1080])))
            inputs, _ = collect.schedule(gallery, "mansion")
            folder = base / "raw/mansion/UnityUrp/0/Mono"
            folder.mkdir(parents=True)
            identity = dict(joined="a"*40, scene="mansion", eye="Mono", profile="UnityUrp",
                            inputs=inputs, shot=pose)
            controls = dict(capture_id="b"*32, policy="center1-ev0-v1", scene="mansion", eye="Mono", samples=1)
            transaction = dict(sender=dict(controls, algorithm="path-center", seed=1),
                               receiver=dict(controls, algorithm="urp-center", seed=None))
            write(folder / "reference.json", dict(identity, run="b"*32, receipt=transaction["sender"],
                  binary="e"*64, staged="d"*64, hardware="cpu"))
            write(folder / "card.json", calibrate.sample(calibrate.scene()))
            images = {}
            for side, role in (("reference", "sender"), ("destination", "receiver")):
                write(folder / (side + ".observed.json"), dict(version=1, joined=identity["joined"],
                      observer=role, card=frozen.digest(folder / "card.json"), receipt=transaction[role],
                      materials=["1"], overrides=[], landmarks=dict(door=[12, 21]),
                      probes={k: [[i, 0]] for i, k in enumerate(frozen.visual.GROUPS)}))
                images[side + ".Linear.rgb"] = struct.pack("<f", .5)*(1920*1080*3)
                images[side + ".Display.rgb"] = bytes([188])*(1920*1080*3)
            frame = dict(transaction=transaction, sampler=frozen.visual.sampler_evidence(transaction),
                         applied=dict(materialKey=1),
                         decoded={k: frozen.hashlib.sha256(v).hexdigest() for k, v in images.items()})
            report = dict(inputs=inputs, files={}, frames=[frame])
            pair = dict(identity, frozen=1, route="native", stage="initial", locked=False,
                        files={p.name: frozen.digest(p) for p in folder.iterdir()})
            for name in frozen.PILOT_FILES:
                path = folder.parent.parent / name
                path.parent.mkdir(exist_ok=True)
                path.write_bytes(b"isolated pilot fixture")
                pair["files"][name] = frozen.digest(path)
            write(folder / "observations.json", pair)

            def replay():
                return qualify.replay_eye(base, "mansion", "UnityUrp", 0, "Mono", identity["joined"])

            # Isolate the replay boundary. The run validator is exercised separately.
            with patch.object(frozen, "pilot_proof"), patch.dict(qualify.GALLERY, mansion=((0, 66), inputs["json"])), \
                    patch.object(frozen, "audit", return_value=(report, images)):
                result, source = replay()
                self.assertEqual(source, pair["files"]["reference.json"])
                self.assertEqual(result["status"], "blocked")
                self.assertEqual(result["failures"], [])
                self.assertEqual(result["metrics"]["exposure"], 0)
                self.assertEqual(result["sampler"], frame["sampler"])
                frame["sampler"]["destination"]["seed"] = 1
                with self.assertRaisesRegex(ValueError, "unbound sampler"):
                    replay()
                frame["sampler"]["destination"]["seed"] = None
                for change in (dict(locked=True), dict(frozen=True)):
                    write(folder / "observations.json", dict(pair, **change))
                    with self.assertRaises(ValueError):
                        replay()
                path = folder / "destination.observed.json"
                observation = collect.verify.read(path)
                for change in (dict(receipt=transaction["sender"]), dict(overrides=["brick"]),
                               dict(materials=[]), dict(landmarks={}), dict(probes={})):
                    write(path, dict(observation, **change))
                    pair["files"][path.name] = frozen.digest(path)
                    write(folder / "observations.json", pair)
                    with self.subTest(change=change), self.assertRaises(ValueError):
                        replay()


if __name__ == "__main__":
    unittest.main()
