# SPDX-License-Identifier: GPL-2.0-or-later
"""Blender background probe for attachment-free 1050 streams, or live scene snapshots."""
import json
import sys
from pathlib import Path


def snapshot(objects):
    parts, meshes, groups, members = [], [], set(), []
    seen = set()
    for obj in objects:
        if "blendity_id" not in obj:
            continue
        owner = str(obj["blendity_id"])
        if owner in seen:
            raise ValueError(f"duplicate owner {owner}")
        seen.add(owner)
        collider = json.loads(obj.get("blendity_collider", "{}"))
        if collider.get("shape") == "mesh":
            meshes.append(owner)
        for part in collider.get("parts", []):
            trigger = part["trigger"] if collider.get("t") == "colliderSet" else False
            parts.append([owner, str(part["part"]), trigger])
        for group in json.loads(obj.get("blendity_vg1", "{}")).get("groups", []):
            groups.add(group["group"])
            for member in group["members"]:
                if member["owner"] != owner:
                    raise ValueError("member attached to wrong owner")
                if group["enabled"] and member["enabled"]:
                    key = member["id"] if member["shape"] == "box" else member["part"]
                    members.append([group["group"], owner, key])
    return dict(parts=sorted(parts), meshes=sorted(meshes), groups=sorted(groups),
                members=sorted(members))


def replay():
    import bpy
    bridge, stream, output = map(Path, sys.argv[sys.argv.index("--") + 1:])
    sys.path.insert(0, str(bridge))
    from blendity_livelink.apply import Applier
    receiver = Applier(bpy.context.scene)
    for line in stream.read_bytes().splitlines():
        receiver.apply(json.loads(line))
    state = snapshot(bpy.context.scene.objects)
    with output.open("x", encoding="utf8") as handle:
        json.dump(state, handle, indent=2)


def matrices(obj):
    return dict(local=[list(row) for row in obj.matrix_local],
                world=[list(row) for row in obj.matrix_world])


def metadata(scene):
    owners = {}
    for obj in scene.objects:
        if "blendity_id" not in obj:
            continue
        key = str(obj["blendity_id"])
        if key in owners:
            raise ValueError(f"duplicate owner {key}")
        owners[key] = dict(name=obj.name, **matrices(obj),
                           collider=json.loads(obj.get("blendity_collider", "null")),
                           vg1=json.loads(obj.get("blendity_vg1", "null")))
    return owners


def profiles(owners):
    links = {}
    for owner in owners.values():
        for group in (owner["vg1"] or {}).get("groups", []):
            gid = group["group"]
            if links.setdefault(gid, group["profiles"]) != group["profiles"]:
                raise ValueError("conflicting owner profile links")
    return [[gid, pid] for gid in sorted(links, key=int) for pid in links[gid]]


def toggles(owners):
    result = {}
    for key, oid in (("trigger", "20"), ("primitive", "21"), ("mesh", "22")):
        if oid not in owners:
            continue  # a missing object is not a disabled collider
        collider = owners[oid]["collider"]
        if collider is None:
            result[key] = False
        elif key == "trigger" and collider.get("t") == "colliderSet":
            result[key] = any(p["part"] == "1" and p["trigger"] is True
                              for p in collider["parts"])
        elif key != "trigger" and collider.get("shape") == ("box" if key == "primitive" else "mesh"):
            result[key] = True
    return result


def box_state(scene):
    obj, = [obj for obj in scene.objects if "probe_box_id" in obj]
    return dict(id=obj["probe_box_id"], name=obj.name, type=obj.type,
                dimensions=list(obj.dimensions), parent=obj.parent.name if obj.parent else None,
                managed=("blendity_id" in obj or "blendity_kind" in obj
                         or any(col.get("blendity_mirror") for col in obj.users_collection)),
                collections=[col.name for col in obj.users_collection], **matrices(obj))


def wall_data(owners, box):
    if box["managed"] or box["parent"] or box["type"] != "MESH":
        raise ValueError("manual box lost independence")
    result = dict(manualId=box["id"], manualCenterMm=1000 * box["local"][0][3])
    ac = owners.get("10", {}).get("collider") or {}
    if ac.get("t") != "colliderSet":
        return result
    parts = sorted(ac["parts"], key=lambda p: int(p["part"]))
    if any(p["trigger"] is not False or p["shape"] != "box" for p in parts):
        raise ValueError("non-solid wall part")
    result["parts"] = [p["part"] for p in parts]
    if parts and parts[0]["part"] == "1":
        # AC2 stores glTF coordinates. Restore source X for the cross-peer audit.
        result["firstXmm"] = -1000 * parts[0]["center"][0]
    return result


def exposure(scene, api, gid, bindings):
    view = scene.view_settings
    before = view.exposure
    check = api.inspect_group(scene, gid, bindings)
    with api.preview(scene, gid, bindings) as report:
        during = view.exposure
    return dict(group=gid, bindings=bindings, before=before, during=during,
                after=view.exposure, warnings=report.warnings, inspectWarnings=check.warnings,
                boundaries=len(check.boundaries), delta=report.exposure_ev)


def camera_presets(samples):
    """Map measured values only when the binding and restoration controls agree."""
    changed = "changed" in samples
    if set(samples) != ({"changed"} if changed else {"bound", "disabled", "missing"}):
        return None
    reference = samples["changed" if changed else "bound"]["before"]
    for key, row in samples.items():
        if not row["boundaries"] or row["before"] != reference or row["after"] != reference:
            return None
        if key == "bound":
            if row["delta"] <= 0 or row["during"] != reference + row["delta"]:
                return None
            continue
        reason = "Source profile changed" if changed else "Missing, disabled or ambiguous"
        if row["during"] != reference or row["delta"] != 0 or not any(
                warning.startswith("Profile 42 skipped. " + reason) for warning in row["warnings"]):
            return None
    if changed:
        readings = [samples["changed"]["during"]]
    else:
        bound = samples["bound"]
        readings = [bound["before"], bound["during"], samples["disabled"]["during"],
                    samples["missing"]["during"]]
    return ["local" if value == reference else "hall" for value in readings]


if __name__ == "__main__":
    replay()
