"""Run via Blender -b saved.blend --python-exit-code 1 -P reopen.py."""
import hashlib
import json
import os
from pathlib import Path

import bpy


def inspect(scene):
    meshes, lights, groups = [], [], []
    for obj in scene.objects:
        if obj.type == "LIGHT":
            lights.append(f"{obj.name}:{obj.data.type}:{obj.data.energy:.4f}")
        if "blendity_id" not in obj:
            continue
        owner = str(obj["blendity_id"])
        metadata = json.loads(obj["blendity_vg1"]) if "blendity_vg1" in obj else {"version": 1, "groups": []}
        if metadata["version"] != 1:
            raise ValueError("unexpected VG1 version")
        for group in metadata["groups"]:
            if not group["members"]:
                raise ValueError("empty owner membership")
            if any(str(m["owner"]) != owner for m in group["members"]):
                raise ValueError("foreign group member")
            payload = json.dumps(group, sort_keys=True, separators=(",", ":")).encode()
            groups.append(f"{group['group']}:{owner}:{hashlib.sha256(payload).hexdigest()}")
        if obj.type != "MESH":
            continue
        levels = sorted((c for c in obj.children if "blendity_lod_level" in c),
                        key=lambda c: c["blendity_lod_level"])
        materials = [slot.material.name for slot in obj.material_slots]
        images = []
        for slot in obj.material_slots:
            tree = slot.material.node_tree
            if tree:
                for node in tree.nodes:
                    if node.type == "TEX_IMAGE":
                        image = node.image
                        if not image or not image.size[0]:
                            raise ValueError("missing material image")
                        images.append(image.name)
        meshes.append(dict(id=owner, geometry=f"{obj.data.name}:{len(obj.data.polygons)}",
                           lods=[len(c.data.vertices) for c in [obj] + levels],
                           materials=materials, lighting=json.dumps([scene.render.engine, sorted(images)])))
    return dict(meshes=meshes, lights=lights, groups=sorted(groups))


def main():
    env = os.environ
    if not Path(bpy.data.filepath).samefile(env["BLENDITY_FIXTURE"]):
        raise ValueError("wrong open file")
    scene = bpy.context.scene
    data = inspect(scene)
    if not scene.camera or not data["meshes"]:
        raise ValueError("missing preview camera or linked mesh")
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.render.filepath = env["BLENDITY_FRAME"]
    if "FINISHED" not in bpy.ops.render.render(write_still=True):
        raise RuntimeError("render cancelled")
    data.update(target="blender", nonce=env["BLENDITY_NONCE"], metadata=True, preview=True)
    Path(env["BLENDITY_OBSERVATION"]).write_text(json.dumps(data), encoding="utf8")


if __name__ == "__main__":
    main()
