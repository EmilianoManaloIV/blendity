# SPDX-License-Identifier: GPL-2.0-or-later
"""Disposable CPU controls for 1396. These are never native run evidence."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

with patch.object(sys, "path", sys.path.copy()):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools/ll125/volumes"))
    from test_journal_integration import handshakes, reader


def lines(rows):
    return "".join(json.dumps(row) + "\n" for row in rows)


class Capture:
    """Share each data object between the row and raw file until serialization."""

    def __init__(self, engine):
        self.engine = engine
        self.plan = dict(case="wall", phases=["before", "reconnected", "refreshed"],
                         revision="a"*40, binary="b"*64, session="c"*32, reconnectedSession="d"*32)
        self.files = {"port.txt": "4101", "port2.txt": "4102", engine+".closed": "c"*32}
        self.rows, self.raw = [], []
        for tick, phase in enumerate(self.plan["phases"], 1):
            gen = 1 if tick == 1 else 2
            token = self.plan["session" if gen == 1 else "reconnectedSession"]
            self.files[f"{engine}-{tick}.ok"] = token
            path = f"blender/{tick}.raw.json" if engine == "blender" else f"unreal/{tick}.raw"
            header = dict(engine=engine, case="wall", phase=phase, tick=tick, generation=gen,
                          session=token, pid=123, raw=path)
            data = dict(port=4100+gen, syncEnd=True, capabilities=["ll125", "vg124"])
            self.rows.append(dict(header, data=data))
            if engine == "blender":
                self.raw.append(dict(header, transport=data))
                self.blender(data, tick, gen)
            else:
                self.unreal(data, tick, gen)

    def blender(self, data, tick, gen):
        hello = dict(t="client", caps=["ll125"], vg=1)
        self.files[f"blender/{gen}.hello"] = lines([hello])
        wire = "blender.wire" if gen == 1 else "blender-2.wire"
        frames = [dict(t="hello", protocol="blendity-livelink/1"), dict(t="sync", objects=2),
                  dict(t="object", id=9), dict(t="object", id=gen), dict(t="sync_end")]
        counts = dict(hello=1, sync=1, object=2, sync_end=1)
        if tick == 3:
            frames.append(dict(t="update", bin=3))
            counts["update"] = 1
        self.files[wire] = lines(frames) + ("a\nb" if tick == 3 else "")
        data.update(wire=wire, bytes=len(self.files[wire]), counts=counts,
                    offer=hello, syncedOwners=[gen, 9])

    def unreal(self, data, tick, gen):
        hello = dict(t="client", ll125=f"1|peer{gen}|ready|vg=1", vg=1)
        if tick < 3:
            self.files["ue-hello.jsonl"] = self.files.get("ue-hello.jsonl", "") + lines([hello])
        self.files["ue-closed.txt"] = "1 4101 Blendity closed the connection\n"
        self.files["ue-sync.txt"] = "4101 10\n4102 4\n4102 8\n"
        count = [12, 5, 9][tick-1]
        data.update(hello=hello, messages=count, sync=[[4101, 10], [4102, 4], [4102, 8]][:tick])
        self.raw.append(dict(tick=tick, pid=123, plan=self.plan.copy(), session=data,
                             native=[f"step {tick} wall 1 {count}"],
                             state=[f"{count} 0", f"transport {gen} {4100+gen} {count}"]))

    def verify(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)/"supplement/wall"
            (root/self.engine).mkdir(parents=True)
            self.files["plan.json"] = json.dumps(self.plan)
            self.files[self.engine+"/sessions.jsonl"] = lines(self.rows)
            for row, raw in zip(self.rows, self.raw):
                self.files[row["raw"]] = json.dumps(raw)
            for name, text in self.files.items():
                (root/name).write_bytes(text.encode())
            handshakes(reader.Case(reader.Evidence(Path(tmp)), self.engine, "wall", self.plan))


class SyncProof(unittest.TestCase):
    def test_complete_reconnect_with_count_reset(self):
        for engine in ("blender", "unreal"):
            with self.subTest(engine=engine):
                Capture(engine).verify()

    def test_every_tick_requires_its_native_sidecar(self):
        for engine in ("blender", "unreal"):
            for field in ("missing", "pid", "tick", "path"):
                with self.subTest(engine=engine, field=field):
                    capture = Capture(engine)
                    if field == "missing":
                        capture.rows.pop()
                    elif field == "path":
                        capture.rows[-1]["raw"] = engine+"/other.raw"
                    else:
                        capture.raw[-1][field] = 42
                    with self.assertRaises(ValueError):
                        capture.verify()

    def test_matching_row_and_raw_cannot_invent_applied_sync(self):
        for engine, changes in (
            ("blender", dict(counts={}, syncedOwners=[], bytes=0, wire="stale.wire",
                             offer=dict(t="client", vg=1, caps=["other"]))),
            ("unreal", dict(messages=0, sync=[], hello=dict(t="client", vg=1, ll125="1|x|ready|"))),
        ):
            for tick in (1, 2, 3):
                for field, value in changes.items():
                    with self.subTest(engine=engine, tick=tick, field=field):
                        capture = Capture(engine)
                        capture.rows[tick-1]["data"][field] = value
                        with self.assertRaises(ValueError):
                            capture.verify()

    def test_blender_wire_must_prove_each_prefix_and_account_for_all_bytes(self):
        for fault in ("partial", "future", "extra", "truncated", "unsorted", "generation", "missing"):
            with self.subTest(fault=fault):
                capture = Capture("blender")
                second = capture.rows[1]["data"]
                if fault == "partial":
                    second["bytes"] += 1
                elif fault == "future":
                    second["bytes"] -= len(lines([dict(t="sync_end")]))
                    del second["counts"]["sync_end"]
                elif fault == "extra":
                    capture.files["blender.wire"] += lines([dict(t="update")])
                elif fault == "truncated":
                    capture.files["blender-2.wire"] = capture.files["blender-2.wire"][:-1]
                    capture.rows[2]["data"]["bytes"] -= 1
                elif fault == "unsorted":
                    second["syncedOwners"].reverse()
                elif fault == "generation":
                    capture.raw[2]["generation"] = 1
                else:
                    del capture.files["blender-2.wire"]
                with self.assertRaises(ValueError):
                    capture.verify()

    def test_blender_empty_inventory_even_with_matching_sync_end(self):
        capture = Capture("blender")
        wire = lines([dict(t="hello", protocol="blendity-livelink/1"),
                      dict(t="sync", objects=0), dict(t="sync_end")])
        capture.files["blender.wire"] = wire
        data = capture.rows[0]["data"]
        data.update(bytes=len(wire), syncedOwners=[])
        del data["counts"]["object"]
        with self.assertRaises(ValueError):
            capture.verify()

    def test_blender_cannot_rewind_to_an_earlier_complete_frame(self):
        capture = Capture("blender")
        second, third = capture.rows[1:]
        second["data"], third["data"] = third["data"], second["data"]
        capture.raw[1]["transport"] = second["data"]
        capture.raw[2]["transport"] = third["data"]
        with self.assertRaises(ValueError):
            capture.verify()

    def test_blender_wall_refresh_cannot_reuse_reconnect_prefix(self):
        capture = Capture("blender")
        reconnect = capture.rows[1]["data"]
        capture.files["blender-2.wire"] = capture.files["blender-2.wire"][:reconnect["bytes"]]
        capture.rows[2]["data"] = capture.raw[2]["transport"] = reconnect
        with self.assertRaisesRegex(ValueError, "stale byte count"):
            capture.verify()

    def test_unreal_wall_change_requires_new_messages_even_without_another_sync(self):
        capture = Capture("unreal")
        capture.files["ue-sync.txt"] = "4101 10\n4102 4\n"
        raw = capture.raw[2]
        raw["session"]["sync"].pop()
        capture.verify()
        raw["session"]["messages"] = 5
        raw["native"][0] = "step 3 wall 1 5"
        raw["state"] = ["5 0", "transport 2 4102 5"]
        with self.assertRaises(ValueError):
            capture.verify()

    def test_unreal_sync_log_is_an_ordered_cumulative_prefix(self):
        for log in ("4101 10\n", "4102 4\n4101 10", "4101 10\n4102 4\n4102 8\n4102 9",
                    "4101 10\n4102 4\n4102 8\n4101 15", "4101 10\n4102 4\n4102 4",
                    "4101 0\n4102 4\n4102 8", "4101 10\n4103 4\n4102 8"):
            with self.subTest(log=log):
                capture = Capture("unreal")
                capture.files["ue-sync.txt"] = log
                with self.assertRaises(ValueError):
                    capture.verify()
        capture = Capture("unreal")
        capture.rows[1]["data"]["sync"].append([4102, 8])
        with self.assertRaises(ValueError):
            capture.verify()

    def test_unreal_duplicate_or_contradictory_stamps(self):
        for field, extra in (("native", "step 2 wall 0 0"), ("state", "transport 1 4101 0"),
                             ("state", "9 0"), ("native", "step 3 wall 1 9"),
                             ("native", "detail\nstep 2 wall 0 0"), ("state", 9)):
            with self.subTest(field=field, extra=extra):
                capture = Capture("unreal")
                capture.raw[-1][field].insert(1, extra)
                with self.assertRaises(ValueError):
                    capture.verify()

    def test_unreal_independent_native_identity_and_transport(self):
        for fault in ("loss", "identity", "stamp", "step", "count", "plan", "caps"):
            with self.subTest(fault=fault):
                capture = Capture("unreal")
                raw = capture.raw[-1]
                if fault == "loss":
                    capture.files["ue-closed.txt"] = "1 4102 Blendity closed the connection"
                elif fault == "identity":
                    for row in capture.rows[1:]:
                        row["data"]["hello"] = capture.rows[0]["data"]["hello"]
                    capture.files["ue-hello.jsonl"] = lines([capture.rows[0]["data"]["hello"]]*2)
                elif fault == "stamp":
                    raw["state"][-1] = "transport 1 4101 9"
                elif fault == "step":
                    raw["native"][0] = "step 2 wall 1 9"
                elif fault == "count":
                    raw["state"][0] = "5 0"
                elif fault == "plan":
                    raw["plan"]["session"] = "e"*32
                else:
                    raw["session"]["capabilities"] = ["vg124"]
                with self.assertRaises(ValueError):
                    capture.verify()


if __name__ == "__main__":
    unittest.main()
