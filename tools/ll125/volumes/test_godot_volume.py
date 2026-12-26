# SPDX-License-Identifier: GPL-2.0-or-later
"""Godot probe controls. Optional --wall F checks actual raw observations in place."""
import hashlib
import json
from pathlib import Path
import re
import sys
import unittest

PROBES = Path(__file__).parent / "probes"
SOURCE = (PROBES / "godot_volume.gd").read_text(encoding="utf8")
ENTRY = (PROBES / "glive.gd").read_text(encoding="utf8")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_shapes(rows, refreshed):
    require(len(rows) == 67, "wall shape count")
    seen = set()
    manual = []
    for row in rows:
        require(row["owner"] == "10" and row["owned"] is True and row["area"] is False
                and row["disabled"] is False and row["shape"] == "BoxShape3D", "wall ownership")
        if row["manual"] != "":
            require(isinstance(row["manual"], str) and re.fullmatch("[0-9a-f]{32}", row["manual"]),
                    "manual identity")
            require(not row["part"] and row["managed"] is False and row["generated"] is False
                    and row["local"][0] == [.125, 0, 0], "manual box")
            manual.append(row["manual"])
            continue
        part = row["part"]
        require(row["generated"] is True and row["managed"] is True and part not in seen, "part")
        seen.add(part)
        level, col = divmod(int(part)-1, 11)
        x = 5-col + (.25 if refreshed and col == 0 else 0)
        require(row["local"][0] == [x, level+.5, 0], "part center")
    require(len(manual) == 1 and seen == set(map(str, range(1, 67))), "wall inventory")
    return manual[0]


def audit(folder):
    root = folder / "godot"
    digest = hashlib.sha256((root / "wall.tscn").read_bytes()).hexdigest()
    journal = [json.loads(line) for line in (root / "wall.jsonl").read_text().splitlines()]
    require(len(journal) == 4, "wall stages")
    phases = ("before", "reconnected", "refreshed", "offline")
    for tick, (row, phase) in enumerate(zip(journal, phases), 1):
        path = f"godot/{tick}.raw.json"
        raw = json.loads((folder / path).read_bytes())
        require(row["tick"] == tick and row["raw"] == path and row["phase"] == raw["phase"] == phase
                and row["pid"] == raw["pid"] and row["generation"] == raw["generation"] == (1, 2, 2, 0)[tick-1], phase)
        data = row["data"]
        identity = check_shapes(raw["shapes"], tick >= 3)
        require(identity == data["manualId"] == journal[0]["data"]["manualId"], "manual replacement")
        require((row["pid"] == journal[0]["pid"]) == (tick != 4), "process reuse")
        if tick >= 3:
            require(data["savedPath"] == "godot/wall.tscn" and data["savedSha256"] == digest, "scene")
        if tick == 4:
            require(raw["sha256"] == digest and data["networkConnected"] is False
                    and not raw["frames"], "offline")
    require(journal[0]["session"] != journal[1]["session"] == journal[2]["session"], "reconnect")


def function(name):
    return SOURCE.split("func " + name + "(", 1)[1].split("\nfunc ", 1)[0]


class Controls(unittest.TestCase):
    def test_opt_in_and_offline(self):
        self.assertIn('OS.get_environment("VG_SUPPLEMENT")', ENTRY)
        self.assertLess(ENTRY.index("extra.execute()"), ENTRY.index('read("port.txt")'))
        self.assertLess(function("execute").index("return await reopen()"),
                        function("execute").index("open_generation()"))
        for forbidden in ("open_generation", "box(", "Applier", "ResourceSaver", ".ok"):
            self.assertNotIn(forbidden, function("reopen"))
        self.assertIn("CACHE_MODE_IGNORE", function("reopen"))

    def test_transport(self):
        for needle in ("tree.Stream.new()", "StreamPeerTCP.new()", "port2.txt", "generation,FileAccess.WRITE"):
            self.assertIn(needle, function("open_generation"))
        self.assertLess(function("reconnect").index("STATUS_NONE"), function("reconnect").index("godot.closed"))
        self.assertIn("synced and not stream.pending_bytes()", function("barrier"))
        self.assertIn("stream.error.is_empty()", function("drain"))
        self.assertIn('offer.erase("vg")', function("open_generation"))

    def test_attachment_split_after_header(self):
        # link_stream consumes the newline before any binary payload arrives.
        # A zero unread byte count alone does not establish a frame boundary.
        self.assertIn("stream._header.is_empty()", function("barrier"))
        self.assertIn("extra.synced and stream._header.is_empty()", ENTRY)
        self.assertIn("complete and not stream.pending_bytes()", ENTRY)

    def test_queries_and_callbacks(self):
        self.assertIn("collide_with_areas = areas", function("ray"))
        self.assertIn("collide_with_bodies = not areas", function("ray"))
        self.assertIn("cs == mixed_box", function("ray"))
        self.assertIn("group_stayed", function("listen"))
        self.assertIn("group_cancelled", function("listen"))
        self.assertIn("runtime.bind_local", function("camera_samples"))
        self.assertIn("map_get_path", function("routes"))
        self.assertIn("gaps", function("observe"))

    def test_invalid_manual_identity(self):
        for bad in (True, False, 1, "a"*31, "z"*32):
            row = dict(owner="10", owned=True, area=False, disabled=False, shape="BoxShape3D",
                       manual=bad, generated=False, managed=False, part="", local=[[.125, 0, 0]])
            with self.assertRaisesRegex(ValueError, "manual identity"):
                check_shapes([row] * 67, False)

    def test_invalid_wall_inputs(self):
        # Invalid in-memory inputs only. No fixture is written or exported.
        row = dict(owner="10", owned=True, area=False, disabled=False, shape="BoxShape3D",
                   manual="", generated=True, managed=True, part="1", local=[[5, .5, 0]])
        for change, reason in [({"owner": "11"}, "ownership"), ({"disabled": True}, "ownership"),
                               ({"manual": "a"*32}, "manual box"), ({}, "part$")]:
            with self.assertRaisesRegex(ValueError, reason):
                check_shapes([dict(row, **change)] * 67, False)
        with self.assertRaisesRegex(ValueError, "center"):
            check_shapes([row] * 67, True)
        with self.assertRaisesRegex(ValueError, "count"):
            check_shapes([], False)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--wall":
        audit(Path(sys.argv[2]))
    else:
        unittest.main()
