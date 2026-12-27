# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline acceptance for disposable Unity paired room staging and proof."""

from copy import deepcopy
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/artist126/hub/paired/unity"))
import paired


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def files(directory):
    return {path.relative_to(directory).as_posix(): digest(path)
            for path in directory.rglob("*") if path.is_file()}


def proof_sample():
    info = dict(v=1, run="a" * 32, sender=135, port=49751, project="b" * 32,
                branch="c" * 32, scene="d" * 32, mode="protect")
    info["pair126"] = "/".join(info[key] for key in ("project", "branch", "scene"))
    receipt = dict(token="e" * 32, pids=[283, 322], sameUpdate=False)
    room = [letter * 32 + ":" + "AB" * 32 + ":" + "CD" * 32 for letter in "bcd"]
    assets = [letter * 32 + ":" + "BE" * 32 + ":" + "EF" * 32 for letter in "ace"]
    owners = [10, 11, 12, 20, 21, 22, 23, 30, 40, 41]
    live = dict(token=receipt["token"], pid=283, run=info["run"], pair=info["pair126"],
                session="paired-peer", revision="1", days=7, owners=owners, room=room)
    removals = [dict(owner=owner, instance=-owner, observed=-owner, matches=1,
                     session="trial1", revision="1", before="0", after="1") for owner in (71, 72)]
    first = dict(sameUpdate=False, deletions=removals, token=receipt["token"], pid=283, bundle="AC" * 32, assets=assets,
                 state="interrupted-restored-unlinked-packed", destination="unity_" + "a" * 32)
    reverse = dict(t="catalog126", v=1, project="fixture", branch="local", scene="cases",
                   peer="unity-batch", session="reload", destination=first["destination"],
                   revision="5", action="reverse", owner="71", event="2")
    reload = dict(first, pid=322, state="committed-pinned-reverse-cancel", owners=owners, room=room,
                  deletions=[dict(removals[0], instance=855, observed=855, session="reload",
                                  revision="5", before="1", after="2")],
                  events=[json.dumps(reverse), json.dumps(dict(reverse, action="cancel"))])
    return deepcopy(receipt), deepcopy(info), deepcopy(live), deepcopy(first), deepcopy(reload)


class PairedUnityStagingTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="pairunity-1332-")
        self.addCleanup(scratch.cleanup)
        self.scratch = Path(scratch.name).resolve()

    def test_stages_the_standard_room_with_a_separate_production_bridge_copy(self):
        source = ROOT / "bridges/unity/com.blendity.livelink"
        before = files(source)
        trial = self.scratch / "fresh trial"
        paired.stage(trial)
        project = trial / "room/unity"
        embedded = files(project / "Packages/com.blendity.livelink")
        self.assertEqual(embedded.pop("Editor/PairProbe.cs"), digest(paired.PROBE))
        self.assertEqual(embedded, before)
        self.assertEqual(files(source), before)
        self.assertTrue((project / "ProjectSettings").is_dir())
        self.assertTrue((project / "Packages/manifest.json").is_file())
        room_scene = trial / "room/source/room.scene"
        self.assertIn('scene "Artist 1.2.6 Room"', room_scene.read_text(encoding="utf-8"))
        self.assertEqual(paired.ROOM_OWNERS, sorted(int(line.split()[1]) for line in
                         room_scene.read_text(encoding="utf-8").splitlines() if line.startswith("object ")))
        self.assertEqual(set(files(trial)).intersection(
            {"connect.json", "first.permit", "reload.permit", "receipt.json"}), set())

    def test_staging_refuses_existing_destinations_and_protects_project_ancestors(self):
        occupied = self.scratch / "existing trial"
        occupied.mkdir()
        (occupied / "keep.txt").write_text("keep", encoding="utf-8")
        with self.assertRaises((FileExistsError, ValueError)):
            paired.stage(occupied)
        self.assertEqual([item.name for item in occupied.iterdir()], ["keep.txt"])

        for marker in (".git", "Assets", "ProjectSettings", "project.godot", "Game.uproject",
                       "shot.blend", "room.scene"):
            with self.subTest(marker=marker):
                parent = self.scratch / ("parent-" + marker)
                parent.mkdir()
                (parent / marker).touch()
                trial = parent / "trial"
                with self.assertRaises(ValueError):
                    paired.stage(trial)
                self.assertFalse(trial.exists())

    def test_requires_explicit_local_authorization_before_any_fixture_write(self):
        trial = self.scratch / "unauthorized"
        for authorization in (False, 1):
            with self.subTest(authorization=authorization), patch.object(paired, "stage") as stage:
                with self.assertRaisesRegex(ValueError, "authorize-fixture"):
                    paired.run(trial, self.scratch / "sender", self.scratch / "unity", authorization, 1)
                stage.assert_not_called()
                self.assertFalse(trial.exists())


class PairedUnityRemovalTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("pwsh"), "PowerShell with Roslyn required")
    def test_only_a_witnessed_durable_removal_can_advance(self):
        # Compile just the actual pure decision, without loading Unity or any project.
        probe = paired.PROBE.read_text(encoding="utf-8")
        start = probe.index("internal static string Decision(")
        decision = probe[start:probe.index("static IEnumerator Remove(", start)]
        script = """$ErrorActionPreference = "Stop"
Add-Type -TypeDefinition @'
public static class Control {
""" + decision + """
    public static void Run() {
        void Expect(string result, bool valid=true, bool pending=false, bool alive=false,
                    double time=1, int matches=1, string persisted="2", string receipt="2", bool missing=true) {
            var actual = Decision(valid, pending, alive, time, matches, "1", "2", persisted, receipt, missing);
            if (actual != result) throw new System.Exception("Expected " + result + ", got " + actual);
        }
        Expect("waiting", matches:0, persisted:"1", receipt:null, missing:false);
        Expect("waiting", matches:0);
        Expect("missing destruction event", matches:0, time:5);
        Expect("waiting", receipt:null, persisted:"1", missing:false);
        Expect("missing durable receipt", time:5, receipt:null, persisted:"1", missing:false);
        Expect("missing durable receipt", time:5.1);
        Expect("lost session or inventory", valid:false);
        Expect("pending local choice", pending:true, valid:false);
        Expect("pending local choice", pending:true);
        Expect("still present or undone", alive:true);
        Expect("restored or conflicting owner", missing:false);
        Expect("ambiguous receipt", matches:2);
        Expect("ambiguous receipt", receipt:"1");
        Expect("ambiguous receipt", persisted:"1");
        Expect("ambiguous receipt", persisted:"3");
        Expect("accepted", time:4.99);
    }
}
'@
[Control]::Run()
"""
        result = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_only_normal_first_session_saves_the_intact_leaf_before_polling(self):
        probe = paired.PROBE.read_text(encoding="utf-8")
        trial = probe[probe.index("static IEnumerator Trial()"):probe.index("[Serializable] class Removal")]
        self.assertIn("Remove(a, id, proof, p.sameUpdate && id == 71)", trial)
        self.assertIn("Remove(a, 71, proof, false)", trial)
        self.assertEqual(trial.count("Save(Cases)"), 1)
        final_save = trial[trial.index('"Restore/Unlink"'):trial.index("Recovery(a, proof, true)")]
        self.assertRegex(final_save, r"if \(first\)\s*\{\s*Seed\(a\);[\s\S]*Save\(Cases\);")
        remove = probe[probe.index("static IEnumerator Remove("):probe.index("static void DestroyLeaf(")]
        self.assertEqual(remove.count("Save(Cases)"), 1)
        self.assertRegex(remove, r"if \(!immediate\)\s*\{[^}]*if \(first && id == 71\) Save\(Cases\);")
        self.assertLess(remove.index("Save(Cases)"), remove.index("previous == a.nextCheck"))

    def test_reload_checks_cleanliness_before_switching_recovery_and_removal(self):
        probe = paired.PROBE.read_text(encoding="utf-8")
        reopen = probe[probe.index("OpenScene(Room)"):probe.index("wrong local scene")]
        self.assertLess(reopen.index("CheckReloadScene(Room)"), reopen.index("OpenScene(Cases)"))
        self.assertLess(reopen.index("OpenScene(Cases)"), reopen.index("CheckReloadScene(Cases)"))
        self.assertNotIn("Save(", reopen)
        recovery = probe[probe.index("Recovery(a, proof, true)"):probe.index('a.Submit("reverse"')]
        self.assertLess(recovery.index("CheckReloadScene(Cases)"), recovery.index("Recovery(a, proof, false)"))
        self.assertNotIn("Save(", recovery)
        remove = probe[probe.index("static IEnumerator Remove("):probe.index("static void DestroyLeaf(")]
        guard = remove.index("if (!first) CheckReloadScene(Cases)")
        self.assertLess(remove.index("previous == a.nextCheck"), guard)
        self.assertLess(guard, remove.index("DestroyLeaf("))
        self.assertNotIn("CheckReloadScene(", remove[remove.index("DestroyLeaf("):])

    @unittest.skipUnless(shutil.which("pwsh"), "PowerShell with Roslyn required")
    def test_reopened_scene_rejects_dirty_or_wrong_active_scene(self):
        probe = paired.PROBE.read_text(encoding="utf-8")
        check = probe[probe.index("static void Check(bool"):probe.index("static void Write(")]
        guard = probe[probe.index("static void CheckReloadScene("):probe.index("static void New(")]
        script = """$ErrorActionPreference = "Stop"
Add-Type -TypeDefinition @'
using System;
public static class Control {
    static class SceneManager {
        public static (string path, bool isDirty) active;
        public static (string path, bool isDirty) GetActiveScene() => active;
    }
""" + check + guard + """
    public static void Run() {
        foreach (string path in new[] { "Room", "Cases" }) {
            SceneManager.active = (path, false);
            CheckReloadScene(path);
            foreach (var invalid in new[] { (path, true), ("other", false) }) {
                SceneManager.active = invalid;
                try { CheckReloadScene(path); }
                catch (InvalidOperationException) { continue; }
                throw new Exception("Accepted " + invalid);
            }
        }
    }
}
'@
[Control]::Run()
"""
        result = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_probe_gates_reverse_on_completion_and_removes_the_observer_on_exit(self):
        probe = paired.PROBE.read_text(encoding="utf-8")
        self.assertNotIn("ObserveDestruction(", probe)
        self.assertEqual(probe.count('Submit("reverse"'), 1)
        reload = probe[probe.index("Recovery(a, proof, false);"):probe.index('a.Submit("reverse"')]
        self.assertIn("Remove(a, 71, proof, false)", reload)
        self.assertIn("while (removal.MoveNext()) yield return null;", reload)
        remove = probe[probe.index("static IEnumerator Remove("):probe.index("static void DestroyLeaf(")]
        order = ["Save(Cases)", "previous == a.nextCheck", "changesPublished += Trace", "DestroyLeaf(",
                 "Decision(", "changesPublished -= Trace", 'Check(result == "accepted"', "proof.deletions"]
        positions = [remove.index(item) for item in order]
        self.assertEqual(positions, sorted(positions))
        finish = probe[probe.index("static void Finish("):probe.index("static void Save(")]
        self.assertIn("changesPublished -= Trace", finish)
        self.assertIn("Undo.IncrementCurrentGroup()", probe)
        self.assertIn("p.sameUpdate && i == 0 ? 72 : 71", probe)
        self.assertIn('Check(!a.Objects.ContainsKey(71), "comparison leaf already present")', probe)


class PairedUnityEvidenceTest(unittest.TestCase):
    def test_keep_in_place_never_counts_as_cleanup(self):
        sample = proof_sample()
        with self.assertRaises(ValueError):
            paired.validate(*sample, expect_retained=True)
        sample[-1]["state"] = "retained-pinned-reverse-cancel"
        with self.assertRaises(ValueError):
            paired.validate(*sample)
        paired.validate(*sample, expect_retained=True)
        for field in ("assets", "events", "deletions", "room", "bundle"):
            altered = deepcopy(sample)
            altered[-1][field] = altered[-1][field][:-1]
            with self.subTest(field=field), self.assertRaises(ValueError):
                paired.validate(*altered, expect_retained=True)

    def test_valid_evidence_binds_live_and_restart_processes_to_one_trial(self):
        paired.validate(*proof_sample())

    def test_full_width_numeric_destruction_ids_survive_json_and_match_exactly(self):
        sample = proof_sample()
        ids = [(1 << 63) - 1, (1 << 64) - 1]  # Same low bits, different native keys.
        for row, value in zip(sample[3]["deletions"], ids):
            row.update(instance=value, observed=value)
        sample[4]["deletions"][0].update(instance=-(1 << 31), observed=-(1 << 31))
        decoded = json.loads(json.dumps(sample))
        paired.validate(*decoded)
        for field, value in (("observed", ids[0]), ("observed", ids[1] & 0xffffffff),
                             ("observed", str(ids[1])), ("instance", str(ids[1]))):
            changed = deepcopy(decoded)
            changed[3]["deletions"][1][field] = value
            with self.subTest(field=field, value=value), self.assertRaisesRegex(ValueError, "wrong destruction"):
                paired.validate(*changed)
        for invalid in (float(ids[1]), str(ids[1]), True):
            changed = deepcopy(decoded)
            changed[3]["deletions"][1].update(instance=invalid, observed=invalid)
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, "wrong destruction"):
                paired.validate(*changed)

    def test_comparison_mode_must_match_both_processes(self):
        sample = proof_sample()
        for index in (0, 3, 4):
            sample[index]["sameUpdate"] = True
        paired.validate(*sample)
        for index in (0, 3, 4):
            changed = deepcopy(sample)
            changed[index]["sameUpdate"] = False
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, "comparison mode"):
                paired.validate(*changed)

    def test_requires_distinct_ordered_destructions_and_durable_restart_increment(self):
        for index, change in ((3, lambda rows: rows[::-1]), (3, lambda rows: rows[1:]),
                              (3, lambda rows: [rows[0], dict(rows[1], instance=-71, observed=-71)]),
                              (4, lambda rows: []), (4, lambda rows: rows * 2)):
            sample = proof_sample()
            sample[index]["deletions"] = change(sample[index]["deletions"])
            with self.subTest(index=index, rows=sample[index]["deletions"]), self.assertRaises(ValueError):
                paired.validate(*sample)
        for index, field, value in (
            (3, "owner", 71.0), (3, "instance", 0), (3, "observed", -73),
            (3, "matches", True), (3, "matches", 0), (3, "matches", 2),
            (3, "session", "trial0"), (3, "after", "0"), (3, "revision", "2"),
            (4, "before", "0"), (4, "after", "3"), (4, "session", "trial1"),
        ):
            sample = proof_sample()
            sample[index]["deletions"][0][field] = value
            with self.subTest(index=index, field=field, value=value), self.assertRaises(ValueError):
                paired.validate(*sample)

    def test_malformed_connection_identity_and_stale_processes_are_rejected(self):
        for report, field, value in (
            (1, "port", 0), (1, "sender", -1), (1, "v", True),
            (1, "project", "elsewhere"), (2, "pair", "other/scope/scene"),
            (2, "run", "c" * 32), (3, "token", "f" * 32),
            (4, "pid", 283), (0, "pids", [283, 283]),
        ):
            with self.subTest(report=report, field=field, value=value):
                sample = proof_sample()
                sample[report][field] = value
                with self.assertRaises(ValueError):
                    paired.validate(*sample)

    def test_matching_incomplete_or_extra_inventories_cannot_pass(self):
        for owners in (paired.ROOM_OWNERS[1:], paired.ROOM_OWNERS + [42]):
            sample = proof_sample()
            sample[2]["owners"] = sample[4]["owners"] = owners
            with self.assertRaisesRegex(ValueError, "room inventory"):
                paired.validate(*sample)

    def test_reload_rejects_missing_inventory_changed_guids_and_lost_retained_assets(self):
        for report, field, change in (
            (2, "owners", lambda values: values[:-1]),
            (4, "room", lambda values: [values[1], *values[1:]]),
            (4, "assets", lambda values: values[1:]),
            (4, "assets", lambda values: [values[0][:-1] + "0", *values[1:]]),
            (4, "destination", lambda value: value[:-1] + "f"),
        ):
            with self.subTest(report=report, field=field):
                sample = proof_sample()
                sample[report][field] = change(sample[report][field])
                with self.assertRaises(ValueError):
                    paired.validate(*sample)

    def test_requires_protected_restore_unlink_committed_recovery_and_scoped_cancellation(self):
        for report, field, value in (
            (3, "state", "interrupted"), (4, "state", "committed"),
            (4, "bundle", "ED" * 32), (4, "events", []),
        ):
            with self.subTest(report=report, field=field):
                sample = proof_sample()
                sample[report][field] = value
                with self.assertRaises(ValueError):
                    paired.validate(*sample)
        for event_index, field, value in ((0, "owner", "72"), (1, "action", "reverse"),
                                          (1, "session", "other"), (1, "event", "3")):
            with self.subTest(event=event_index, field=field):
                sample = proof_sample()
                event_list = sample[4]["events"]
                event_list[event_index] = json.dumps(dict(json.loads(event_list[event_index]), **{field: value}))
                with self.assertRaises(ValueError):
                    paired.validate(*sample)

    def test_fresh_verification_rejects_missing_or_changed_files_and_wrong_sender_receipt(self):
        receipt, info, live, first, reload = proof_sample()
        with tempfile.TemporaryDirectory(prefix="pairunity-proof-") as directory:
            trial = Path(directory).resolve()
            assets = trial / "room/unity/Assets"
            assets.mkdir(parents=True)
            (assets / "Room.unity").write_bytes(b"Room")
            (assets / "Cases.unity").write_bytes(b"  m_IndirectSpecularColor: {r: 0.1, g: 0.2, b: 0.3, a: 1}\n")
            sender = trial / "sender.exe"
            unity = trial / "unity.exe"
            sender.write_bytes(b"offline sender stand-in")
            unity.write_bytes(b"offline Unity stand-in")
            (trial / "sender").mkdir()
            reports = {"live.json": live, "first.json": first, "reload.json": reload,
                       "connect.json": info, "sender/receipt.json": dict(info, exit=0)}
            for name, report in reports.items():
                (trial / name).write_text(json.dumps(report), encoding="utf-8")
            receipt.update(bridge=files(ROOT / "bridges/unity/com.blendity.livelink"),
                           probe=digest(paired.PROBE), unity=digest(unity), sender=digest(sender),
                           scenes={file.stem: digest(file) for file in assets.iterdir()},
                           proof={name: digest(trial / name) for name in reports})
            (trial / "receipt.json").write_text(json.dumps(receipt), encoding="utf-8")
            # The other worker owns the real sender verifier. Stub its return at the consumer boundary.
            with patch.dict(sys.modules, {"pairbase": SimpleNamespace()}):
                source = sys.modules["pairbase"]
                with patch.object(source, "verify", create=True, return_value=reports["sender/receipt.json"]) as verify:
                    paired.verify(trial, sender, unity)
                    verify.assert_called_once_with(trial / "sender", sender)
                    verify.return_value = dict(info, run="f" * 32)
                    with self.assertRaisesRegex(ValueError, "sender receipt"):
                        paired.verify(trial, sender, unity)
                    verify.return_value = reports["sender/receipt.json"]
                    (assets / "Room.unity").write_text("changed room", encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, "drift"):
                        paired.verify(trial, sender, unity)
                    (assets / "Room.unity").write_text("Room", encoding="utf-8")
                    # A single lighting component changed during the redundant reload save.
                    cases = assets / "Cases.unity"
                    baseline = cases.read_bytes()
                    cases.write_bytes(baseline.replace(b"0.1", b"0.2"))
                    with self.assertRaisesRegex(ValueError, "drift"):
                        paired.verify(trial, sender, unity)
                    cases.write_bytes(baseline)
                    (trial / "reload.json").unlink()
                    with self.assertRaises((FileNotFoundError, ValueError)):
                        paired.verify(trial, sender, unity)


if __name__ == "__main__":
    unittest.main()
