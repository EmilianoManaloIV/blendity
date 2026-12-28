# SPDX-License-Identifier: GPL-2.0-or-later
"""Temporary protocol controls only. No native executables or receiver exports."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import Mock, patch
import json
import unittest

import sandbox as sb
import supplement as sup


class Controls(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory(dir=Path.cwd())
        self.addCleanup(scratch.cleanup)
        self.base = Path(scratch.name).resolve()
        self.target = self.base/"run"
        self.target.mkdir()
        self.jobs = ("sender", *sb.vg.ENGINES)
        self.args = SimpleNamespace(base=self.base, revision="a"*40, supplement=True,
                                    dlls=self.base, **{k: self.base/k for k in self.jobs})

    def protocol(self, case):
        folder = self.target/case
        folder.mkdir()
        plan = sup.create_plan(folder, self.args.revision, "b"*64, sb.write)
        session = plan["session"]
        sb.write(folder/"done.txt", "1")
        sb.write(folder/"port.txt", "5010")
        rows = []
        generation = 1
        for tick in range(1, len(plan["phases"])+1):
            if tick == sup.RESTART.get(case):
                rows.append(dict(tick=tick, event="stopped", session=session, port=0,
                                 accepted=4, clients=0, volumePeers=0, bytes=100))
                for peer in sb.vg.ENGINES:
                    sb.write(folder/f"{peer}.closed", session)
                session = plan["reconnectedSession"]
                generation = 2
                sb.write(folder/"port2.txt", "5020")
            for peer in sb.vg.ENGINES:
                sb.write(folder/f"{peer}-{tick}.ok", session)
            for event in ("ready", "ack"):
                rows.append(dict(tick=tick, event=event, session=session, clients=4,
                                 port=5000+10*generation, accepted=4*generation,
                                 volumePeers=0 if case == "legacy" else 4, bytes=100*generation))
            state = {"wall": {2: 1}, "controls": {7: 6, 8: 2}}.get(case, {}).get(tick, tick)
            sb.write(folder/f"source-{tick}.scene", str(state))
        sb.write(folder/"sessions.jsonl", "\n".join(map(json.dumps, rows)))
        return folder, plan

    def test_all_schedules(self):
        for case in sup.PHASES:
            folder, plan = self.protocol(case)
            sup.verify_sender(folder, plan, sb.sha, sb.write)
            self.assertEqual(list(sb.read(folder/"fixtures.json")), plan["phases"])

    def test_reject_stale_missing_and_unchanged(self):
        folder, plan = self.protocol("wall")
        for name, replacement in (("unity-2.ok", plan["session"]), ("godot.closed", ""),
                                  ("source-3.scene", "1"), ("port2.txt", "5010"), ("done.txt", "0")):
            path = folder/name
            original = path.read_bytes()
            path.write_text(replacement)
            with self.assertRaises(ValueError):
                sup.verify_sender(folder, plan, sb.sha, sb.write)
            path.write_bytes(original)
        (folder/"unreal.closed").unlink()
        with self.assertRaises(FileNotFoundError):
            sup.verify_sender(folder, plan, sb.sha, sb.write)

    def test_reject_replaced_peers_or_no_disconnect(self):
        folder, plan = self.protocol("controls")
        path = folder/"sessions.jsonl"
        rows = list(map(json.loads, path.read_bytes().splitlines()))
        for index, field, value in [(0, "accepted", 5), (12, "clients", 4),
                                    (13, "bytes", 100), (13, "volumePeers", 3),
                                    (14, "tick", 6), (15, "event", "ack")]:
            altered = rows.copy()
            altered[index] = dict(rows[index], **{field: value})
            path.write_text("\n".join(map(json.dumps, altered)))
            with self.assertRaises(ValueError):
                sup.verify_sender(folder, plan, sb.sha, sb.write)

    def test_reject_missing_source_edits(self):
        for case, tick in [("effects", 2), ("controls", 3)]:
            folder, plan = self.protocol(case)
            (folder/f"source-{tick}.scene").write_bytes((folder/"source-1.scene").read_bytes())
            with self.assertRaisesRegex(ValueError, "unchanged"):
                sup.verify_sender(folder, plan, sb.sha, sb.write)

    def test_order_and_binary(self):
        launch = Mock()
        sup.schedule(self.args, self.target, "hash", launch, lambda _: "hash")
        self.assertEqual([(call.args[1].name, call.kwargs.get("offline", False))
                          for call in launch.call_args_list],
                         [("controls", False), ("wall", False), ("wall", True),
                          ("legacy", False), ("effects", False)])
        with self.assertRaises(ValueError):
            sup.schedule(self.args, self.base, "hash", launch, lambda _: "mismatch")
        self.assertEqual(launch.call_count, 5)

    def test_offline_no_sender_and_separate_logs(self):
        wall = self.target/"supplement/wall"
        sb.write(wall/"exit.json", dict.fromkeys(self.jobs, 0))
        with patch.object(sb.subprocess, "Popen") as spawn:
            with self.assertRaises(ValueError):
                sb.launch(self.args, wall, offline=True)
            spawn.assert_not_called()
            sb.write(wall/"fixtures.json", {})
            spawn.return_value = Mock(returncode=0, pid=10, poll=lambda: 0)
            sb.launch(self.args, wall, offline=True)
            for call in spawn.call_args_list:
                env = call.kwargs["env"]
                self.assertEqual((env["VG_CASE"], env["VG_OFFLINE"], env["VG_RUN"]),
                                 ("offline", "1", str(wall)))
        self.assertEqual(sb.read(wall/"offline/exit.json"), dict.fromkeys(sb.vg.ENGINES, 0))

    def test_start_timeout_reaps_sender(self):
        job = Mock(pid=5, poll=lambda: None, returncode=1)
        with patch.object(sb.subprocess, "Popen", return_value=job), \
                patch.object(sb.time, "monotonic", side_effect=[0, 901]):
            with self.assertRaisesRegex(ValueError, "sender startup"):
                sb.launch(self.args, self.target/"controls", binary="b"*64)
        job.kill.assert_called_once()
        job.wait.assert_called_once()


if __name__ == "__main__":
    unittest.main()
