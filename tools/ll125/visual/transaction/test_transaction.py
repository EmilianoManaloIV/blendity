# SPDX-License-Identifier: GPL-2.0-or-later
"""Run directly with Python and a C++17 compiler (CXX defaults to clang++)."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from transaction import validate_run

PHASES = ("prepare", "ready", "capture", "sender", "receiver", "complete", "ack")
MAX = 2**63 - 1


def shot(tick):
    common = dict(version=1, capture_id=("a" if tick == 0 else "b") * 32,
                  scene="mansion", revision=f"r{tick}", session='a"b\\c/',
                  sequence=MAX - 1 if tick == 0 else MAX, camera="!" * 128,
                  tick=tick, rate_num=60, rate_den=1, time_us=0 if tick == 0 else 1100000,
                  eye="Mono", policy="center1-ev0-v1")
    records = {phase: common.copy() for phase in PHASES}
    for phase in ("sender", "receiver"):
        sender = phase == "sender"
        records[phase].update(
            state_before=phase, state_after=phase, linear_sha256="0" * 64,
            display_sha256="f" * 64, evaluated_tick=tick, shader_time_us=common["time_us"],
            samples=1, algorithm="path-center" if sender else "urp-center",
            seed=1 if sender else None, exposure_ev=0, view="Standard-sRGB")
    return records


def files(tick, **changes):
    return {f"{tick}/{phase}.json": json.dumps({**r, **changes}).encode()
            for phase, r in shot(tick).items()}


class Transactions(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory(dir=HERE)
        cls.addClassCleanup(scratch.cleanup)
        cls.base = Path(scratch.name)
        cls.exe = cls.base / "transaction.exe"
        subprocess.run([os.environ.get("CXX", "clang++"), "-std=c++17",
                        HERE / "test_transaction.cpp", "-o", cls.exe], cwd=cls.base, check=True)

    def check_pair(self, changes, accept=False):
        with tempfile.TemporaryDirectory(dir=self.base) as tmp:
            root = Path(tmp)
            for name, raw in {**files(0), **files(66), **changes}.items():
                if raw is not None:
                    path = root / name
                    path.parent.mkdir(exist_ok=True)
                    path.write_bytes(raw)
            native = subprocess.run([self.exe, root], capture_output=True, text=True)
            if not accept:
                with self.assertRaises(ValueError):
                    validate_run(root)
                self.assertEqual(native.returncode, 1, native.stderr)
                return
            self.assertEqual(native.returncode, 0, native.stderr)
            self.assertEqual(validate_run(root), (shot(0), shot(66)))
            lines = native.stdout.splitlines()
            self.assertEqual(len(lines), 14)
            for idx, line in enumerate(lines):
                phase, data = line.split(" ", 1)
                self.assertEqual(phase, sorted(PHASES)[idx % 7])
                self.assertEqual(json.loads(data), shot(0 if idx < 7 else 66)[phase])

    def test_complete_pair_with_exact_sequences_and_escaped_tokens(self):
        self.check_pair({}, accept=True)
        raw = files(66)["66/ack.json"].replace(b"mansion", b"man\\u0073ion")
        self.check_pair({"66/ack.json": raw.ljust(16384)}, accept=True)
        self.check_pair({"66/ack.json": raw.ljust(16385)})

    def test_every_phase_required_and_bound_to_one_session(self):
        for phase in PHASES:
            name = f"66/{phase}.json"
            for raw in (None, files(66, session="other")[name]):
                with self.subTest(phase=phase, missing=raw is None):
                    self.check_pair({name: raw})

    def test_abort_overrides_completed_pair(self):
        for marker in ("pilot.abort", "0/sender.abort", "66/receiver.abort"):
            with self.subTest(marker=marker):
                self.check_pair({marker: b""})

    def test_stale_pair_or_invalid_binding_even_when_all_phases_agree(self):
        for change in (dict(sequence=MAX - 1), dict(sequence=1), dict(sequence=MAX + 1),
                       dict(capture_id="a"*32), dict(capture_id="B"*32), dict(revision="r0"),
                       dict(camera="other"), dict(session="other"), dict(revision="x"*129),
                       dict(revision=""), dict(revision="a b"), dict(revision="\u00ff"),
                       dict(time_us=1099999), dict(rate_num=59), dict(rate_den=2), dict(eye="Left"),
                       dict(policy="auto"), dict(scene="other"), dict(version=True),
                       dict(version=1.0), dict(version="1"), dict(extra="field")):
            with self.subTest(change=change):
                self.check_pair(files(66, **change))
        self.check_pair(files(0, sequence=0))
        wrong = files(0, sequence=MAX, revision="r66", capture_id="b" * 32)
        self.check_pair({"66/" + name[2:]: data for name, data in wrong.items()})

    def test_both_saves_must_have_real_observations_and_exact_controls(self):
        for phase in ("sender", "receiver"):
            for field, value in (("state_after", "changed"), ("linear_sha256", "A"*64),
                                 ("display_sha256", "f"*63), ("evaluated_tick", 0),
                                 ("shader_time_us", 1100001), ("shader_time_us", 0),
                                 ("samples", 2), ("samples", True),
                                 ("algorithm", "urp-center" if phase == "sender" else "path-center"),
                                 ("seed", None if phase == "sender" else 1),
                                 ("exposure_ev", 1), ("exposure_ev", False),
                                 ("view", "Filmic"), ("extra", 1)):
                with self.subTest(phase=phase, field=field, value=value):
                    r = shot(66)[phase]
                    r[field] = value
                    self.check_pair({f"66/{phase}.json": json.dumps(r).encode()})
            r = shot(66)[phase]
            del r["seed"]
            self.check_pair({f"66/{phase}.json": json.dumps(r).encode()})

    def test_malformed_or_ambiguous_json(self):
        name = "0/ready.json"
        raw = files(0)[name]
        for data in (b"", raw[:-1], raw+b"{}", raw+b"\x00", b"\xef\xbb\xbf"+raw,
                     raw[:-1]+b",}", b'{"version":1,'+raw[1:], b'{"v\\u0065rsion":1,'+raw[1:],
                     raw.replace(b"Mono", b"\xff"), raw.replace(b"Mono", b"\\u00X0"),
                     raw.replace(b": 0,", b": -0,"), raw.replace(b": 0,", b": 00,"),
                     raw.replace(b": 0,", b": NaN,")):
            with self.subTest(data=data):
                self.check_pair({name: data})


if __name__ == "__main__":
    unittest.main()
