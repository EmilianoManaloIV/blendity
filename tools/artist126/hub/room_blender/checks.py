# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for observations taken by the native Blender probe."""

from collections import Counter
import math


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def png_byte(value):
    # Blender RNA exposes byte-backed PNG channels normalized by 255, even for sRGB.
    return round(255 * value)


def check_wall_keys(walls, copy):
    keys = {role: image["texture"] for role, image in walls.items()}
    require(len(set(keys.values())) == 3 and keys == {role: image["texture"] for role, image in copy.items()},
            "wall texture sharing")


def check_inventory(objects, stage):
    parents = {"10": 0, "11": 10, "20": 0, "21": 20, "22": 21, "23": 21, "30": 0, "40": 0, "41": 0}
    if stage < 2:
        parents["12"] = 10
    require({key: item["parent"] for key, item in objects.items()} == parents, "unexpected owner inventory")
    require(objects["23"]["name"] == "Baked Staircase", "lost baked stairs")


def check_uv(native, wire, loops):
    require(loops > 0 and set(native) == set(wire)
            and set(native) in ({"UVMap"}, {"UVMap", "Blendity UV2"}), "missing or unexpected UV set")
    for name, values in native.items():
        require(len(values) == len(wire[name]) == loops and
                all(len(pair) == len(ref) == 2 and
                    all(math.isfinite(v) and abs(v - w) < 1e-5 for v, w in zip(pair, ref))
                    for pair, ref in zip(values, wire[name])), f"{name} differs from mesh payload")
        require(all(max(axis) - min(axis) > 1e-6 for axis in zip(*values)), f"collapsed {name}")


def active_slots(receiver, owner):
    """Keep incomplete assignments visible even if ownership or shader validation fails."""
    obj = receiver.objects.get(owner)
    if obj is None or obj.type != "MESH":
        return {"error": "missing mesh"}
    indices = Counter(p.material_index for p in obj.data.polygons)
    keys = receiver.slots.get(owner, ())
    rows = []
    for index, count in sorted(indices.items()):
        slot = obj.material_slots[index] if index < len(obj.material_slots) else None
        mat = slot.material if slot else None
        key = keys[index] if index < len(keys) else None
        msg = receiver.material_msgs.get(key, {})
        rows.append(dict(index=index, faces=count, sender_key=key, sender=msg.get("name"),
                         native_key=mat.get("blendity_key") if mat else None,
                         native=mat.name if mat else None, link=slot.link if slot else None,
                         requested=sorted(msg.get("maps", {}))))
    return rows


def check_maps(manifest, name, images, stage):
    material, = [m for m in manifest["materials"].values() if m["name"] == name]
    maps = {} if stage == 0 and name == "Office Ceiling" else material["maps"]
    require(images.keys() == maps.keys(), f"{name} map set")
    for role, path in maps.items():
        expected = manifest["images"][path]
        image = images[role]
        require(image["size"] == [expected["width"], expected["height"]]
                and image["pixels"] == list(reversed(expected["pixels_rgb"])), f"{name} wrong {role}")


def check_mesh(item, key, stage, manifest):
    require(item["binding"] and item["binding"] == item["owner"], f"{key} mesh ownership")
    left = -.5 if key == "30" else (-4.25 if key == "10" and stage == 2 else -5.75)
    right = .5 if key == "30" else 4.25
    require(abs(item["left"] - left) < .01 and abs(item["right"] - right) < .01, f"{key} bounds")
    expected = {"Ramp Finish"} if key == "30" else {
        "Room Exterior", "Office Ceiling", "Floor", "Room Walls" if key == "10" else "Room Walls Copy"}
    if key == "20" or (key == "10" and stage < 2):
        expected.add("Stair Finish")
    slots = item["slots"]
    require(set(slots) == expected, f"{key} wrong surfaces, expected {sorted(expected)}, got {sorted(slots)}")
    loops = 0
    for name, slot in slots.items():
        counts = slot["directions"]
        require(len(counts) == 3 and all(type(n) is int and n >= 0 for n in counts)
                and sum(counts), f"{name} missing triangles")
        loops += 3 * sum(counts)
        directions = {"Office Ceiling": [0, 2, 0], "Floor": [2, 0, 0],
                      "Room Walls": [0, 0, 8], "Room Walls Copy": [0, 0, 8]}
        require(counts == directions.get(name, counts), f"{name} face assignment")
        if name == "Office Ceiling":
            require(len(slot["corners"]) == 4 and all(abs(z - 3.5) < .001 and abs(x - u) < .001
                    and abs(y + v) < .001 for x, y, z, u, v in slot["corners"]), "ceiling UV orientation")
        check_maps(manifest, name, slot["maps"], stage)
    check_uv(item["uv"], item["wire"], loops)


def check_stage(report, stage, manifest):
    counts = report["counts"]
    require(counts.get("sync") == counts.get("sync_end") == 1
            and counts.get("delete", 0) == int(stage == 2)
            and counts.get("mesh", 0) >= 3 and counts.get("material", 0) >= 7
            and counts.get("texture", 0) >= 3, "incomplete sync or unexpected delete")
    objects = report["objects"]
    require(("12" in objects) == (stage < 2), "wrong staircase phase")
    if stage < 2:
        require(objects["12"]["name"] == "Staircase" and objects["12"]["parent"] == 10
                and objects["12"]["uid"] in report["family"], "wrong staircase owner")
    native = report["instances"]
    require(len(set(native)) == len(native), "duplicate instance")
    if stage == 2:
        require(set(report["family"]).isdisjoint(native), "stale helper")
    owners = [v["uid"] for v in objects.values()]
    require(len(set(owners)) == len(owners) and set(owners) <= set(native), "missing or duplicate owner")
    require((set(native) - set(owners)) <= (set(report["family"]) if stage < 2 else set()),
            "unowned helper")
    check_inventory(objects, stage)
    meshes = report["meshes"]
    require(set(meshes) == {"10", "20", "30"} and len({m["binding"] for m in meshes.values()}) == 3,
            "missing or shared mesh binding")
    materials = {}
    for source in manifest["objects"].values():
        key = str(source["id"])
        require(objects[key]["name"] == source["name"], f"{key} wrong object")
        check_mesh(meshes[key], key, stage, manifest)
        for name, slot in meshes[key]["slots"].items():
            require(materials.setdefault(name, slot["key"]) == slot["key"], f"{name} lost sharing")
    check_wall_keys(meshes["10"]["slots"]["Room Walls"]["maps"],
                    meshes["20"]["slots"]["Room Walls Copy"]["maps"])
    require(len(set(materials.values())) == len(materials), "material ownership collision")


def check_history(reports):
    first, live, final = reports
    require(first["mirror"] and first["mirror"] == live["mirror"] == final["mirror"], "mirror changed")
    for field in ("session", "peer"):
        require(first["binding"][field] and live["binding"][field]
                and first["binding"][field] != live["binding"][field], "missing reconnect")
    require(live["binding"] == final["binding"], "reconnected during delete")
    require(first["objects"] == live["objects"] and
            {k: v for k, v in live["objects"].items() if k != "12"} == final["objects"],
            "object replaced or unrelated deletion")
    family = set(final["family"])
    require(set(first["family"]) <= set(live["family"]) <= family
            and family.isdisjoint(final["instances"]), "stair helper survived")
    for key, item in live["meshes"].items():
        before = first["meshes"][key]
        after = final["meshes"][key]
        require(before["uv"] == item["uv"], "UVs changed on reconnect")
        for name, slot in item["slots"].items():
            old = before["slots"][name]
            require(old["key"] == slot["key"] and old["directions"] == slot["directions"]
                    and old["index"] == slot["index"] and old["corners"] == slot["corners"], "material changed on reconnect")
            if key != "10" or name != "Stair Finish":
                require(after["slots"][name] == slot, "surviving surface changed")
        if key != "10":
            require(item == after, "unrelated mesh changed")


def check_reopen(final, offline, pid, senders):
    require(type(pid) is int and pid > 0 and pid != final["pid"] and pid not in senders
            and offline["pid"] == pid and offline["run"] == final["request"]["run"],
            "wrong offline process or trial")
    expected = {key: dict(name=obj["name"], parent=obj["parent"]) for key, obj in final["objects"].items()}
    check_inventory(offline["objects"], 2)
    require(offline["objects"] == expected and offline["mirror"] == final["mirror"]
            and offline["version"] == final["version"], "changed offline identity")
    durable = final["durable"]
    require(durable == offline["durable"] and durable["owners"].keys() == expected.keys()
            and durable["geometry"].keys() == final["meshes"].keys()
            and all(durable["geometry"].values()), "changed ownership or geometry")
    # Live wire arrays were checked against native UVs in check_stage. Offline has no wire.
    require(offline["meshes"].keys() == final["meshes"].keys(), "missing offline mesh")
    for key, mesh in final["meshes"].items():
        require(offline["meshes"][key] == dict(mesh, wire=None), f"{key} changed offline mesh or maps")
