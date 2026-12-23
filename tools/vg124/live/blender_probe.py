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


if __name__ == "__main__":
    replay()
