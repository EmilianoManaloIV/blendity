# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline relay bindings. Exercise real stage prefixes without editors or sockets."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import collect

REV = "a" * 40
SCENE = "mansion"


def write(path, value):
    path.write_text(json.dumps(value), encoding="utf8")
    return hashlib.sha256(path.read_bytes()).hexdigest()


class RelayBinding(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.strict = self.root / "strict" / SCENE
        self.run = self.root / "run" / SCENE
        self.wire = self.root / "wire" / SCENE
        for folder in (self.strict, self.run, self.wire):
            folder.mkdir(parents=True)
        scene = write(self.root / "mansion.scene", {"id": SCENE})
        plan = write(self.root / "mansion.json", dict(id=SCENE, sha256=scene, hz=60, version=1,
                     camera={"resolution": [1920, 1080]}, captures=[{"tick": 0}]))
        self.times = dict(zip("initial changed down isolated up rejoined deleted end".split(),
                              range(10, 90, 10)))
        initial = dict(owner="10", asset="11", mesh="box", uv2="uv", transform="0",
                       material="red", light="1", camera="50", group="on")
        changed = dict(initial, transform="1", material="blue", light="2", camera="35", group="off")
        isolated = dict(changed, transform="2")
        common = dict(scene=SCENE, sender="host", mode="live", revision=REV, binding="room",
                      version="1", binary="f"*64, hardware="cpu", command="fixture")
        self.source = dict(common, inputs=dict(scene=scene, json=plan), drop="blender", ms=self.times,
                           states=dict(initial=initial, changed=changed, isolated=isolated))
        write(self.strict / "source.json", self.source)
        self.events = []
        self.rows = {}
        for i, state in zip((1, 2, 4, 5), (initial, changed, isolated, dict(isolated, owner=None))):
            stage = collect.verify.STAGES[i - 1]
            identity = dict(ms=self.times[stage]+1, seq=i+1 if i < 4 else i-1,
                            session="old" if i < 4 else "new", local="d"*64)
            self.events.append(dict(identity, stage=stage, state=state))
            self.rows[f"blender{i}.json"] = dict(identity, native=dict(messages=identity["seq"]),
                peer="first" if i < 4 else "second",
                project="test", binding="room", version="1", bridgeVersion="1.2.5",
                profile="BLENDER_EEVEE", disconnects=[] if i < 4 else [31],
                reconnects=[] if i < 4 else [51])
        self.receiver = dict(common, origin="receiver", app="blender", project="test",
                             peer="first", bridgeVersion="1.2.5", events=self.events,
                             profile="BLENDER_EEVEE")
        self.link = dict(stage="rejoined", sender="host", binding="room", session="new",
                         seq=3, peer="second")
        self.export()
        self.trace()

    def trace(self, connected=51, synced=True, victim=10, **changes):
        def handshake(session, peer):
            msg = dict(t="ll125", v=1, ready=True, session=session, peer=peer, scene="room")
            if session == "new":
                msg.update(changes)
            return json.dumps(msg).encode() + b"\n"

        frame = b'{"t":"transform","bin":2}\n\x00\xff'
        delete = json.dumps(dict(t="delete", id=victim)).encode() + b"\n"
        sync = b'{"t":"sync_end"}\n'
        before = sync + handshake("old", "first") + frame
        marker = sync if synced else b'{"t":"unrelated"}\n'
        after = marker + handshake("new", "second") + frame
        (self.wire / "blender-0.bin").write_bytes(before)
        (self.wire / "blender-1.bin").write_bytes(after + delete)
        first = dict(session="old", peer="first", scene="room", connected=5, sync=True,
                     frames=3, transforms=1, deletes=0, sha256=hashlib.sha256(before).hexdigest())
        second = dict(first, session="new", peer="second", connected=connected,
                      sha256=hashlib.sha256(after).hexdigest())
        last = dict(second, frames=4, deletes=1, sha256=hashlib.sha256(after + delete).hexdigest())
        for stage, connections in (("isolated", [first]), ("up", [first]),
                                   ("deleted", [first, second]), ("end", [first, last])):
            ms = {k: v for k, v in self.times.items() if v <= self.times[stage]}
            write(self.wire / (stage + ".json"), dict(ms=ms, drop="blender",
                  connections={"blender": connections}))

    def export(self, **changes):
        files = {name: write(self.run / name, row) for name, row in self.rows.items()}
        log = dict(self.receiver, files=files, disconnects=[31], reconnects=[51])
        log.update(changes)
        digest = write(self.strict / "blender.log", log)
        write(self.strict / "blender.json", dict(self.receiver, raw=digest))

    def bind(self, profile="BlenderEevee", **changes):
        collect.bind_live(self.strict.parent, self.root, SCENE, profile, REV,
                          dict(self.link, **changes), self.wire.parent)

    def test_rehashed_delete_must_target_source_owner(self):
        self.trace(victim=11)
        with self.assertRaises(ValueError):
            self.bind()

    def test_stage_peer_and_observation_identity(self):
        self.bind()
        self.bind(stage="deleted", seq=4)
        self.bind(stage="initial", seq=2, peer="first", session="old")
        for change in (dict(peer="first"), dict(stage="deleted", seq=4, peer="first"),
                       dict(stage="initial", session="old"), dict(stage="isolated"),
                       dict(sender="other"), dict(binding="other"), dict(session="old"),
                       dict(seq=2), dict(seq=3.0), dict(seq=True)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.bind(**change)

    def test_renderer_requires_consistent_native_readbacks(self):
        with self.assertRaises(ValueError):
            self.bind("BlenderCycles")
        self.receiver["profile"] = "CYCLES"
        self.export()
        with self.assertRaises(ValueError):
            self.bind("BlenderCycles")
        for row in self.rows.values():
            row["profile"] = "CYCLES"
        self.export()
        self.bind("BlenderCycles")
        self.export(profile="BLENDER_EEVEE")
        with self.assertRaises(ValueError):
            self.bind("BlenderCycles")

    def test_original_files_and_rehashed_observations(self):
        path = self.run / "blender5.json"
        path.write_bytes(path.read_bytes() + b" ")
        with self.assertRaises(ValueError):
            self.bind()
        row = self.rows[path.name]
        for key, value in (("profile", "CYCLES"), ("peer", "first"), ("ms", 72), ("seq", 4.0),
                           ("session", "old"), ("binding", "else"), ("local", "e"*64),
                           ("disconnects", []), ("disconnects", [31.0]), ("reconnects", [52])):
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.rows[path.name] = dict(row, **{key: value})
                self.export()
                self.bind()

    def test_sequence_tracks_dispatched_frames(self):
        for index, seq, messages in ((1, 1, 1), (5, 999, 999), (5, 4, 3), (5, 4, 4.0)):
            row = self.rows[f"blender{index}.json"]
            event = self.events[0 if index == 1 else -1]
            original = event["seq"]
            row["seq"] = event["seq"] = seq
            row["native"]["messages"] = messages
            self.export()
            with self.subTest(index=index, seq=seq, messages=messages), self.assertRaises(ValueError):
                self.bind(stage=event["stage"], session=row["session"], peer=row["peer"], seq=seq)
            row["seq"] = event["seq"] = row["native"]["messages"] = original

    def test_relay_windows_and_live_origin(self):
        for change in (dict(disconnects=[29]), dict(disconnects=[40]),
                       dict(reconnects=[49]), dict(reconnects=[62])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.export(**change)
                self.bind()
        self.events[2]["ms"] = self.rows["blender4.json"]["ms"] = 70
        self.export()
        with self.assertRaises(ValueError):
            self.bind()
        self.events[2]["ms"] = self.rows["blender4.json"]["ms"] = 61
        self.receiver["mode"] = "replay"
        self.export()
        with self.assertRaises(ValueError):
            self.bind()

    def test_wire_is_mandatory_even_at_exact_disconnect(self):
        for row in self.rows.values():
            if row["disconnects"]:
                row["disconnects"] = [30]
        self.export(disconnects=[30])
        self.bind()
        with self.assertRaises(ValueError):
            collect.bind_live(self.strict.parent, self.root, SCENE, "BlenderEevee", REV, self.link)
        (self.wire / "blender-1.bin").unlink()
        with self.assertRaises((OSError, ValueError)):
            self.bind()

    def test_rehashed_wire_requires_matching_handshake_and_recovery(self):
        self.trace(connected=50)
        self.bind()
        for change in (dict(connected=49), dict(connected=52), dict(session="old"),
                       dict(peer="first"), dict(scene="other"), dict(ready=False),
                       dict(v=True), dict(t="unrelated"), dict(synced=False)):
            self.trace(**change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.bind()

    def test_stale_and_unrelated_checkpoints(self):
        path = self.wire / "up.json"
        original = collect.verify.read(path)
        for key, value in (("session", "other"), ("scene", "other"), ("sha256", "0"*64)):
            checkpoint = dict(original["connections"]["blender"][0], **{key: value})
            write(path, dict(original, connections={"blender": [checkpoint]}))
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.bind()
        write(path, dict(original, ms=dict(original["ms"], down=29)))
        with self.assertRaises(ValueError):
            self.bind()

    def test_direct_receiver_cannot_bypass_supplied_wire(self):
        receiver = dict(self.receiver, app="unity", profile="UnityUrp")
        log = write(self.strict / "unity.log", dict(receiver, disconnects=[30], reconnects=[51]))
        write(self.strict / "unity.json", dict(receiver, raw=log))
        write(self.strict / "source.json", dict(self.source, drop="unity"))
        args = (self.strict.parent, self.root, SCENE, "UnityUrp", REV, dict(self.link, peer="first"))
        collect.bind_live(*args)
        with self.assertRaises(ValueError):
            collect.bind_live(*args, self.wire.parent)

    def test_cli_reports_wire_corruption_and_blocks_missing_images(self):
        raw = self.root / "raw"
        folder = raw / SCENE / "BlenderEevee" / "0" / "Mono"
        folder.mkdir(parents=True)
        write(folder / "observations.json", dict(joined=REV, inputs=self.source["inputs"],
              shot={"tick": 0}, stage="rejoined", profile="BlenderEevee", scene=SCENE,
              eye="Mono", live=self.link, files={}))
        args = [sys.executable, "-B", collect.__file__, self.root, REV, "--raw", raw,
                "--wire", self.wire.parent]
        self.assertEqual(subprocess.run(args + ["--out", self.root / "a"], capture_output=True).returncode, 2)
        for name in ("good", "bad"):
            if name == "bad":
                path = self.wire / "blender-0.bin"
                path.write_bytes(path.read_bytes()[:-1] + b"x")
            result = subprocess.run(args + ["--out", self.root / name, "--live", self.strict.parent],
                                    capture_output=True)
            self.assertEqual(result.returncode, 1, result.stderr)
            cell = next(c for c in json.loads(result.stdout)["cells"]
                        if c["scene"] == SCENE and c["profile"] == "BlenderEevee")
            self.assertEqual(cell["status"], "blocked")
            reason = cell["frames"][0]["eyes"]["Mono"]["reason"]
            self.assertIn("wire digest mismatch" if name == "bad" else "reference.png", reason)


if __name__ == "__main__":
    unittest.main()
