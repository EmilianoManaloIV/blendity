# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU checks for the Blender volume harness. No Blender process or socket is used."""
from collections import Counter, deque
from contextlib import ExitStack
from copy import deepcopy
import hashlib
import importlib
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from types import ModuleType, SimpleNamespace
import unittest
from unittest.mock import Mock, patch
import sys

ROOT = Path(__file__).resolve().parents[1]
PHASES = {
    "controls": "mansion enabled triggerOff primitiveOff meshOff disabled disabledReconnect restored".split(),
    "wall": ["before", "reconnected", "refreshed"],
    "legacy": ["legacy"],
    "effects": ["effects", "changed"],
}
BRIDGE = ROOT / "bridges/blender"
with patch.object(sys, "path", [
    str(ROOT / "tools/ll125/volumes/probes"),
    str(ROOT / "tools/vg124/live"),
    str(BRIDGE),
    *sys.path,
]):
    import blive
    from vg124_test import GROUP, ROOM


HELLO = dict(t="hello", protocol="blendity-livelink/1")


def records(*messages):
    return b"".join((json.dumps({"t": msg} if isinstance(msg, str) else msg) + "\n").encode()
                    for msg in messages)


def full_sync(*owners):
    return records(HELLO, dict(t="sync", objects=len(owners)),
                   *(dict(t="object", id=oid) for oid in owners), "sync_end")


def matrix(x=0, y=0, z=0):
    return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]]


class Collection(dict):
    name = "Local"


class Object(dict):
    def __init__(self, name, position=(0, 0, 0), **properties):
        super().__init__(properties)
        self.name = name
        self.type = "MESH"
        self.matrix_local = matrix(*position)
        self.matrix_world = matrix(*position)
        self.scale = (1, 1, 1)
        self.parent = None
        self.users_collection = [Collection()]

    @property
    def dimensions(self):
        return self.scale


class Applier:
    """Minimal scene bookkeeping double. The probe uses the real stream parser."""
    def __init__(self, scene):
        self.objects = {obj["blendity_id"]: obj for obj in scene.objects if "blendity_id" in obj}
        self.counts = Counter()
        self.seen = None

    def apply(self, msg, attachment):
        kind = msg["t"]
        self.counts[kind] += 1
        if kind == "sync":
            self.seen = set()
        if kind == "sync_end":
            self.seen = None


class Connection:
    def __init__(self, chunks):
        self.chunks = deque(chunks)
        self.sent = b""
        self.eof = False

    def __enter__(self):
        return self

    def __exit__(self, *exception):
        pass

    def sendall(self, data):
        self.sent += data

    def getsockname(self):
        return ("127.0.0.1", 12349)

    def recv(self, size):
        data = self.chunks.popleft()
        self.eof = not data
        return data


class BlenderProbe(unittest.TestCase):
    def setUp(self):
        resources = self.resources = ExitStack()
        self.addCleanup(resources.close)
        self.scratch = Path(resources.enter_context(TemporaryDirectory())).resolve()
        self.scene = SimpleNamespace(objects=[], view_settings=SimpleNamespace(exposure=-1.0))
        self.context = SimpleNamespace(scene=self.scene, view_layer=SimpleNamespace(update=Mock()))
        self.wm = SimpleNamespace(save_as_mainfile=Mock(), open_mainfile=Mock())
        bpy = SimpleNamespace(context=self.context, ops=SimpleNamespace(
            mesh=SimpleNamespace(primitive_cube_add=self.add_cube), wm=self.wm))
        package = ModuleType("blendity_livelink")
        package.__path__ = [str(BRIDGE / "blendity_livelink")]
        self.apply = ModuleType("blendity_livelink.apply")
        self.apply.Applier = Applier
        resources.enter_context(patch.dict(sys.modules, {
            "bpy": bpy, "blendity_livelink": package, "blendity_livelink.apply": self.apply,
        }))
        self.vg124 = importlib.import_module("blendity_livelink.vg124")
        self.clock = 0
        resources.enter_context(patch.object(blive, "time", SimpleNamespace(
            monotonic=self.monotonic, sleep=lambda seconds: None)))
        self.connect = Mock()
        resources.enter_context(patch.object(blive, "socket", SimpleNamespace(
            create_connection=self.connect)))
        self.select = Mock()
        resources.enter_context(patch.object(blive, "select", SimpleNamespace(select=self.select)))

    def monotonic(self):
        self.clock += .25
        return self.clock

    def add_cube(self, *, size, location):
        self.assertEqual(size, 1)
        self.context.object = Object("Local box", location)
        self.scene.objects.append(self.context.object)

    def case(self, name, supplement=True, directory=None):
        root = (directory or self.scratch) / name
        root.mkdir()
        (root / "port.txt").write_text("12340", encoding="ascii")
        (root / "tick.txt").write_text("1", encoding="ascii")
        env = patch.dict(os.environ, {"VG_FOLDER": str(root), "VG_RUN": str(root), "VG_CASE": name,
                                "VG_OFFLINE": "", "VG_SUPPLEMENT": "1" if supplement else ""})
        self.resources.enter_context(env)
        if supplement and name not in ("mixed", "freight"):
            plan = dict(case=name, revision="a" * 40, binary="b" * 64, session="01ab",
                        reconnectedSession="02cd", phases=PHASES[name])
            (root / "plan.json").write_text(json.dumps(plan), encoding="utf8")
        return root

    def journal(self, root, topic):
        return [json.loads(line) for line in
                (root / "blender" / (topic + ".jsonl")).read_text(encoding="utf8").splitlines()]

    def owner(self, oid, collider=None):
        obj = Object("Owner " + str(oid), position=(oid, 1, 2), blendity_id=oid)
        if collider is not None:
            obj["blendity_collider"] = json.dumps(collider)
        self.scene.objects.append(obj)
        return obj

    def poll(self, connection, action):
        def poll(pending, _, __, timeout):
            if connection.chunks:
                return (pending, [], [])
            action()
            return (pending if connection.chunks else [], [], [])
        self.select.side_effect = poll

    def test_baseline_snapshot_and_ack_without_opt_in(self):
        root = self.case("mansion", supplement=False)
        self.owner(10, dict(t="colliderSet", parts=[dict(part="1", trigger=True)]))
        payload = full_sync(10)
        sock = Connection([payload])
        self.connect.return_value = sock

        def complete():
            if (root / "blender-1.ok").exists():
                (root / "done.txt").touch()

        self.poll(sock, complete)
        blive.main()
        self.assertEqual((root / "blender.wire").read_bytes(), payload)
        self.assertEqual((root / "blender-1.ok").read_bytes(), b"")
        self.assertEqual(json.loads((root / "blender-1.json").read_bytes()),
                         dict(parts=[["10", "1", True]], meshes=[], groups=[], members=[],
                              tick=1, syncEvents=[], actions=[]))
        self.assertFalse((root / "blender").exists())

    def test_mixed_journals_six_native_samples_and_retains_baseline(self):
        root = self.case("mixed")
        obj = self.owner(10)
        obj["blendity_vg1"] = json.dumps(dict(groups=[
            dict(group="100", enabled=True, profiles=["42"],
                 members=[dict(owner="10", id="31", shape="box", enabled=True)])]))
        sock = Connection([full_sync(10)])
        self.connect.return_value = sock
        tick = 1

        def advance():
            nonlocal tick
            ack = root / f"blender-{tick}.ok"
            if not ack.exists():
                return
            self.assertEqual(ack.read_bytes(), b"")
            self.assertEqual(len(self.journal(root, "mixed")), tick)
            state = json.loads((root / f"blender-{tick}.json").read_bytes())
            self.assertEqual(state["tick"], tick)
            if tick == 6:
                (root / "done.txt").touch()
                sock.chunks.append(b"")
                return
            tick += 1
            (root / "tick.txt").write_text(str(tick), encoding="ascii")
            obj.matrix_world = matrix(tick, 4, 5)
            sock.chunks.append(records(dict(t="transform", id=10)))

        self.poll(sock, advance)
        blive.main()
        rows = self.journal(root, "mixed")
        self.assertEqual([row["tick"] for row in rows], list(range(1, 7)))
        self.assertEqual({row["session"] for row in rows}, {root.as_posix()})
        for row in rows:
            self.assertTrue(row["data"]["independentSolid"])
            raw = json.loads((root / row["raw"]).read_bytes())
            self.assertEqual(raw["owners"]["10"]["vg1"]["groups"][0]["profiles"], ["42"])
            self.assertIsNone(raw["owners"]["10"]["collider"])
        last_raw = json.loads((root / rows[-1]["raw"]).read_bytes())
        self.assertEqual(last_raw["owners"]["10"]["world"], matrix(6, 4, 5))
        self.assertFalse((root / "blender/events.jsonl").exists())
        self.assertEqual(len(self.journal(root, "gaps")), 6)

    def test_profile_links_and_disabled_versus_missing_owner(self):
        root = self.case("controls")
        (root / "blender").mkdir()
        obj = self.owner(10)
        obj["blendity_vg1"] = json.dumps(dict(groups=[
            dict(group="101", name="Alarm", profiles=["43"], enabled=False),
            dict(group="100", name="Gallery", profiles=["42"], enabled=True),
        ]))
        transport = dict(port=12340, capabilities=["vg124"], syncEnd=True)
        blive.observe(root, "controls", 1, "01ab", 1, transport)
        data = self.journal(root, "mansion")[0]["data"]
        self.assertEqual(data["profiles"], [["100", "42"], ["101", "43"]])
        self.assertNotIn("labels", data)
        self.owner(20, dict(t="colliderSet", parts=[dict(part="1", trigger=True)]))
        self.owner(21)
        blive.observe(root, "controls", 2, "01ab", 1, transport)
        data = self.journal(root, "toggles")[0]["data"]
        self.assertIs(data["trigger"], True)
        self.assertIs(data["primitive"], False)
        self.assertNotIn("mesh", data)
        self.assertIn("missing", self.journal(root, "gaps")[-1]["data"]["reason"])

    def test_legacy_offer_is_captured_without_volume_capability(self):
        root = self.case("legacy")
        self.owner(10)
        payload = full_sync(10)
        sock = Connection([payload[:51], payload[51:]])
        self.connect.return_value = sock

        def complete():
            if (root / "blender-1.ok").exists():
                self.assertTrue(self.journal(root, "legacy")[0]["data"]["traffic"])
                (root / "done.txt").touch()
                sock.chunks.append(b"")

        self.poll(sock, complete)
        blive.main()
        self.assertNotIn("vg", json.loads(sock.sent))
        self.assertEqual((root / "blender/1.hello").read_bytes(), sock.sent)
        self.assertEqual((root / "blender.wire").read_bytes(), payload)
        data = self.journal(root, "sessions")[0]["data"]
        self.assertNotIn("vg124", data["capabilities"])
        self.assertTrue(data["syncEnd"])
        self.assertEqual(data["syncedOwners"], [10])
        self.assertEqual((root / "blender-1.ok").read_text(encoding="ascii"), "01ab")
        self.assertNotIn("actions", self.journal(root, "legacy")[0]["data"])

    def test_incomplete_sync_is_rejected_without_ack(self):
        root = self.case("legacy")
        sock = Connection([full_sync(10).removesuffix(records("sync_end")) + b'{"t":"sync_', b""])
        self.connect.return_value = sock
        self.poll(sock, lambda: None)
        with self.assertRaises(ValueError):
            blive.main()
        self.assertFalse((root / "blender-1.ok").exists())

    def test_framed_invalid_sync_inventories_cannot_ack(self):
        owner = dict(t="object", id=10)
        begin = dict(t="sync", objects=1)
        cases = {
            "missing_owner": (dict(begin, objects=2), owner, "sync_end"),
            "duplicate_owner": (dict(begin, objects=2), owner, owner, "sync_end"),
            "nested_sync": (begin, owner, begin, owner, "sync_end"),
            "unmatched_end": ("sync_end",),
        }
        for name, messages in cases.items():
            with self.subTest(name=name):
                directory = self.scratch / name
                directory.mkdir()
                root = self.case("legacy", directory=directory)
                self.owner(10)
                sock = Connection([records(HELLO, *messages)])
                self.connect.return_value = sock
                ack = root / "blender-1.ok"
                self.poll(sock, lambda: sock.chunks.append(b"") if ack.exists() else None)
                with self.assertRaises(ValueError):
                    blive.main()
                self.assertFalse(ack.exists())
                self.assertFalse((root / "blender/1.raw.json").exists())

    def test_skipped_tick_and_spent_run_are_rejected(self):
        root = self.case("legacy")
        sock = Connection([full_sync()])
        self.connect.return_value = sock
        self.poll(sock, lambda: None)
        (root / "tick.txt").write_text("2", encoding="ascii")
        with self.assertRaises(ValueError):
            blive.main()
        self.assertFalse((root / "blender-1.ok").exists())
        (root / "blender-1.ok").write_text("old", encoding="ascii")
        with self.assertRaises(ValueError):
            blive.main()
        self.connect.assert_called_once()

    def test_tick_regression_cannot_ack_a_new_observation(self):
        root = self.case("controls")
        (root / "blender").mkdir()
        sock = Connection([full_sync(10)])
        self.connect.return_value = sock
        next_tick = iter((("blender-1.ok", 2), ("blender-2.ok", 1)))
        ack, tick = next(next_tick)

        def advance():
            nonlocal ack, tick
            if ack is not None and (root / ack).exists():
                (root / "tick.txt").write_text(str(tick), encoding="ascii")
                ack, tick = next(next_tick, (None, None))

        self.poll(sock, advance)
        with self.assertRaisesRegex(ValueError, "regressed volume tick"):
            blive.connect(root, "controls", 1, 1, 3, "01ab", False)
        self.assertTrue((root / "blender-2.ok").exists())
        self.assertFalse((root / "blender-3.ok").exists())

    def test_reconnect_without_fresh_sync_cannot_ack(self):
        root = self.case("wall")
        (root / "blender").mkdir()
        (root / "blender.closed").write_text("01ab", encoding="ascii")
        (root / "port2.txt").write_text("12341", encoding="ascii")
        (root / "tick.txt").write_text("2", encoding="ascii")
        self.owner(10)  # stale owner from the first connection
        sock = Connection([records(HELLO, dict(t="object", id=10)), b""])
        self.connect.return_value = sock
        self.poll(sock, lambda: None)
        with self.assertRaises(ValueError):
            blive.connect(root, "wall", 2, 2, 3, "02cd", False)
        self.assertFalse((root / "blender-2.ok").exists())

    def test_old_wire_is_rejected_before_connecting(self):
        root = self.case("legacy")
        stale = root / "blender.wire"
        stale.write_bytes(b"old")
        with self.assertRaises(ValueError):
            blive.main()
        self.connect.assert_not_called()
        self.assertEqual(stale.read_bytes(), b"old")

    def test_wrong_protocol_hello_cannot_authorize_ack(self):
        root = self.case("legacy")
        self.owner(10)
        bad_hello = records(dict(HELLO, protocol="another-protocol"))
        sock = Connection([bad_hello + full_sync(10).removeprefix(records(HELLO))])
        self.connect.return_value = sock

        def finish():
            if self.clock > 25 or (root / "blender-1.ok").exists():
                (root / "done.txt").touch()
                sock.chunks.append(b"")

        self.poll(sock, finish)
        with self.assertRaises(ValueError):
            blive.main()
        self.assertFalse((root / "blender-1.ok").exists())

    def test_wall_refresh_and_fresh_offline_read_keep_manual_identity(self):
        root = self.case("wall")
        owner = self.owner(10)
        parts = [dict(part=str(i), shape="box", trigger=False, center=[-i, 0, 0])
                 for i in reversed(range(1, 67))]

        def collider():
            owner["blendity_collider"] = json.dumps(dict(t="colliderSet", parts=parts))

        collider()
        payload = full_sync(10)
        first = Connection([payload])
        second = Connection([payload])
        saved = b"test-only mock save bytes"
        saved_objects = []

        def reopen(filepath, **kwargs):
            self.assertEqual(Path(filepath).read_bytes(), saved)
            self.context.scene.objects = deepcopy(saved_objects)
            return {"FINISHED"}

        self.wm.open_mainfile.side_effect = reopen

        def connect(address, timeout):
            if address[1] == 12340:
                return first
            self.assertEqual(address[1], 12341)
            self.assertTrue(first.eof)
            self.assertEqual((root / "blender.closed").read_text(encoding="ascii"), "01ab")
            return second

        def save(filepath, **kwargs):
            self.assertFalse((root / "blender-3.ok").exists())
            self.assertTrue(kwargs["copy"])
            Path(filepath).write_bytes(saved)
            saved_objects.extend(deepcopy(self.scene.objects))
            return {"FINISHED"}

        def advance(pending, _, __, timeout):
            current = pending[0]
            if not current.chunks:
                if current is first and (root / "blender-1.ok").exists():
                    self.assertFalse((root / "blender.closed").exists())
                    first.chunks.append(b"")
                    (root / "port2.txt").write_text("12341", encoding="ascii")
                    (root / "tick.txt").write_text("2", encoding="ascii")
                if current is second and (root / "blender-3.ok").exists():
                    (root / "done.txt").touch()
                    second.chunks.append(b"")
                elif current is second and (root / "blender-2.ok").exists() and parts[-1]["center"][0] == -1:
                    parts[-1]["center"][0] = -.75
                    collider()
                    (root / "tick.txt").write_text("3", encoding="ascii")
                    second.chunks.append(records(dict(t="object", id=10)))
            return (pending if current.chunks else [], [], [])

        self.connect.side_effect = connect
        self.select.side_effect = advance
        self.wm.save_as_mainfile.side_effect = save
        blive.main()
        self.assertEqual((root / "blender.wire").read_bytes(), payload)
        self.assertEqual((root / "blender-2.wire").read_bytes(), payload + records(dict(t="object", id=10)))
        for n, sock in enumerate((first, second), 1):
            self.assertEqual((root / f"blender/{n}.hello").read_bytes(), sock.sent)
        self.assertEqual([row["session"] for row in self.journal(root, "wall")],
                         ["01ab", "02cd", "02cd"])
        self.assertEqual([(root / f"blender-{tick}.ok").read_text(encoding="ascii")
                          for tick in (1, 2, 3)], ["01ab", "02cd", "02cd"])
        with patch.dict(os.environ, {"VG_CASE": "offline", "VG_OFFLINE": "1"}):
            with self.assertRaises(ValueError):
                blive.main()
            self.wm.open_mainfile.assert_not_called()
            self.scene.objects.clear()
            with patch.object(blive, "os", SimpleNamespace(environ=os.environ,
                                                           getpid=lambda: os.getpid() + 1)):
                project = root / "blender/wall.blend"
                project.write_bytes(saved + b"changed")
                with self.assertRaises(ValueError):
                    blive.main()
                self.wm.open_mainfile.assert_not_called()
                project.write_bytes(saved)
                blive.main()
        self.wm.open_mainfile.assert_called_once()
        self.assertFalse(self.wm.open_mainfile.call_args.kwargs["use_scripts"])
        self.assertEqual(self.connect.call_count, 2)
        self.assertFalse((root / "blender-4.ok").exists())
        rows = self.journal(root, "wall")
        self.assertEqual([row["data"]["parts"] for row in rows], [[str(i) for i in range(1, 67)]] * 4)
        self.assertEqual([row["data"]["firstXmm"] for row in rows], [1000, 1000, 750, 750])
        self.assertEqual(len({row["data"]["manualId"] for row in rows}), 1)
        self.assertEqual([row["data"]["manualCenterMm"] for row in rows], [125] * 4)
        self.assertIs(rows[-1]["data"]["manualManaged"], False)
        self.assertIs(rows[-1]["data"]["networkConnected"], False)
        self.assertEqual((rows[-1]["session"], rows[-1]["generation"]), ("offline", 0))
        self.assertEqual(rows[-1]["data"]["savedSha256"], hashlib.sha256(saved).hexdigest())
        self.assertEqual(rows[-2]["data"]["savedSha256"], rows[-1]["data"]["savedSha256"])

    def test_exposure_records_real_preview_warnings_and_restoration(self):
        root = self.case("effects")
        (root / "blender").mkdir()
        owner = self.owner(31)
        receiver = self.vg124.Receiver({31: owner}.get)
        hall = dict(id="42", key="hall", label="Hall", purpose="post_processing",
                    version=1, fields={"exposure": dict(type="number", value=2)})
        member = dict(ROOM, owner="31", id="31", enabled=True)
        transport = dict(port=12340, capabilities=["vg124"], syncEnd=True)
        receiver.accept(dict(GROUP, profiles=["42"], effects=[hall], members=[member]))
        blive.observe(root, "effects", 1, "01ab", 1, transport)
        changed = dict(hall, fields={"exposure": dict(type="number", value=3)})
        receiver.accept(dict(GROUP, seq="2", profiles=["42"], effects=[changed], members=[member]))
        blive.observe(root, "effects", 2, "01ab", 1, transport)
        rows = self.journal(root, "effects")
        self.assertEqual(rows[0]["data"]["camera"], ["local", "hall", "local", "local"])
        self.assertEqual(rows[1]["data"]["camera"], ["local"])
        for row in rows:
            raw = json.loads((root / row["raw"]).read_bytes())
            for label, result in raw["preview"].items():
                self.assertEqual((result["before"], result["after"]), (-1.0, -1.0))
                self.assertEqual(result["during"], 1.0 if label == "bound" else -1.0)
                if label != "bound":
                    self.assertTrue(result["warnings"])
        self.assertEqual(self.scene.view_settings.exposure, -1.0)
        self.assertFalse((root / "blender/cells.jsonl").exists())
        self.assertEqual(len(self.journal(root, "gaps")), 2)


if __name__ == "__main__":
    unittest.main()
