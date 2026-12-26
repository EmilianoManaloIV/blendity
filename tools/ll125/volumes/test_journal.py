# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU-only temporary journal doubles. No capture or project writes."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

import journal
import check
from test_check import populate, REV, write


def controller(run, engine, walks):
    if engine == "blender":
        return
    folder = run / "northlight"
    folder.mkdir(exist_ok=True)
    trace = []
    for route, walk in enumerate(walks):
        walk["ticks"] = 2
        for tick in (1, 2):
            height = tick if route % 2 == 0 else -tick
            if engine == "godot":
                trace.append([route//2, walk["direction"], tick, f"(0,{height},0)"])
            elif engine == "unity":
                trace.append(f"{route//2} {1-route%2*2} {tick} (0,{height},0)")
            else:
                trace.append(f"{route} {tick} X=0 Y=0 Z={height}")
    write(run / f"{engine}.walks.json", walks)
    write(folder / f"{engine}-walks.json", walks)
    if engine == "godot":
        write(folder / "godot-track.json", trace)
    else:
        name = "unity-walks.txt" if engine == "unity" else "unreal-track.txt"
        (folder / name).write_text("\n".join(trace))
    if engine == "unreal":
        (folder / "unreal-flat.txt").write_text("-1 1 X=-60 Y=0 Z=0\n-1 2 X=60 Y=0 Z=0\nPASS\n")


def sample(run, engine, case, values):
    phases = journal.PHASES[case]
    baseline = case in ("mixed", "freight")
    folder = (run if baseline else run / "supplement") / case
    (folder / engine).mkdir(parents=True)
    token = folder.as_posix() if baseline else "a123"
    reconnect = journal.REJOIN.get(case, 99)
    (folder / "port.txt").write_text("1234")
    if baseline:
        path = run / f"{engine}.{case}.json"
        row = check.read(path)
        if case == "mixed":
            for state in row["states"]:
                state["tick"] += 1
        write(path, dict(row, session=token))
    else:
        write(folder / "plan.json", dict(case=case, phases=phases, revision=REV, binary="b"*64,
                                         session=token, reconnectedSession="b456"))
        if case in journal.REJOIN:
            (folder / "port2.txt").write_text("1235")
            (folder / f"{engine}.closed").write_text(token)
    for tick, phase in enumerate(phases + (["offline"] if case == "wall" else []), 1):
        offline = phase == "offline"
        gen = 0 if offline else 2 if tick >= reconnect else 1
        session = ["offline", token, "b456"][gen]
        if not baseline and not offline:
            (folder / f"{engine}-{tick}.ok").write_text(session)
        data = {}
        if tick in (1, reconnect):
            caps = ["other"] if case == "legacy" else ["vg124"]
            data["sessions"] = dict(port=1233+gen, syncEnd=True, capabilities=caps)
            data["events"] = dict(syncEvents=[], syncObserved=True)
        if case == "mixed":
            data["mixed"] = dict(independentSolid=True)
        if ((case == "freight" and tick == 2) or
                (case == "controls" and (tick == 7 or tick == 8 and engine != "blender"))):
            data.setdefault("events", {}).update(observed=True, events=(
                values.get("restoredEvents", []) if tick == 8 else []))
        if case == "legacy":
            data["legacy"] = dict(traffic=True, actions=[])
        if case == "controls" and tick == 1:
            data["mansion"] = {key: values[key] for key in ("labels", "profiles")}
        if case == "controls" and tick >= 2:
            sites = values["toggles"] + [[False]*3]*2 + [[True]*3]
            data["toggles"] = dict(zip(journal.SITES, sites[tick-2]))
        if case == "wall":
            saved = engine + "/save"
            (folder / saved).write_bytes(b"test project")
            data["wall"] = dict(parts=values["parts"], manualId="box", manualManaged=False,
                                manualCenterMm=125, firstXmm=500 if tick < 3 else 250,
                                networkConnected=not offline, savedPath=saved,
                                savedSha256=hashlib.sha256(b"test project").hexdigest())
        if case == "effects":
            data["effects"] = dict(camera=values["camera"][:4] if tick == 1 else values["camera"][4:])
            if tick == 1:
                data["effects"].update({k: values[k] for k in ("water", "weather", "navigation")
                                        if k in values})
                scopes = [["room1"], ["room1", "cell2"], ["cell2"], [], ["cell2"], []]
                installations = []
                for i, names in enumerate(scopes):
                    row = dict(sensor="31", scopes=names, resident=int(bool(names)))
                    if engine != "blender":
                        row.update(inside=i < 3, observed=True,
                                   events={0: ["Enter"], 3: ["Exit"]}.get(i, []))
                    installations.append(row)
                data["cells"] = dict(installations=installations)
        raw = f"{engine}/{tick}.raw"
        write(folder / raw, data)
        for topic, payload in data.items():
            row = dict(engine=engine, case=case, phase=phase, session=session, tick=tick,
                       generation=gen, pid=2 if offline else 1, raw=raw, data=payload)
            with (folder / engine / (topic + ".jsonl")).open("a", encoding="utf8") as stream:
                print(json.dumps(row), file=stream)


class Export(unittest.TestCase):
    def test_staged_export_and_reaudit(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
            run = Path(tmp).resolve()
            populate(run, SOURCES)
            for engine in check.baseline.ENGINES:
                path = run / f"{engine}.volumes.json"
                expected = check.read(path)
                path.unlink()
                controller(run, engine, expected["walks"])
                for case in journal.PHASES:
                    sample(run, engine, case, expected)
            for name in ("mixed", "freight"):
                handshake = run / name / "godot/sessions.jsonl"
                saved = handshake.read_bytes()
                handshake.unlink()
                result = journal.audit(run, SOURCES, REV)
                self.assertIn(name + ".transport", result["errors"]["godot"])
                handshake.write_bytes(saved.replace(b'1234, "syncEnd": true', b'1234, "syncEnd": false'))
                result = journal.audit(run, SOURCES, REV, True)
                self.assertIn(name + ".transport", result["errors"]["godot"])
                handshake.write_bytes(saved)
            cells = run / "supplement/effects/blender/cells.jsonl"
            saved = cells.read_bytes()
            cells.write_bytes(saved.replace(b'"sensor":', b'"events":["Enter"],"sensor":', 1))
            result = journal.audit(run, SOURCES, REV)
            self.assertIn("installed scopes", result["errors"]["blender"])
            cells.write_bytes(saved)
            events = run / "supplement/controls/blender/events.jsonl"
            saved = events.read_bytes()
            row = json.loads(saved.splitlines()[-1])
            row.update(tick=8, phase="restored", data=dict(events=["Enter"], observed=True))
            events.write_bytes(saved + json.dumps(row).encode())
            result = journal.audit(run, SOURCES, REV)
            self.assertIn("toggles", result["errors"]["blender"])
            events.write_bytes(saved)
            camera = run / "supplement/effects/unity/effects.jsonl"
            original = camera.read_bytes()
            camera.write_bytes(original.replace(b'hall', b'local'))
            self.assertIn("unity", journal.audit(run, SOURCES, REV, True)["errors"])
            self.assertFalse(list(run.glob("*.volumes.json")))
            camera.write_bytes(original)
            report = journal.audit(run, SOURCES, REV)
            self.assertTrue(report["complete"], report)
            self.assertFalse(list(run.glob("*.volumes.json")))
            self.assertTrue(journal.audit(run, SOURCES, REV, True)["complete"])
            self.assertTrue(check.validate(run, SOURCES, REV)["complete"])
            self.assertTrue(journal.audit(run, SOURCES, REV)["complete"])
            with self.assertRaises(FileExistsError):
                journal.audit(run, SOURCES, REV, True)
            raw = run / "mixed/unity/1.raw"
            raw.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "index"):
                journal.audit(run, SOURCES, REV)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--sources", type=Path, required=True)
    SOURCES = parser.parse_args().sources
    unittest.main(argv=[__file__])
