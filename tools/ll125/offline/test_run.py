"""Subprocess controls. No editor, engine or project required."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
PROBE = """
import json, os, pathlib, sys
env = os.environ
path = pathlib.Path
plan = json.loads(path("plan.json").read_text())
mode = plan["mode"]
if sys.argv[1] == "build":
    (path(env["BLENDITY_PACKAGE"]) / "game").write_bytes(b"control")
    sys.exit(mode == "build")
out = path(env["BLENDITY_OBSERVATION"])
assert pathlib.Path(sys.argv[2]) == out.parent
second = out.parent.name == "2"
checks = dict(preview=True, metadata=True) if plan["target"] == "blender" else dict(
    movement=True, collision=True, triggers=True, effects=True)
result = dict(nonce=env["BLENDITY_NONCE"], connected=False, startup_actions=[],
              state=plan["state"], bindings=plan["bindings"], actions=plan["actions"], checks=checks)
if second:
    if mode == "drift":
        next(iter(result["state"].values()))["overrides"] = []
    if mode == "package":
        path(sys.argv[1]).write_bytes(b"changed")
    if mode == "stale":
        result["nonce"] = "old"
    if mode == "callback":
        result["actions"].append("remote")
    if mode == "connected":
        result["connected"] = True
    if mode == "binding":
        result["bindings"] = []
    if mode == "missing":
        sys.exit(0)
out.write_text(json.dumps(result))
path(env["BLENDITY_TRACE"]).write_text("control")
path(env["BLENDITY_FRAME"]).write_bytes(bytes.fromhex(
    "89504e470d0a1a0a" if second and mode == "truncated" else
    "89504e470d0a1a0a0000000d4948445200000001000000010802000000907753de0000000c49444154789c63f8cfc0000003010100c9fe92ef0000000049454e44ae426082"))
"""


class Offline(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.cwd = Path(temp.name)
        (self.cwd / "probe.py").write_text(PROBE)
        for name in ("scene.blend", "bridge"):
            (self.cwd / name).write_bytes(b"synthetic")

    def attempt(self, target, mode, name="run"):
        plan = json.loads((HERE / "README.md").read_text(encoding="utf-8").split(
            "```json")[1].split("```")[0])
        plan.update(target=target, fixture="scene.blend", bridge="bridge", mode=mode,
                    guard=[sys.executable, "-c", "pass"],
                    launch=[sys.executable, "probe.py", "{entry}", "{run}"])
        if target == "blender":
            del plan["entry"], plan["build"]
            plan.update(bindings=[], actions=[])
        else:
            plan.update(entry="game", build=[sys.executable, "probe.py", "build"])
        (self.cwd / "plan.json").write_text(json.dumps(plan))
        result = subprocess.run([sys.executable, HERE / "run.py", "plan.json", name],
                                cwd=self.cwd, capture_output=True, timeout=60)
        self.assertEqual(result.returncode, int(bool(mode)), result.stderr)
        report = json.loads((self.cwd / name / "report.json").read_text())
        if mode:
            self.assertEqual(report["status"], "failed")
        else:
            self.assertEqual(report["status"], "observations matched")
            self.assertNotEqual(report["1"]["observation.json"], report["2"]["observation.json"])
        return report

    def test_reopen(self):
        for target in ("unity", "unreal", "godot", "blender"):
            with self.subTest(target=target):
                self.attempt(target, "", target)

    def test_recovery(self):
        for mode in ("build", "package", "drift", "stale", "callback", "connected", "binding", "truncated", "missing"):
            with self.subTest(mode=mode):
                report = self.attempt("unity", mode, mode)
                self.assertEqual("1" in report, mode != "build")
        self.attempt("unity", "", "retry")
        self.assertTrue((self.cwd / "drift/report.json").exists())
