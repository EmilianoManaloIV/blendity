# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for the 1383 probe. Fixture rows do not establish UE behavior."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1]
PROBES = ROOT / "tools/ll125/volumes/probes"
HELPERS = runpy.run_path(str(PROBES / "ue_volume.py"))
CLIENT = Path("Source/BlendityLiveLink/Private/BlendityLinkClient.cpp")


def rows(path):
    return [json.loads(line) for line in path.read_text(encoding="utf8").splitlines()]


class UnrealVolumeProbe(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix=".ue1383-test-", dir=ROOT)
        self.addCleanup(scratch.cleanup)
        self.scratch = Path(scratch.name)

    def put(self, root, name, content):
        (root / name).write_text(content, encoding="utf8")

    def case(self, name, phases):
        root = self.scratch / name
        root.mkdir()
        (root / "plan.json").write_text(json.dumps(dict(
            case=name, phases=phases, session="ab01", reconnectedSession="cd02",
            revision="e" * 40, binary="b" * 64,
        )), encoding="utf8")
        return root

    def hello(self, peer, legacy=False):
        data = dict(
            t="client", app="Unreal 5.8.0", bridge="1.2.6",
            ac=dict(versions=[2], mode="native", features=["hull", "trigger", "filter"],
                    parts=65535, vertices=64, triangles=124),
            ll125=f"1|{peer}|ready|materials=1,ack=1,assets=1,atlas=1,transport=1",
        )
        if not legacy:
            data["vg"] = 1
        return json.dumps(data) + "\n"

    def test_staged_client_keeps_production_untouched_and_rejects_layout_drift(self):
        source = ROOT / "bridges/unreal/BlendityLiveLink" / CLIENT
        original = source.read_bytes()
        lobby = self.scratch / "Lobby"
        plugin = lobby / "Plugins/BlendityLiveLink"
        staged = plugin / CLIENT
        staged.parent.mkdir(parents=True)
        self.put(lobby, "Lobby.uproject", "{}")
        (staged.parent / "HubVolumeHandler.h").write_bytes((PROBES / "HubVolumeHandler.h").read_bytes())
        staged.write_bytes(original)

        HELPERS["stage_client"](plugin)

        modified = staged.read_text(encoding="utf8")
        self.assertIn('TEXT("VG_CASE")) == TEXT("legacy")', modified)
        self.assertLess(modified.index("Hello.erase"), modified.index("Socket->Send"))
        self.assertLess(modified.index("Socket->Send"), modified.index("ue-hello.jsonl"))
        self.assertLess(modified.index("Applier->Apply(M);"), modified.index("ue-sync.txt"))
        with self.assertRaisesRegex(RuntimeError, "unexpected staged client layout"):
            HELPERS["stage_client"](plugin)
        self.assertEqual(staged.read_text(encoding="utf8"), modified)
        self.assertEqual(source.read_bytes(), original)

    def test_missing_or_stale_native_checkpoint_leaves_no_accepted_tick(self):
        root = self.case("controls", ["mansion"])
        journal = HELPERS["Journal"](root, "controls")
        with self.assertRaises(FileNotFoundError):
            journal.record(1, ["transport 1 40101 19"])
        self.put(root, "ue-native.txt", "step 2 controls 1 19\n")
        with self.assertRaisesRegex(RuntimeError, "stale or wrong native observation"):
            journal.record(1, ["transport 1 40101 19"])
        self.assertEqual(list(journal.out.iterdir()), [])
        self.assertFalse((root / "unreal-1.ok").exists())

    def test_missing_sync_and_stale_state_cannot_publish_a_checkpoint(self):
        root = self.case("mixed", ["mixed"])
        journal = HELPERS["Journal"](root, "mixed")
        self.put(root, "ue-native.txt", "step 1 mixed 1 19\nmixed 1 HubIndependent impact\n")
        self.put(root, "port.txt", "40101")
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32))
        self.put(root, "ue-sync.txt", "40101 20\n")
        with self.assertRaisesRegex(RuntimeError, "missing applied sync_end"):
            journal.record(1, ["transport 1 40101 19"])
        self.put(root, "ue-sync.txt", "40101 18\n")
        with self.assertRaisesRegex(RuntimeError, "stale transport stamp"):
            journal.record(1, ["transport 1 40101 17"])
        self.assertEqual(list(journal.out.iterdir()), [])

        token = journal.record(1, ["transport 1 40101 19"])
        self.assertEqual(token, root.as_posix())
        sample, = rows(journal.out / "mixed.jsonl")
        self.assertEqual(sample["data"], {"independentSolid": True})
        self.assertEqual((sample["case"], sample["phase"], sample["tick"]), ("mixed", "mixed", 1))
        self.assertTrue((root / sample["raw"]).is_file())

        self.put(root, "ue-native.txt", "step 2 mixed 1 19\nmixed 1 HubIndependent impact\n")
        self.assertEqual(journal.record(2, ["transport 1 40101 19"]), token)
        self.assertTrue((journal.out / "2.raw").is_file())

    def test_each_same_connection_authored_change_requires_fresh_messages(self):
        cases = {
            "controls": (["mansion", "enabled", "triggerOff", "primitiveOff", "meshOff",
                          "disabled", "disabledReconnect", "restored"], 7),
            "effects": (["effects", "changed"], None),
            "wall": (["before", "reconnected", "refreshed"], 2),
        }
        for name, (phases, reconnect) in cases.items():
            root = self.case(name, phases)
            journal = HELPERS["Journal"](root, name)
            self.put(root, "port.txt", "40101")
            self.put(root, "ue-hello.jsonl", self.hello("a" * 32))
            self.put(root, "ue-sync.txt", "40101 16\n")
            map_file = root / "Probe_wall.umap"
            map_file.write_bytes(b"CPU control map bytes")
            count, port, generation = 19, 40101, 1

            def capture(step, messages):
                self.put(root, "ue-native.txt", f"step {step} {name} 1 {messages}\n")
                return journal.record(step, [f"transport {generation} {port} {messages}"], map_file)

            for step in range(1, len(phases) + 1):
                with self.subTest(case=name, step=step):
                    if step == reconnect:
                        count, port, generation = 19, 40102, 2
                        self.put(root, "port2.txt", "40102")
                        self.put(root, "ue-closed.txt", "1 40101 Blendity closed the connection\n")
                        self.put(root, "ue-hello.jsonl", self.hello("a" * 32) + self.hello("b" * 32))
                        self.put(root, "ue-sync.txt", "40101 16\n40102 18\n")
                    elif step > 1:
                        with self.assertRaises(RuntimeError):
                            capture(step, count)
                        self.assertFalse((journal.out / f"{step}.raw").exists())
                        count += 1
                    expected = "cd02" if generation == 2 else "ab01"
                    self.assertEqual(capture(step, count), expected)

    def test_generation_two_requires_peer_loss_and_distinct_sync_and_hello(self):
        root = self.case("wall", ["before", "reconnected"])
        journal = HELPERS["Journal"](root, "wall")
        self.put(root, "port.txt", "40101")
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32))
        self.put(root, "ue-sync.txt", "40101 16\n")
        self.put(root, "ue-native.txt", "step 1 wall 1 19\n")
        self.assertEqual(journal.record(1, ["transport 1 40101 19"]), "ab01")

        self.put(root, "port2.txt", "40102")
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32) + self.hello("b" * 32))
        self.put(root, "ue-native.txt", "step 2 wall 1 20\n")
        self.put(root, "ue-sync.txt", "40101 16\n40102 18\n")
        with self.assertRaises((RuntimeError, FileNotFoundError)):
            journal.record(2, ["transport 2 40102 20"])
        self.put(root, "ue-closed.txt", "1 40101 Blendity closed the connection\n")
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32) * 2)
        with self.assertRaisesRegex(RuntimeError, "reused receiver handshake"):
            journal.record(2, ["transport 2 40102 20"])
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32) + self.hello("b" * 32))
        self.put(root, "ue-sync.txt", "40102 18\n")
        with self.assertRaises(RuntimeError):
            journal.record(2, ["transport 2 40102 20"])
        self.assertFalse((journal.out / "2.raw").exists())

        self.put(root, "ue-sync.txt", "40101 16\n40102 18\n")
        self.assertEqual(journal.record(2, ["transport 2 40102 20"]), "cd02")
        first, second = rows(journal.out / "sessions.jsonl")
        self.assertEqual((first["session"], second["session"]), ("ab01", "cd02"))
        self.assertEqual((first["generation"], second["generation"]), (1, 2))
        self.assertEqual(second["data"]["port"], 40102)
        for sample in (first, second):
            self.assertEqual(sample["data"]["capabilities"], ["ll125", "ac2", "vg124"])

    def test_legacy_reports_sent_capabilities_and_traffic_without_action_silence(self):
        root = self.case("legacy", ["legacy"])
        journal = HELPERS["Journal"](root, "legacy")
        self.put(root, "port.txt", "40101")
        self.put(root, "ue-sync.txt", "40101 16\n")
        self.put(root, "ue-native.txt", "step 1 legacy 1 19\n")
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32))
        with self.assertRaisesRegex(RuntimeError, "wrong hello capabilities"):
            journal.record(1, ["transport 1 40101 19"])
        self.put(root, "ue-hello.jsonl", self.hello("a" * 32, legacy=True))
        token = journal.record(1, ["transport 1 40101 19"])
        session, = rows(journal.out / "sessions.jsonl")
        self.assertEqual(session["data"]["capabilities"], ["ll125", "ac2"])
        self.assertTrue(session["data"]["syncEnd"])
        legacy, = rows(journal.out / "legacy.jsonl")
        self.assertEqual(legacy["data"], {"traffic": True})
        self.assertIn("legacy", " ".join(row["data"]["reason"] for row in rows(journal.out / "gaps.jsonl")))

        ack = root / "unreal-1.ok"
        HELPERS["atomic"](ack, token)
        self.assertEqual(ack.read_text(encoding="utf8"), "ab01")
        with self.assertRaisesRegex(RuntimeError, "stale receipt"):
            HELPERS["atomic"](ack, "cd02")
        self.assertEqual(ack.read_text(encoding="utf8"), "ab01")

    def test_visit_and_incomplete_callbacks_do_not_establish_silence(self):
        def outputs(*native):
            return list(HELPERS["observations"](
                "controls", 8, [line.split() for line in native],
            ))

        sampled = outputs("sample 200 1 1 Enter", "begin 1", "incomplete")
        self.assertFalse(any(topic == "events" for topic, _ in sampled))
        self.assertTrue(any("did not complete" in data["reason"] for topic, data in sampled if topic == "gaps"))

        route = (-2000, 0, 0, -2000, 500, -2000, 1000, -2000)
        targets = [f"target {frame} Pawn X=0 Y={route[(frame-1)//3]} Z=100" for frame in range(1, 25)]
        callbacks = [
            "callback 4 Enter 200 Pawn 43 -1", "callback 5 Stay 200 Pawn 43 -1",
            "callback 6 Stay 200 Pawn 43 -1", "callback 10 Exit 200 Pawn 43 -1",
        ]
        for row in reversed(callbacks):
            targets.insert(int(row.split()[1])-1, row)
        for end, is_complete in (("incomplete", False), ("end", True)):
            with self.subTest(end=end):
                records = outputs("begin 1", "binding 200 43 0 1", "alarm 1 1 1 1 1",
                                  "profile 200 43 trigger alarm 1 {}", *targets, "alarm-end 1", end)
                events = [data for topic, data in records if topic == "events"]
                self.assertEqual(events, [{"events": ["Enter", "Stay", "Stay", "Exit"], "observed": is_complete}])

    def test_unrelated_binding_target_or_callback_cannot_complete_restored_crossing(self):
        route = (-2000, 0, 0, -2000, 500, -2000, 1000, -2000)
        targets = [f"target {frame} Pawn X=0 Y={route[(frame-1)//3]} Z=100" for frame in range(1, 25)]
        binding = "binding 200 43 0 1"
        callback = "callback 4 Enter 200 Pawn 43 -1"
        cases = {
            "unrelated binding": ("binding 201 43 0 1", targets, [callback]),
            "unrelated binding and no callbacks": ("binding 201 43 0 1", targets, []),
            "wrong bound profile": ("binding 200 42 0 1", targets, [callback]),
            "binding remained unavailable": ("binding 200 43 0 0", targets, [callback]),
            "missing target frame": (binding, targets[:-1], [callback]),
            "reordered target frames": (binding, targets[::-1], [callback]),
            "target changed actors": (binding, [*targets[:-1], "target 24 OtherPawn X=0 Y=-2000 Z=100"], [callback]),
            "unrelated callback group": (binding, targets, ["callback 4 Enter 201 Pawn 43 -1"]),
            "unrelated callback target": (binding, targets, ["callback 4 Enter 200 OtherPawn 43 -1"]),
            "unrelated callback profile": (binding, targets, ["callback 4 Enter 200 Pawn 42 -1"]),
        }
        for name, (bound, poses, delegates) in cases.items():
            with self.subTest(name=name):
                native = ["begin 1", bound, "alarm 1 1 1 1 1", "profile 200 43 trigger alarm 1 {}",
                          *poses[:3], *delegates, *poses[3:], "alarm-end 1", "end"]
                observed = list(HELPERS["observations"]("controls", 8, [
                    line.split() for line in native
                ]))
                self.assertFalse(any(
                    data["observed"] for topic, data in observed if topic == "events"
                ))

    def test_camera_diagnostics_require_camera_frames_and_leave_render_unverified(self):
        crossing = [
            ["begin", "1"], ["binding", "100", "42", "0", "1"],
            ["target", "2", "Pawn", "X=0"],
            ["callback", "2", "PostProcess", "100", "Pawn", "42", "0.75"],
            ["end"],
        ]
        measured = list(HELPERS["observations"]("effects", 1, crossing + [
            ["camera", "2", "0.75", "1"],
            ["camera", "5", "0.0", "0"],
        ]))
        effects, = [data for topic, data in measured if topic == "effects"]
        self.assertEqual(effects, {"cameraMeasurements": [
            {"frame": 2, "blendWeight": 0.75, "viewAtTarget": True},
            {"frame": 5, "blendWeight": 0.0, "viewAtTarget": False},
        ]})
        missing = list(HELPERS["observations"]("effects", 1, crossing))
        self.assertFalse(any(topic == "effects" for topic, _ in missing))
        for records in (measured, missing):
            self.assertTrue(any("render" in data["reason"] and "unverified" in data["reason"]
                                for topic, data in records if topic == "gaps"))

    def test_unregistered_or_invalid_pawn_queries_leave_toggles_unobserved(self):
        samples = """
shape 20 0 1 1 transform
site 20 1 1 1 1 component point
shape 21 0 1 0 transform
site 21 0 1 2 1 component point
shape 22 3 0 1 transform
site 22 0 0 0 0 component point
"""
        results = list(HELPERS["observations"]("controls", 4, [
            line.split() for line in samples.splitlines() if line.strip()
        ]))
        toggles, = [data for topic, data in results if topic == "toggles"]
        self.assertEqual(toggles, {"trigger": True})
        reasons = [data["reason"] for topic, data in results if topic == "gaps"]
        self.assertTrue(any("21" in reason for reason in reasons))
        self.assertTrue(any("22" in reason for reason in reasons))

    def test_offline_entry_reopens_verified_map_and_never_acks(self):
        wall = self.case("wall", ["before", "reconnected", "refreshed"])
        out = wall / "unreal"
        out.mkdir()
        base = self.scratch / "stage"
        project = base / "Live/Content"
        project.mkdir(parents=True)
        map_file = project / "Probe_wall.umap"
        archive = out / map_file.name
        saved = b"CPU control map bytes"
        map_file.write_bytes(saved)
        archive.write_bytes(saved)
        self.put(out, "3.raw", json.dumps(dict(
            pid=os.getpid() + 1,
            plan=json.loads((wall / "plan.json").read_text(encoding="utf8")),
            mapSha256=hashlib.sha256(saved).hexdigest(),
        )))
        (base / "ue_volume.py").write_bytes((PROBES / "ue_volume.py").read_bytes())
        with patch.object(sys, "path", [str(PROBES.parent), *sys.path]):
            native = runpy.run_path(str(PROBES.parent/"test_journal.py"))["native_wall"](4)
        manual_id = "a" * 32
        asset = "SM_Blendity_616ec9a899a4f75ee5ace7e86db5dacf_3.uasset"
        (project/"Hub").mkdir()
        (project/"Hub"/asset).write_bytes(b"mesh")
        (out/asset).write_bytes(b"mesh")

        load, new, save = Mock(return_value=True), Mock(return_value=True), Mock(return_value=True)
        loop = Mock()
        fake = SimpleNamespace(
            get_editor_subsystem=lambda subsystem: subsystem,
            LevelEditorSubsystem=SimpleNamespace(load_level=load, new_level=new, save_current_level=save),
            UnrealEditorSubsystem=SimpleNamespace(get_editor_world=lambda: "offline-world"),
            EditorPythonScripting=SimpleNamespace(set_keep_python_script_alive=Mock()),
            register_slate_post_tick_callback=loop,
            unregister_slate_post_tick_callback=Mock(),
        )

        def observe(world, command):
            self.assertEqual((world, command), ("offline-world", "Blendity.ObserveHub"))
            self.assertEqual((wall / "ue-step").read_text(encoding="utf8"), "4")
            loop.call_args.args[0](0)
            self.put(wall, "ue-native.txt", "\n".join(native))

        command = Mock(side_effect=observe)
        fake.SystemLibrary = SimpleNamespace(execute_console_command=command)
        env = dict(VG_SUPPLEMENT="1", VG_OFFLINE="1", VG_CASE="offline", VG_FOLDER=str(wall),
                   VG_RUN=str(wall), VG_ROOT=str(base))
        with patch.dict(sys.modules, {"unreal": fake}), patch.dict(os.environ, env):
            runpy.run_path(str(PROBES / "live.py"))
            loop.call_args.args[0](0)
        load.assert_called_once_with("/Game/Probe_wall")
        new.assert_not_called()
        save.assert_not_called()
        command.assert_called_once()
        failure = wall / "unreal.failure"
        self.assertFalse(failure.exists(), failure.read_text(encoding="utf8") if failure.exists() else "")
        observed, = rows(out / "wall.jsonl")
        data = observed["data"]
        self.assertEqual((observed["phase"], observed["session"], observed["generation"]), ("offline", "offline", 0))
        self.assertEqual(data["parts"], [str(part) for part in range(1, 67)])
        self.assertEqual((data["manualId"], data["manualCenterMm"], data["firstXmm"]), (manual_id, 125, -5250))
        self.assertEqual(data["savedSha256"], hashlib.sha256(saved).hexdigest())
        self.assertEqual(json.loads((wall / observed["raw"]).read_text(encoding="utf8"))["native"], native)
        self.assertFalse(data["networkConnected"])
        self.assertFalse(data["manualManaged"])
        self.assertTrue((wall / "unreal-offline.finished").exists())
        self.assertEqual(list(wall.glob("*.ok")), [])
        self.assertEqual(map_file.read_bytes(), saved)
        self.assertEqual(archive.read_bytes(), saved)

    def test_matching_map_in_same_process_does_not_count_as_offline_reopen(self):
        wall = self.case("wall", ["before", "reconnected", "refreshed"])
        journal = HELPERS["Journal"](wall, "offline")
        map_file = self.scratch / "Probe_wall.umap"
        saved = b"unchanged map"
        map_file.write_bytes(saved)
        (journal.out / map_file.name).write_bytes(saved)
        self.put(journal.out, "3.raw", json.dumps(dict(
            pid=os.getpid(),
            plan=json.loads((wall / "plan.json").read_text(encoding="utf8")),
            mapSha256=hashlib.sha256(saved).hexdigest(),
        )))
        self.put(wall, "ue-native.txt", "step 4 offline 0 0\n")
        with self.assertRaisesRegex(RuntimeError, "wrong offline process"):
            journal.record(4, [], map_file)
        self.assertFalse((journal.out / "4.raw").exists())

    def test_offline_hash_mismatch_refuses_to_record_or_replace_saved_map(self):
        wall = self.case("wall", ["before", "reconnected", "refreshed"])
        journal = HELPERS["Journal"](wall, "offline")
        archive = journal.out / "Probe_wall.umap"
        archive.write_bytes(b"original")
        map_file = self.scratch / "Probe_wall.umap"
        map_file.write_bytes(b"changed")
        self.put(wall, "ue-native.txt", "step 4 offline 0 0\n")
        with self.assertRaisesRegex(RuntimeError, "map changed"):
            journal.record(4, [], map_file)
        self.assertEqual(list(journal.out.iterdir()), [archive])
        self.assertEqual(archive.read_bytes(), b"original")
        self.assertEqual(map_file.read_bytes(), b"changed")


if __name__ == "__main__":
    unittest.main()
