# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU preflight for the joined 1387/1388 probes. Requires PowerShell 7.

--wire-run RUN additionally replays retained Mixed and Freight streams.
--run RUN --revision SHA additionally requires real transport and wall receipts.
Neither mode writes to the capture or substitutes for journal.py or check.py.
"""
import argparse
import json
from pathlib import Path
import re
import runpy
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import journal
import journal_inputs as reader
import sandbox
import supplement
from check import exact, require
from probes.ue_volume import Journal

HERE = Path(__file__).resolve().parent
UNITY = sandbox.ROOT
GODOT = HERE
with patch.object(sys, "path", sys.path.copy()):
    from probes import blive


def schedule(run):
    # Source fingerprint identifies this CPU input only. Never use it for a live run.
    args = SimpleNamespace(sender=HERE/"probes/sender.cpp")
    launches = []
    plans = {}

    def launch(args, folder, binary=None, offline=False):
        if offline:
            exact(binary, None, "offline sender")
            require(folder == run/"supplement/wall", "offline reuse")
        else:
            plans[folder.name] = supplement.create_plan(folder, "a"*40, binary, sandbox.write)
        raw = (folder/"plan.json").read_text(encoding="utf8")
        plan = plans[folder.name]
        exact(reader.decode(raw), plan, "serialized plan")
        launches.append(dict(launch="offline" if offline else folder.name,
                             revision=plan["revision"], raw=raw))

    supplement.schedule(args, run, sandbox.sha(args.sender), launch, sandbox.sha)
    exact([row["launch"] for row in launches],
          ["controls", "wall", "offline", "legacy", "effects"], "launch order")
    return launches


class Integration(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory(dir=HERE)
        self.addCleanup(scratch.cleanup)
        self.run = Path(scratch.name).resolve()
        self.launches = schedule(self.run)

    def test_unity_consumes_serialized_schedule_including_offline(self):
        probe = UNITY/"tools/ll125/volumes/probes/VGProbe.cs"
        self.assertIn('plan=VGPlan.Parse(File.ReadAllText(FileAt("plan.json")),name,',
                      "".join(probe.read_text(encoding="utf8").split()))
        # Reuse 1387's in-memory MiniJson + VGPlan host, without editor assemblies.
        with patch.object(sys, "path", sys.path.copy()):
            host = runpy.run_path(str(UNITY/"tests/ll125/test_unity1387.py"))["RUN"]
        process = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", host],
                                 cwd=UNITY, input=json.dumps(self.launches), text=True,
                                 capture_output=True, timeout=60)
        self.assertEqual(process.returncode, 0, process.stderr)
        results = process.stdout.splitlines()
        self.assertEqual(len(results), len(self.launches))
        for item, line in zip(self.launches, results):
            plan = reader.decode(item["raw"])
            with self.subTest(launch=item["launch"]):
                exact(reader.decode(line), {key: plan[key] for key in
                      ("session", "reconnectedSession", "phases")}, "Unity plan")

    def test_reader_and_python_receivers_share_generations(self):
        exact(supplement.RESTART, reader.REJOIN, "rejoin boundaries")
        exact(blive.PHASES, reader.PHASES, "Blender phases")
        for item in self.launches:
            plan = reader.decode(item["raw"])
            case = plan["case"]
            folder = self.run/"supplement"/case
            exact(blive.plan_for(folder, case), plan, "Blender plan")
            receiver = Journal(folder, item["launch"])
            if receiver.offline:
                self.assertEqual(receiver.context(4), ("offline", "offline", 0))
                continue
            exact(plan["phases"], reader.PHASES[case], "journal phases")
            first = (folder/"session.txt").read_text()
            self.assertRegex(first, "^[a-f0-9]{32}$")
            exact(first, plan["session"], "first token")
            second = folder/"reconnect.txt"
            self.assertEqual(second.exists(), case in reader.REJOIN)
            token = second.read_text() if second.exists() else ""
            exact(token, plan["reconnectedSession"], "second token")
            if second.exists():
                self.assertRegex(token, "^[a-f0-9]{32}$")
                self.assertNotEqual(first, token)
            for tick, phase in enumerate(plan["phases"], 1):
                reconnect = tick >= reader.REJOIN.get(case, 99)
                self.assertEqual(receiver.context(tick),
                                 (phase, token if reconnect else first, 2 if reconnect else 1))
                # Advance only the CPU context cursor. No simulated checkpoint or receipt.
                receiver.last = tick

    def test_godot_plans_and_baseline_sessions(self):
        source = (GODOT/"probes/godot_volume.gd").read_text(encoding="utf8")
        phases = reader.decode(source.split("const PHASES = ", 1)[1].split("var tree", 1)[0])
        for item in self.launches:
            plan = reader.decode(item["raw"])
            exact(phases[plan["case"]], plan["phases"], "Godot plan")
        restart = re.search(r'if label in (\[.*?\]) and not await reconnect\(\)', source)
        self.assertIsNotNone(restart)
        self.assertCountEqual(reader.decode(restart[1]),
                              [phases[k][tick-1] for k, tick in reader.REJOIN.items()])
        # GDScript is not executed in CPU preflight. Check both live call sites.
        entry = (GODOT/"probes/glive.gd").read_text(encoding="utf8")
        self.assertIn('mode in ["mixed","freight"]', entry)
        self.assertIn("extra.baseline_hello(peer.get_connected_port(),hello)", entry)
        self.assertLess(entry.index("extra.baseline(tick)"), entry.index('save("godot-%s.ok"'))
        baseline = source.split("func baseline(number):")[1].split("\nfunc ", 1)[0]
        self.assertIn("if tick == 1: record_session()", baseline)
        writer = source.split("func record_session():")[1].split("\nfunc ", 1)[0]
        self.assertIn('record("sessions",{"port":port,"capabilities":caps,"syncEnd":synced})', writer)
        self.assertIn('caps.append("vg124")', writer)


def replay(run):
    """Historical wire is evidence of framing and owner delivery only."""
    stream = runpy.run_path(str(sandbox.ROOT/"bridges/blender/blendity_livelink/stream.py"))["Stream"]
    evidence = reader.Evidence(run)
    for case in ("mixed", "freight"):
        inventories = []
        for engine in ("godot", "blender"):
            decoder, sync = stream(), blive.Sync()
            decoder.feed(evidence.read(evidence.run/case, engine + ".wire"))
            for message, _ in decoder.messages():
                sync.accept(message)
            require(not decoder.pending_bytes() and sync.complete and sync.owners, engine + " sync")
            inventories.append(sync.owners)
        require(inventories[0] == inventories[1], case + " wire owner disagreement")
        print(case, len(inventories[0]), "owners in both retained streams")


def handshakes(peer):
    """Compare each first receipt with its independently retained hello."""
    peer.transport()
    evidence, folder = peer.evidence, peer.folder
    ticks = [1]
    if peer.case in reader.REJOIN:
        ticks.append(reader.REJOIN[peer.case])
    if peer.engine == "unreal":
        hellos = evidence.text(folder, "ue-hello.jsonl").splitlines()
        exact(len(hellos), len(ticks), "Unreal hello count")
    for generation, tick in enumerate(ticks, 1):
        data = peer.get("sessions", tick)
        key = f"{peer.engine}/{peer.case}/sessions/{tick}"
        raw = evidence.fields[key][1]
        if peer.engine == "unreal":
            hello = reader.decode(hellos[generation-1])
            exact(data["hello"], hello, "Unreal offer")
            exact(evidence.record(evidence.run, raw)["session"], data, "Unreal receipt")
        else:
            sent = evidence.text(folder, f"{peer.engine}/{generation}.hello")
            hello = reader.decode(sent)
            if peer.engine == "unity":
                detail = evidence.text(evidence.run, raw)
                require(detail.startswith(sent), "Unity offer")
                frames = detail[len(sent):].splitlines()
                require("sync" in frames and "sync_end" in frames and
                        frames.index("sync") < frames.index("sync_end"), "Unity sync")
            elif peer.engine == "godot":
                source = evidence.record(evidence.run, raw)
                if peer.case != "legacy":
                    from test_godot_volume import check_handshake
                    check_handshake(hello, source, data)
                else:
                    require(source["offer"] == hello, "Godot legacy offer")
                    exact(source["port"], data["port"], "Godot endpoint")
                    exact(data["capabilities"], hello["caps"], "Godot legacy capabilities")
                    exact([kind for _, kind in source["frames"] if kind in ("sync", "sync_end")],
                          ["sync", "sync_end"], "Godot legacy sync")
                if generation == 2:
                    require(source["frames"][0][1] == "EOF", "Godot reconnect without EOF")
            else:
                exact(data["offer"], hello, "Blender offer")
                exact(evidence.record(evidence.run, raw)["transport"], data, "Blender receipt")
        exact(hello["t"], "client", "client hello")
        if peer.case == "legacy":
            require("vg" not in hello, "legacy hello")
        else:
            exact(hello["vg"], 1, "VG1 hello")


def receipts(run, revision):
    """Read native outputs in place. Verify sender fixtures without calling a writer."""
    evidence = reader.Evidence(run)
    run = evidence.run
    errors = {}
    baseline = evidence.record(run, "baseline.json")
    exact(baseline["errors"], {}, "baseline failures")
    exact(baseline["revision"], revision, "baseline revision")
    binary = baseline["binary"]
    require(re.fullmatch("[0-9a-f]{40}", revision), "revision")
    require(re.fullmatch("[0-9a-f]{64}", binary), "binary")

    def verify_peer(engine, case):
        mixed = evidence.record(run, engine + ".mixed.json")
        if case in ("mixed", "freight"):
            header = evidence.record(run, f"{engine}.{case}.json")
            for key, value in dict(engine=engine, case=case, revision=revision, binary=binary,
                                   source="receiver", bridge="1.2.5", mode="live").items():
                exact(header[key], value, key)
        exact(mixed["revision"], revision, "revision")
        exact(mixed["binary"], binary, "binary")
        peer = reader.Case(evidence, engine, case, mixed)
        handshakes(peer)
        if case == "wall":
            journal.wall(peer)
        if (peer.folder/engine/"gaps.jsonl").exists():
            print(engine, case, "qualification gaps retained")

    for case in reader.PHASES:
        if case in supplement.PHASES:
            folder = run/"supplement"/case
            journal.collect(errors, case + ".sender", lambda: supplement.verify_sender(
                folder, evidence.record(folder, "plan.json"), sandbox.sha,
                lambda path, actual: exact(evidence.record(folder, path.name), actual, "fixtures")))
        for engine in sandbox.vg.ENGINES:
            journal.collect(errors, engine + "." + case, lambda: verify_peer(engine, case))
    from test_godot_volume import audit_baselines
    journal.collect(errors, "godot.baselines", lambda: audit_baselines(run))
    require(not errors, json.dumps(errors, indent=2))
    print("Transport and wall receipts checked. Run journal.py separately for qualification.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wire-run", type=Path)
    parser.add_argument("--run", type=Path)
    parser.add_argument("--revision")
    args = parser.parse_args()
    if bool(args.run) != bool(args.revision):
        parser.error("--run and --revision must be supplied together")
    result = unittest.main(argv=[__file__], exit=False)
    if not result.result.wasSuccessful():
        raise SystemExit(1)
    if args.wire_run:
        replay(args.wire_run)
    if args.run:
        receipts(args.run, args.revision)
