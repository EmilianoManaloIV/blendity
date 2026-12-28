"""Hub-only Blender receiver regression. See NATIVE.md for invocation."""
import json
from pathlib import Path
import struct
import sys

import bpy

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here.parents[2] / "bridges/blender")]
from blendity_livelink.apply import Applier
import accept
import native
import probe_blender


def panel(skinned=False):
    """Wire-space GLB, two primitives with a mirrored seam and distinct charts."""
    binary = bytearray()
    views, attrs, primitives = [], [], []

    def add(values, kind, count=3, joints=False):
        code = "H" if joints else "I" if kind == "SCALAR" else "f"
        blob = struct.pack("<" + code*len(values), *values)
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(blob)))
        binary.extend(blob)
        attrs.append(dict(bufferView=len(views)-1, type=kind, count=count,
                          componentType={"H": 5123, "I": 5125, "f": 5126}[code]))
        return len(attrs)-1

    for slot, (ids, uv, chart) in enumerate([
            ([0, 1, 2], [0, 1, 1, 1, 1, 0], [.125, .875, .375, .875, .375, .625]),
            ([0, 2, 3], [1, 1, 0, 0, 1, 0], [.625, .375, .875, .125, .625, .125])]):
        points = [(0, 0, 0), (-1, 0, 0), (-1, 1, 0), (0, 1, 0)]
        at = dict(POSITION=add([v for i in ids for v in points[i]], "VEC3"),
                  NORMAL=add([0, 0, 1]*3, "VEC3"), _VERT=add(ids, "SCALAR"),
                  TEXCOORD_0=add(uv, "VEC2"), TEXCOORD_1=add(chart, "VEC2"))
        if skinned:
            at["POSITION"] = add([0, 0, 0, -1, 0, 0, 0, 1, 0], "VEC3")
            at["JOINTS_0"] = add([0, 1, 0, 0]*3, "VEC4", joints=True)
            at["WEIGHTS_0"] = add([1, 0, 0, 0, .75, .25, 0, 0, 0, 1, 0, 0], "VEC4")
        primitives.append(dict(attributes=at, indices=add([0, 2, 1], "SCALAR"), extras=dict(slot=slot)))
        if skinned:
            break
    if skinned:
        bind = add([int(i % 5 == 0) for i in range(16)]*2, "MAT4", 2)
    doc = dict(asset=dict(version="2.0"), buffers=[dict(byteLength=len(binary))],
               meshes=[dict(primitives=primitives)], accessors=attrs, bufferViews=views)
    if skinned:
        doc["skins"] = [dict(inverseBindMatrices=bind, joints=[0, 1])]
        doc["nodes"] = [dict(name="root"), dict(name="tip")]
    body = json.dumps(doc).encode()
    body += b" " * (-len(body) % 4)
    return (struct.pack("<4s4I", b"glTF", 2, 28+len(body)+len(binary), len(body), 0x4E4F534A)
            + body + struct.pack("<II", len(binary), 0x004E4942) + binary)


def observe(folder, stage):
    path = folder / (stage + ".json")
    print("raw slots", {key: [p.material_index for p in bpy.data.objects[key].data.polygons]
                        for key in ("a", "b")}, flush=True)
    probe_blender.run(path)
    state = native.normalize(native.read(path))
    expected = accept.fixture()[stage]
    errors = []
    for key in ("panel", "a", "b", "skin"):
        errors.extend(accept.compare(expected[key], state[key], key))
    for key in ("roughness", "metallic", "opacity"):
        errors.extend(accept.compare(expected["paint"][key], state["paint"].get(key), "paint." + key))
    print(stage, "sharedMesh", state["sharedMesh"], "paint", state["paint"], "errors", errors, flush=True)
    return errors


def main(mode, folder):
    project = folder / "receiver.blend"
    if mode == "read":
        bpy.ops.wm.open_mainfile(filepath=str(project))
        errors = observe(folder, "reopened")
        if errors:
            raise AssertionError(errors)
        return
    if mode != "write" or (folder.exists() and any(folder.iterdir())):
        raise ValueError("use write with a fresh folder or read with an existing file")
    folder.mkdir(parents=True, exist_ok=True)
    receiver = Applier(bpy.context.scene)
    for key, name in enumerate(("paint", "trim", "accent"), 1):
        pbr = dict(roughnessFactor=.4, metallicFactor=.8, baseColorFactor=[1, 1, 1, .6])
        receiver.apply(dict(t="material", key=key, name=name, gltf=dict(pbrMetallicRoughness=pbr, alphaMode="BLEND")))
    data = panel()
    (folder / "panel.glb").write_bytes(data)
    for oid, name, x in ((7, "a", 0), (8, "b", -3)):
        receiver.apply(dict(t="object", id=oid, name=name, kind="mesh", materials=[1, 2],
                            position=[x, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1]))
        receiver.apply(dict(t="mesh", id=oid, verts=4, topology=1), data)
    for oid, name in ((11, "root"), (12, "tip"), (13, "skin")):
        receiver.apply(dict(t="object", id=oid, kind="mesh" if oid == 13 else "empty", name=name,
                            position=[0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1]))
    receiver.apply(dict(t="mesh", id=13, verts=3, topology=1, skin=dict(joints=[11, 12])), panel(True))
    sibling = receiver.objects[8]
    local = bpy.data.materials.new("local")
    if bpy.app.version < (5, 0, 0):
        local.use_nodes = True
    local.node_tree.nodes.get("Principled BSDF").inputs["Roughness"].default_value = .75
    sibling.material_slots[1].link = "OBJECT"
    sibling.material_slots[1].material = local
    errors = observe(folder, "baseline")
    receiver.apply(dict(t="transform", id=12, position=[0, 0, 1], rotation=[0, 0, 0, 1], scale=[1, 1, 1]))
    q = 2**-.5
    receiver.apply(dict(t="object", id=7, name="a", kind="mesh", materials=[3, 2],
                        position=[-1, 2, 3], rotation=[0, 0, -q, q], scale=[2, 1, 1]))
    errors.extend(observe(folder, "edited"))
    bpy.ops.wm.save_as_mainfile(filepath=str(project))
    if errors:
        raise AssertionError(errors)


if __name__ == "__main__":
    action, output = sys.argv[sys.argv.index("--")+1:]
    main(action, Path(output).resolve())
