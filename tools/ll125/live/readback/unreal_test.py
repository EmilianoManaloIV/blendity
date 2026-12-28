# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic CPU checks for the scratch Unreal probe. No native acceptance credit."""
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import unittest

from unreal_export import publish_unreal, unreal_measurements
from unreal_stage import stage

LIVE = Path(__file__).resolve().parents[1]
PLUGIN = LIVE.parents[2] / "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink"


class UnrealReadback(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def test_missing_is_not_measured_absence(self):
        self.assertEqual(unreal_measurements({}, "27"), {})
        self.assertNotIn("intensity", unreal_measurements({"nativeIntensity": 2}, "27"))
        raw = dict(cm=[[25, 50, -100]], groups={"27": 1}, channels=2,
                   channel1=[], horizontal=90, aspect=0)
        m = unreal_measurements(raw, "27")
        self.assertEqual(m, {"positions": [[-.5, -1., .25]]})
        raw.update(victim=None, channels=1, groups={"32": False})
        m = unreal_measurements(raw, "27")
        self.assertIsNone(m["victim_id"])
        self.assertEqual(m["uv2"], [])
        self.assertNotIn("group_id", m)
        raw.update(channels=2, channel1=[[.7, .2]])
        self.assertEqual(unreal_measurements(raw, "27")["uv2"], [[.7, .2]])

    def test_five_stages_use_only_native_values_and_preserve_raw_records(self):
        selector = dict(group_id="27", enabled=True, rgb=[1, 1, 1], intensity=999, box_id="777")
        (self.root / "source1.json").write_text(json.dumps(dict(measurements=selector)))
        for i in range(1, 6):
            publish_unreal(self.root)
            target = self.root / f"unreal{i}.json"
            self.assertFalse(target.exists())
            native = dict(control="Local A", box="23", victim="29" if i < 5 else None,
                          groups={"31": True, "27": False}, yCm=-175*i, point=3*i,
                          color=[.3, .8, .1], horizontal=90, aspect=2)
            row = dict(native=native, seq=i*14, session="real-session", ms=234+i)
            path = self.root / f"unreal-native{i}.json"
            path.write_text(json.dumps(row))
            publish_unreal(self.root)
            out = json.loads(target.read_text())
            self.assertEqual(json.loads(path.read_text()), row)
            for key in row:
                self.assertEqual(out[key], row[key])
            self.assertEqual(out["local"], hashlib.sha256(b"Local A").hexdigest())
            m = out["measurements"]
            self.assertEqual(m["x"], 1.75*i)
            self.assertAlmostEqual(m["fov"], 53.13010235)
            self.assertEqual(m["intensity"], 3*i)
            self.assertEqual(m["rgb"], native["color"])
            self.assertEqual(m["box_id"], "23")
            self.assertEqual(m["victim_id"], native["victim"])
            self.assertEqual(m["group_id"], "27")
            self.assertIs(m["enabled"], False)

    def test_staging_checks_anchors_before_writing_and_refuses_sealed_inputs(self):
        module = self.root / "Live/Plugins/BlendityLiveLink/Source/BlendityLiveLink"
        private = module / "Private"
        private.mkdir(parents=True)
        (self.root / "Live/Lobby.uproject").touch()
        for name in ("BlendityLiveLink.Build.cs", "Private/BlendityLinkApplier.h",
                     "Private/LinkLighting.cpp"):
            shutil.copyfile(PLUGIN / name, module / name)
        probe = private / "HubObserve.cpp"
        shutil.copyfile(LIVE / "probes/JoinedObserve.cpp", probe)
        original = probe.read_bytes()
        script = self.root / "ue.py"
        script.write_text("missing tick")
        with self.assertRaises(ValueError):
            stage(self.root)
        self.assertEqual(original, probe.read_bytes())
        shutil.copyfile(LIVE / "probes/ue.py", script)
        stage(self.root)
        self.assertIn("Readback.Append", probe.read_text())
        self.assertIn("Light->GetClass() == UPointLightComponent::StaticClass()", probe.read_text())
        self.assertIn("Light->IntensityUnits == ELightUnits::Candelas", probe.read_text())
        self.assertIn("unreal-native%d.json", probe.read_text())
        self.assertIn("publish_unreal(root)", script.read_text())
        compile(script.read_text(), str(script), "exec")
        (self.root / "stage.json").touch()
        with self.assertRaises(ValueError):
            stage(self.root)


if __name__ == "__main__":
    unittest.main()
