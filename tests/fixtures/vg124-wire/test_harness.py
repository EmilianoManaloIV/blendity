# SPDX-License-Identifier: GPL-2.0-or-later
"""Acceptance checks for receiver case generation, trace comparison and replay."""

from concurrent.futures import ThreadPoolExecutor
import copy
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / "tools/vg124/receivers"
SOURCES = Path(os.environ.get("VG124_SOURCES", ROOT / "tests/fixtures/vg124"))
SCRATCH = os.environ.get("VG124_SCRATCH")
SCENES = ("lobby", "mansion", "disconnected", "floors", "courtyard", "stairs", "stress")

sys.path.insert(0, str(TOOLS))
from harness import compare, deliver
sys.path.pop(0)


def cli(*args):
    return subprocess.run(
        [sys.executable, "-B", str(TOOLS / "harness.py"), *map(str, args)],
        cwd=ROOT, capture_output=True, text=True, timeout=60, check=False,
    )


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def read_lines(path):
    return [json.loads(line) for line in path.read_bytes().splitlines()]


def trace():
    return {
        "owners": ["2", "10"],
        "events": [[1, "200", "100", "Enter"], [7, "200", "100", "Exit"]],
        "weights": [["200", "100", [0, 0.5, 1, 1, 1, 1, 0.5, 0]]],
        "actions": [],
    }


class ReceiverCaseTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory(prefix="vg124-cases-", dir=SCRATCH)
        cls.addClassCleanup(scratch.cleanup)
        cls.scratch = Path(scratch.name)
        cls.cases = cls.scratch / "cases"
        result = cli("generate", "--sources", SOURCES, "--out", cls.cases)
        if result.returncode != 0:
            raise AssertionError(f"generate failed with VG124_SOURCES={SOURCES}\n{result.stderr}")

    def test_all_reference_scenes_preserve_order_and_produce_valid_box_payloads(self):
        for name in SCENES:
            with self.subTest(scene=name):
                scene = read_json(SOURCES / f"{name}.json")
                actual = read_json(self.cases / f"{name}.json")
                owners = sorted({b["owner"] for b in scene["boxes"]}, key=int)
                self.assertEqual(actual, dict(scene["expected"], owners=owners, actions=[]))
                records = read_lines(self.cases / f"{name}.jsonl")
                stream = read_lines(self.cases / f"{name}.stream")
                self.assertEqual([m["t"] for m in stream[:2]], ["hello", "sync"])
                self.assertEqual(stream[0]["protocol"], "blendity-livelink/1")
                self.assertEqual(stream[1]["objects"], len(owners))
                self.assertEqual([m["id"] for m in stream[2:2 + len(owners)]], list(map(int, owners)))
                self.assertTrue(all(m["t"] == "object" for m in stream[2:2 + len(owners)]))
                self.assertEqual(stream[2 + len(owners)]["t"], "sync_end")
                self.assertEqual(stream[3 + len(owners):], records)

                expected_groups = [g["id"] for g in scene["groups"]]
                self.assertEqual(list(dict.fromkeys(m["group"] for m in records)), expected_groups)
                self.assertTrue(all(m["t"] == "vg1" and m["op"] == "set" for m in records))
                boxes = {b["part"]: b for b in scene["boxes"]}
                for group in scene["groups"]:
                    chunks = [m for m in records if m["group"] == group["id"]]
                    self.assertEqual([m["index"] for m in chunks], list(range(len(chunks))))
                    self.assertTrue(all(m["count"] == len(chunks) and m["seq"] == "1" for m in chunks))
                    if name == "stress":
                        self.assertGreater(len(chunks), 1)
                    members = [member for m in chunks for member in m["members"]]
                    self.assertEqual([member["id"] for member in members], group["parts"])
                    for chunk in chunks:
                        effect, = chunk["effects"]
                        self.assertEqual(chunk["profiles"], [effect["id"]])
                        self.assertEqual((effect["purpose"], effect["key"]), ("audio", "unbound"))
                        self.assertEqual(effect["fields"]["gain"], {"type": "number", "value": 0.5})
                    for member in members:
                        box = boxes[member["id"]]
                        self.assertEqual(member["owner"], box["owner"])
                        self.assertEqual(member["shape"], "box")
                        self.assertIs(member["enabled"], True)
                        lo, hi = box["bounds"][:3], box["bounds"][3:]
                        self.assertEqual(member["half"], [(b - a) / 2 for a, b in zip(lo, hi)])
                        self.assertEqual(
                            member["local"], [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                                              *((a + b) / 2 for a, b in zip(lo, hi)), 1],
                        )

    def test_negative_streams_exercise_arbitration_and_never_report_active_callbacks(self):
        signatures = {
            "reorder": [("set", "1", 1, 2), ("set", "1", 0, 2)],
            "partial": [("set", "1", 0, 1), ("set", "2", 0, 2)],
            "duplicate": [("set", "1", 0, 1)],
            "missing-owner": [("set", "1", 0, 1)],
            "disabled": [("set", "1", 0, 1)],
            "late": [("remove", "2", None, None), ("set", "1", 0, 1)],
            "old-peer": [],
            "retired": [("set", "1", 0, 1), ("remove", "2", None, None)],
        }
        lobby_owners = read_json(self.cases / "lobby.json")["owners"]
        for name, signature in signatures.items():
            with self.subTest(case=name):
                expected = read_json(self.cases / f"{name}.json")
                self.assertEqual(expected, dict(owners=lobby_owners, events=[], weights=[], actions=[]))
                stream = read_lines(self.cases / f"{name}.stream")
                records = read_lines(self.cases / f"{name}.jsonl")
                self.assertEqual([m for m in stream if m["t"] == "vg1"], records)
                self.assertEqual(
                    [(m["op"], m["seq"], m.get("index"), m.get("count")) for m in records],
                    signature,
                )
        duplicate, = read_lines(self.cases / "duplicate.jsonl")
        a, b = duplicate["members"]
        self.assertEqual(a["id"], b["id"])
        missing, = read_lines(self.cases / "missing-owner.jsonl")
        self.assertTrue(all(m["owner"] not in lobby_owners for m in missing["members"]))
        disabled, = read_lines(self.cases / "disabled.jsonl")
        self.assertTrue(all(m["enabled"] is False for m in disabled["members"]))

    def test_generation_refuses_existing_output_and_leaves_missing_sources_unwritten(self):
        before = (self.cases / "lobby.json").read_bytes()
        result = cli("generate", "--sources", SOURCES, "--out", self.cases)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual((self.cases / "lobby.json").read_bytes(), before)

        destination = self.scratch / "untouched"
        result = cli("generate", "--sources", self.scratch / "missing", "--out", destination)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(destination.exists())

    def test_invalid_late_fixture_never_leaves_partial_generation(self):
        sources = self.scratch / "invalid-sources"
        sources.mkdir()
        for name in SCENES:
            source = read_json(SOURCES / f"{name}.json")
            if name == "stress":
                source["boxes"][0]["bounds"][3] = source["boxes"][0]["bounds"][0]
            (sources / f"{name}.json").write_text(json.dumps(source), encoding="utf-8")
        destination = self.scratch / "incomplete-cases"
        result = cli("generate", "--sources", sources, "--out", destination)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("degenerate bounds", result.stderr)
        self.assertFalse(destination.exists())


class TraceTests(unittest.TestCase):
    def test_equal_counts_do_not_hide_missing_owner_duplicates_reordering_or_stale_action(self):
        reference = trace()
        for section, changed in (
            ("owners", ["2", "11"]),
            ("events", [reference["events"][0]] * 2),
            ("events", list(reversed(reference["events"]))),
            ("weights", [["201", "100", reference["weights"][0][2]]]),
        ):
            with self.subTest(section=section, changed=changed):
                actual = dict(reference, **{section: changed})
                self.assertEqual(len(reference[section]), len(actual[section]))
                with self.assertRaises(ValueError):
                    compare(reference, actual)

        reference["actions"] = [[7, "200", "100", "Exit", "gain_off"]]
        compare(reference, copy.deepcopy(reference))
        actual = dict(reference, actions=[[7, "200", "100", "Exit", "stale_gain_off"]])
        with self.assertRaisesRegex(ValueError, "actions differ"):
            compare(reference, actual)

    def test_only_normalized_weight_values_allow_point_zero_one_error(self):
        actual = copy.deepcopy(trace())
        actual["weights"][0][2][1] = 0.51
        compare(trace(), actual)
        actual["weights"][0][2][1] = 0.511
        with self.assertRaises(ValueError):
            compare(trace(), actual)
        actual = copy.deepcopy(trace())
        actual["events"][0][0] = True
        with self.assertRaises(ValueError):
            compare(trace(), actual)

    def test_matching_malformed_traces_are_rejected(self):
        reference = trace()
        for section, malformed in (
            ("owners", ["2", "2"]),
            ("events", ["entered"]),
            ("events", [reference["events"][0]] * 2),
            ("actions", [None]),
            ("weights", [["200", "100", [float("nan")]]]),
        ):
            with self.subTest(section=section, malformed=malformed):
                broken = dict(reference, **{section: malformed})
                with self.assertRaises(ValueError):
                    compare(broken, broken)

    def test_cli_rejects_duplicate_keys_even_when_the_same_file_is_compared(self):
        with tempfile.TemporaryDirectory(prefix="vg124-traces-", dir=SCRATCH) as directory:
            destination = Path(directory) / "traces.json"
            payload = json.dumps(trace())
            destination.write_text(payload, encoding="utf-8")
            valid = cli("compare", destination, destination)
            self.assertEqual(valid.returncode, 0, valid.stderr)
            destination.write_text('{"owners":[],' + payload[1:], encoding="utf-8")
            duplicate = cli("compare", destination, destination)
            self.assertNotEqual(duplicate.returncode, 0)


class PackageTests(unittest.TestCase):
    def test_all_engine_packages_contain_the_project_relative_descriptor(self):
        descriptors = {
            "unity": "Packages/com.blendity.livelink/package.json",
            "unreal": "Plugins/BlendityLiveLink/BlendityLiveLink.uplugin",
            "godot": "addons/blendity_livelink/plugin.cfg",
            "blender": "blendity_livelink/__init__.py",
        }
        with tempfile.TemporaryDirectory(prefix="vg124-packages-", dir=SCRATCH) as directory:
            for engine, descriptor in descriptors.items():
                with self.subTest(engine=engine):
                    out = Path(directory) / engine
                    result = cli("package", engine, "--out", out)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    stage = out / "project"
                    expected = (stage / descriptor).read_bytes()
                    self.assertTrue(expected)
                    archive = out / f"{engine}.zip"
                    with ZipFile(archive) as z:
                        self.assertIsNone(z.testzip())
                        self.assertEqual(z.read(descriptor), expected)
                        self.assertGreater(len([item for item in z.infolist() if not item.is_dir()]), 1)

                    sentinel = stage / "owner-data.txt"
                    sentinel.write_bytes(b"keep")
                    result = cli("package", engine, "--out", out)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertEqual(sentinel.read_bytes(), b"keep")
                    self.assertEqual((stage / descriptor).read_bytes(), expected)


class ReplayTests(unittest.TestCase):
    hello = b'{"t":"hello","protocol":"blendity-livelink/1"}\n'
    sync = b'{"t":"sync","objects":0}\n{"t":"sync_end"}\n'
    retirement = b'{"t":"vg1","op":"remove","group":"100","seq":"2"}\n'
    modern = b'{"t":"client","app":"Godot 4","vg":1}\n'
    legacy = b'{"t":"client","app":"Godot 4"}\n'

    def exchange(self, body, client_hello, refused=False):
        server, client = socket.socketpair()

        def run():
            with server:
                server.settimeout(5)
                deliver(server, "godot", self.hello + body)

        with client, ThreadPoolExecutor(max_workers=1) as executor:
            client.settimeout(5)
            result = executor.submit(run)
            with client.makefile("rb") as wire:
                self.assertEqual(wire.readline(), self.hello)
                client.sendall(client_hello)
                client.shutdown(socket.SHUT_WR)
                captured = wire.read()
            if refused:
                self.assertEqual(captured, b"")
                with self.assertRaises(ValueError):
                    result.result(timeout=5)
            else:
                result.result(timeout=5)
            return captured

    def test_offering_vg1_receives_the_exact_ordered_stream(self):
        body = self.sync + self.retirement
        self.assertEqual(self.exchange(body, self.modern), body)

    def test_old_peer_receives_only_the_legacy_fixture(self):
        self.assertEqual(self.exchange(self.sync, self.legacy), self.sync)
        self.exchange(self.sync + self.retirement, self.legacy, refused=True)

    def test_spacing_in_vg1_records_does_not_bypass_capability_check(self):
        spaced = json.dumps(json.loads(self.retirement)).encode("utf-8") + b"\n"
        self.exchange(self.sync + spaced, self.legacy, refused=True)

    def test_wrong_engine_or_boolean_offer_is_refused(self):
        for bad_hello in (
            b'{"t":"client","app":"Unity","vg":1}\n',
            b'{"t":"client","app":"Godot 4","vg":true}\n',
        ):
            with self.subTest(hello=bad_hello):
                self.exchange(self.sync + self.retirement, bad_hello, refused=True)


if __name__ == "__main__":
    unittest.main()
