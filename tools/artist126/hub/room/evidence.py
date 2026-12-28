# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate one isolated Unity receiver's missing, reconnected and deleted snapshots."""

import base64
import re


def require(ok, why):
    if not ok:
        raise ValueError(why)


def native_ids(values):
    # Old captures use Int32. EntityId.ToULong supplies the entire unsigned range.
    ids = list(values)
    require(all(type(i) is int and -(1 << 31) <= i < (1 << 64) and i != 0 for i in ids),
            "invalid native object ID")
    require(len(set(ids)) == len(ids), "duplicate native object ID")
    return set(ids)


def rgba(image):
    # Unity reads rows from the bottom. Keep alpha and all corner samples.
    data = bytes(channel for row in reversed(image["pixels_rgb"])
                 for rgb in row for channel in [*rgb, 255])
    return base64.b64encode(data).decode("ascii")


def geometry(item, stage, manifest):
    key = item["id"]
    require(item["visible"] is True and item["vertices"] >= 3 and
            item["uv"] == item["vertices"], f"{key}: absent mesh, UVs or renderer")
    require(re.fullmatch("[0-9a-f]{32}", item["guid"]) and item["owner"] == item["guid"],
            f"{key}: unowned mesh")
    left, right = (-.5, .5) if key == 30 else (-4.25, 4.25 if key == 10 and stage == 2 else 5.75)
    require(abs(item["minX"] - left) < .01 and abs(item["maxX"] - right) < .01,
            f"{key}: unexpected mesh extent")
    slots = item["slots"]
    expected = {"Ramp Finish"} if key == 30 else {
        "Office Ceiling", "Room Walls" if key == 10 else "Room Walls Copy",
        "Floor", "Room Exterior", "Stair Finish"}
    if key == 10 and stage == 2:
        expected.remove("Stair Finish")
    require(len(slots) == len(expected) and {s["name"] for s in slots} == expected,
            f"{key}: missing, duplicate or unexpected surface")
    for i, slot in enumerate(slots):
        name = slot["name"]
        counts = tuple(slot[k] for k in ("up", "down", "sides"))
        require(slot["index"] == i and all(type(n) is int and n >= 0 for n in counts)
                and sum(counts) > 0, f"{key}: invalid submesh {i}")
        if name == "Office Ceiling":
            require(counts == (0, 2, 0), f"{key}: ceiling winding")
        elif name.startswith("Room Walls"):
            require(counts == (0, 0, 8), f"{key}: wall assignments")
        elif name == "Floor":
            require(counts == (2, 0, 0), f"{key}: floor winding")
        else:
            continue
        if name == "Floor" or (name == "Office Ceiling" and stage == 0):
            require(slot["pixels"] == "" and slot["width"] == slot["height"] == 0,
                    f"{key}: unexpected map on {name}")
            continue
        role = "ceiling" if name == "Office Ceiling" else "wall"
        image = manifest["images"][f"Assets/room/{role}/albedo.png"]
        require(slot["pixels"] == rgba(image) and slot["width"] == image["width"] and
                slot["height"] == image["height"], f"{key}: wrong {role} pixels")


def layout(item):
    return item["vertices"], [(s["name"], s["index"], s["up"], s["down"], s["sides"])
                              for s in item["slots"]]


def visible(actual, flat):
    require(len(actual) == len(flat) == 128 * 128 * 3, "missing RGB samples")
    changed = sum(max(abs(a - b) for a, b in zip(actual[i:i+3], flat[i:i+3])) >= 8
                  for i in range(0, len(actual), 3))
    require(changed >= 1024 and len(set(actual[::3])) >= 3, "flat or indistinguishable frame")
    return changed


def check(manifest, receipt, reports, frames):
    require(len(reports) == 3 and len(frames) == 2 and manifest["version"] == 1, "incomplete run")
    first, live, final = reports
    require(first["session"] and live["session"] and first["session"] != live["session"]
            and live["session"] == final["session"], "wrong connection sequence")
    require(receipt["pid"] > 0 and first["scene"] and first["peer"] and receipt["run"],
            "missing receiver identity")
    require(len(receipt["connections"]) == 2 and
            receipt["connections"][0]["sender"] != receipt["connections"][1]["sender"],
            "wrong sender count")
    observed = []
    for stage, report in enumerate(reports):
        request = receipt["connections"][min(stage, 1)]
        require(request["run"] == receipt["run"] and request["sender"] > 0 and
                request["sender"] != receipt["pid"] and 0 < request["port"] <= 65535 and
                report["request"] == request and report["stage"] == stage and
                report["epoch"] == min(stage + 1, 2) and report["pid"] == receipt["pid"] and
                report["scene"] == first["scene"] and report["peer"] == first["peer"],
                f"{stage}: stale receiver or sender")
        require(report["sync"] == 1 and report["deletes"] == int(stage == 2), "unexpected sync or delete")
        require(all(type(report[k]) is int and report[k] > 0
                    for k in ("meshes", "textures", "materials")), f"{stage}: missing transfer counts")
        for role in ("ceiling", "wall"):
            require(report[role] == rgba(manifest["images"][f"Assets/room/{role}/albedo.png"]),
                    f"{stage}: wrong reference pixels")
        items = {x["id"]: x for x in report["items"]}
        require(len(items) == len(report["items"]) and (12 in items) == (stage < 2),
                f"{stage}: duplicate or stale links")
        scene = native_ids(report["instances"])
        native_ids(report["stairFamily"])
        linked = native_ids(x["instance"] for x in items.values())
        require(linked <= scene,
                f"{stage}: missing or duplicate scene instance")
        if stage < 2:
            require(items[12]["instance"] in report["stairFamily"], "missing stair ownership")
        for key in (10, 20, 30):
            geometry(items[key], stage, manifest)
        require(len({items[k]["guid"] for k in (10, 20, 30)}) == 3, "mesh ownership collision")
        observed.append(items)

    before, restored, after = observed
    require(before.keys() == restored.keys() and restored.keys() - {12} == after.keys(),
            "unrelated objects changed")
    for key in (10, 20, 30):
        require(before[key]["guid"] == restored[key]["guid"] == after[key]["guid"], "mesh GUID changed")
        require(layout(before[key]) == layout(restored[key]), "geometry or slot moved on reconnect")
        if key != 10:
            require(restored[key] == after[key], "unrelated mesh changed")
    require(all(restored[k]["instance"] == after[k]["instance"] for k in after), "object replaced")
    surviving_slots = [slot for slot in restored[10]["slots"] if slot["name"] != "Stair Finish"]
    require(after[10]["slots"] == surviving_slots, "surviving slot changed after deletion")
    # The probe retains the union of every stair descendant seen across connections.
    family = set(final["stairFamily"])
    require(set(first["stairFamily"]) <= set(live["stairFamily"]) == family and
            family.isdisjoint(final["instances"]), "staircase helper survived or lost tracking")
    require(all(live[k] == final[k] for k in ("textures", "materials"))
            and 0 <= final["meshes"] - live["meshes"] <= 1, "broad final resend")
    changed = [visible(*pair) for pair in frames]
    require(frames[0][0] == frames[1][0], "ceiling image changed after deleting stairs")
    return changed


def persistence(receipt, final, pid, saved, reopened):
    """Compare the pre-save scene with a fresh disk load, ignoring only transient IDs."""
    require(type(pid) is int and pid > 0 and pid != receipt["pid"] and
            all(pid != c["sender"] for c in receipt["connections"]), "wrong offline process")
    require(re.fullmatch("[0-9a-f]{32}", saved["sceneGuid"]) and
            saved["sceneGuid"] == reopened["sceneGuid"], "wrong scene asset")
    expected = sorted(final["items"], key=lambda item: item["id"])
    require(12 not in {item["id"] for item in expected} and saved["items"] == expected,
            "saved links differ from final capture")
    require(len(saved["hierarchy"]) == len(final["instances"]), "incomplete scene inventory")
    for offline, snapshot in enumerate((saved, reopened)):
        require(snapshot["offline"] is bool(offline) and snapshot["run"] == receipt["run"] and
                snapshot["path"] == "Assets/Room126.unity" and
                snapshot["pid"] == (pid if offline else receipt["pid"]), "wrong persistence capture")
        instances = native_ids(i["instance"] for i in snapshot["items"])
        require(len(instances) == len(expected) and 0 not in instances, "invalid link instances")
        require(len(snapshot["geometry"]) == len(snapshot["scopes"]) == len(expected),
                "incomplete owner inventory")
        for item, scope, data in zip(expected, snapshot["scopes"], snapshot["geometry"]):
            require(scope.startswith(str(item["id"]) + ":"), "missing owner scope")
            if item["id"] in (10, 20, 30):
                faces = sum(slot["up"] + slot["down"] + slot["sides"] for slot in item["slots"])
                size = 20 * item["vertices"] + 4 * len(item["slots"]) + 12 * faces
                require(len(base64.b64decode(data, validate=True)) == size,
                        "missing vertex, UV or index data")
    for key in ("hierarchy", "scopes", "geometry"):
        require(saved[key] == reopened[key], f"offline {key} changed")
    for before, after in zip(expected, reopened["items"], strict=True):
        require(before == dict(after, instance=before["instance"]),
                f"offline link {before['id']} mesh, owner, slots or pixels changed")
