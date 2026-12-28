# SPDX-License-Identifier: GPL-2.0-or-later
"""Factory-startup Blender replay of the world, binding and lighting records from the 1130 driver."""
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender"))
from blendity_livelink import apply, photometry, stream


def close(actual, expected):
    return all(math.isclose(x, y, abs_tol=1e-6) for x, y in zip(actual, expected, strict=True))


def check_world(world, body):
    nodes = world.node_tree.nodes
    assert nodes["BL Output"].is_active_output
    assert nodes["BL Background"].inputs["Strength"].default_value == body["strength"]
    for stop, channel in zip(nodes["BL Ramp"].color_ramp.elements, ("ground", "equator", "sky"), strict=True):
        assert close(stop.color, [*body[channel], 1])
    assert nodes["BL Half"].inputs[0].links[0].from_node.name == "BL Elevation"
    assert nodes["BL Elevation"].operation == "SUBTRACT"
    for i, (name, scale) in enumerate((("BL Above", 1), ("BL Below", -4))):
        root = nodes["BL Elevation"].inputs[i].links[0].from_node
        assert root.operation == "SQRT" and root.inputs[0].links[0].from_node == nodes[name]
        assert nodes[name].operation == "MULTIPLY" and nodes[name].use_clamp
        assert nodes[name].inputs[1].default_value == scale


def replay(path, baseline):
    scene = bpy.context.scene
    original = scene.world
    hello = json.loads(path.with_suffix(".client").read_bytes())
    peer = hello["ll125"].split("|")[1]
    rx = stream.Stream()
    wire = path.read_bytes()
    rx.feed(wire)
    a = apply.Applier(scene)
    session = stream.Session(peer, photometry.LL125_HANDLERS)
    seen = 0
    try:
        for msg, att in rx.messages():
            if msg["t"] in ("world", "ll125"):
                session.dispatch(a, msg, att)
            if msg["t"] != "ll125_lights" or msg["body"]["type"] != "environment":
                continue
            seen += 1
            assert msg["owner"] == "0" and msg["body"]["mode"] == 0
            old = [json.loads(row) for row in path.with_suffix(".returns").read_bytes().splitlines()]
            receipt, = [row for row in old if row.get("feature") == "lights" and row["owner"] == "0"
                        and row["revision"] == msg["revision"] and row["session"] == msg["session"]]
            assert receipt["status"] == "rejected"
            session.dispatch(a, msg, att)
            ack = json.loads(session.outgoing)
            session.outgoing.clear()
            print(path.parent.name, path.name, hashlib.sha256(wire).hexdigest(), a.status125, ack)
            assert ack == dict(receipt, status="rejected" if baseline else "applied")
            if baseline:
                continue
            world = scene.world
            check_world(world, msg["body"])
            # Stale, unresolved, invalid and unhandled updates must not change the world.
            def submit(revision, status, **changes):
                session.dispatch(a, dict(msg, revision=str(revision), body=dict(msg["body"], **changes)), b"")
                assert json.loads(session.outgoing)["status"] == status, a.status125
                session.outgoing.clear()

            submit(1, "rejected")
            for change in (dict(mode=2), dict(mode=1), dict(strength=-1), dict(reflection_intensity=2),
                           dict(sky=[0, 0]), dict(mode=False), dict(hdri_asset="42"), dict(rotation_deg=15)):
                submit(2, "rejected", **change)
                check_world(world, msg["body"])
            original_fields = world["blendity_world"]
            for field in ("Sun Disc", "Horizon Band"):
                world["blendity_world"] = json.dumps({field: 1})
                submit(2, "rejected")
            world["blendity_world"] = original_fields
            world["blendity_override"] = True
            submit(2, "rejected")
            del world["blendity_override"]
            submit(2, "applied", strength=2, sky=[.1, .3, .5])
            check_world(world, dict(msg["body"], strength=2, sky=[.1, .3, .5]))
            output = world.node_tree.nodes["BL Output"]
            output.target = "CYCLES"
            submit(3, "rejected")
            assert output.target == "CYCLES"
            output.target = "ALL"
            strength = world.node_tree.nodes["BL Background"].inputs["Strength"]
            strength.default_value = .125
            submit(3, "rejected")
            a.on_world({"mode": "gradient", "strength": 5}, b"")
            assert scene.world == world and strength.default_value == .125
        assert seen == 1 and not rx.pending_bytes()
    finally:
        a.restore_look()
    assert scene.world == original


if __name__ == "__main__":
    assert bpy.app.background and not bpy.data.filepath and "--factory-startup" in sys.argv
    root = Path(sys.argv[sys.argv.index("--") + 1])
    audit = json.loads((root / "audit.json").read_bytes())
    counts = Counter()
    for case, observations in audit["cases"].items():
        for engine, observation in observations.items():
            for key, count in observation["receipts"].items():
                if key.startswith("environment/"):
                    counts[engine, key] += count
        for index in (0, 1):
            replay(root / "wire" / case / f"blender-{index}.bin", "--baseline" in sys.argv)
    assert len(audit["cases"]) == 10
    print("Original driver", counts)
    print("PASS 20 captured environment receipts", "baseline" if "--baseline" in sys.argv else "updated")
