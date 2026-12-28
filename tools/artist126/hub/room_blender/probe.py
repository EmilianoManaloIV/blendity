# SPDX-License-Identifier: GPL-2.0-or-later
"""Run only via run.py inside a factory-startup background Blender process."""

import json
import os
from pathlib import Path
import sys
import time

import bpy

HERE = Path(__file__).resolve().parent
TRIAL_ARGS = sys.argv[sys.argv.index("--") + 1:]
ROOT = Path(TRIAL_ARGS[0])
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE), str(ROOT / "bridge")]
from blendity_livelink import LINK, apply, discovery, mesh_assets
from checks import active_slots, png_byte, check_stage, check_history, require


def read(name):
    return json.loads((ROOT / name).read_text(encoding="utf-8"))


def publish(name, text):
    path = ROOT / name
    temp = path.with_suffix(".tmp")
    temp.write_text(text, encoding="utf-8")
    temp.rename(path)


def source(socket):
    link, = socket.links
    require(link.is_valid and not link.is_muted and not link.from_node.mute, "inactive material link")
    return link.from_node


def sample(node, color, receiver, images):
    image = node.image
    require(node.type == "TEX_IMAGE" and image and image.packed_file
            and (receiver is None or receiver.textures.get(image["blendity_texture"]) == image), "untransferred texture")
    if images is not None:
        require(images.setdefault(image["blendity_texture"], image) == image, "split packed image")
    require(image.colorspace_settings.name == ("sRGB" if color else "Non-Color"), "wrong color space")
    require(not image.is_float, "fixture requires byte-backed PNG")
    width, height = image.size
    values = image.pixels[:]
    require(len(values) == 4 * width * height and all(a == 1 for a in values[3::4]), "bad alpha")
    rgb = [[png_byte(v) for v in values[i:i+3]] for i in range(0, len(values), 4)]
    return dict(texture=image["blendity_texture"], size=[width, height], pixels=[rgb[i:i+width] for i in range(0, len(rgb), width)])


def maps(mat, receiver, images):
    nodes = mat.node_tree.nodes
    out, = [n for n in nodes if n.type == "OUTPUT_MATERIAL" and n.is_active_output]
    shader = source(out.inputs["Surface"])
    require(shader.type == "BSDF_PRINCIPLED", "unexpected surface")
    found = {}
    for role, socket in (("Base_Map", "Base Color"), ("Roughness_Map", "Roughness"), ("Normal_Map", "Normal")):
        if not shader.inputs[socket].is_linked:
            continue
        node = source(shader.inputs[socket])
        if role == "Base_Map":
            require(node.type == "MIX" and node.blend_type == "MULTIPLY", "wrong tint graph")
            node = source(apply._socket(node, "A", "RGBA"))
        elif role == "Normal_Map":
            require(node.type == "NORMAL_MAP", "wrong normal graph")
            node = source(node.inputs["Color"])
        found[role] = sample(node, role == "Base_Map", receiver, images)
        if receiver is None:
            continue
        requested = receiver.material_msgs[mat["blendity_key"]]["maps"][role.replace("_", " ")]
        require(found[role]["texture"] == requested["texture"] > 0, "wrong packed texture key")
    require(len(found) == sum(n.type == "TEX_IMAGE" for n in nodes), "unbound map")
    return found


def observe_mesh(receiver, oid, wire, images=None):
    obj = receiver.objects[oid]
    mesh = obj.data
    require(mesh_assets.owned_data(obj) and mesh.users == 1 and obj.visible_get()
            and not obj.hide_render and mesh.uv_layers.active.name == "UVMap", f"{oid} ownership or visibility")
    slots = {}
    for face in mesh.polygons:
        index = face.material_index
        slot = obj.material_slots[index]
        mat = slot.material
        key = mat["blendity_key"]
        require(slot.link == "DATA" and receiver.materials.get(key) == mat,
                f"{oid} slot {index} unowned material {mat.name} key {key}")
        if wire is not None:
            require(receiver.slots[oid][index] == key and key in receiver.material_msgs, "unowned material")
        if wire is not None and mat.name == "Office Ceiling":
            ref = receiver.material_msgs[key]["maps"]["Base Map"]
            require(ref["texture"] > 0, "missing ceiling map request")
        if mat.name not in slots:
            slots[mat.name] = dict(key=key, index=index, maps=maps(mat, receiver if wire is not None else None, images),
                                   directions=[0, 0, 0], corners=[])
        entry = slots[mat.name]
        require(entry["index"] == index and face.loop_total == 3 and face.area > 0, "invalid triangle")
        for loop in face.loop_indices:
            xyz = mesh.vertices[mesh.loops[loop].vertex_index].co
            uv = mesh.uv_layers["UVMap"].uv[loop].vector
            entry["corners"].append(tuple(round(v, 5) for v in (*xyz, *uv)))
        z = face.normal.z
        entry["directions"][0 if z > .999 else 1 if z < -.999 else 2] += 1
    for entry in slots.values():
        entry["corners"] = sorted(set(entry["corners"]))
    xs = [v.co.x for v in mesh.vertices]
    binding = "blendity_mesh_binding_126"
    return dict(binding=mesh[binding], owner=obj[binding], left=min(xs), right=max(xs), slots=slots,
                uv={layer.name: [list(item.vector) for item in layer.uv] for layer in mesh.uv_layers},
                wire=wire[oid] if wire is not None else None)


def durable(receiver):
    return dict(pair=receiver.collection.get("blendity_pair126", ""),
                owners={str(k): [o.type, o["blendity_kind"], o.get("blendity_owner126", "")]
                        for k, o in receiver.objects.items()},
                geometry={str(k): apply._geometry_stamp(receiver.objects[k].data) for k in (10, 20, 30)})


def reopen():
    # No discovery, connect, tick or sender data. Exercise native adoption from disk.
    path = ROOT / "room.blend"
    require(bpy.app.background and not bpy.data.filepath and ROOT.is_absolute(), "expected fresh Blender")
    require(not any((ROOT / name).exists() for name in ("source", "sender")), "sources still attached")
    result = bpy.ops.wm.open_mainfile(filepath=str(path), load_ui=False, use_scripts=False)
    require(result == {"FINISHED"} and Path(bpy.data.filepath).samefile(path), "wrong project")
    bpy.context.view_layer.update()
    scene = bpy.context.scene
    collection, = [c for c in scene.collection.children if c.get("blendity_mirror")]
    receiver = apply.Applier(scene, collection.get("blendity_pair126", ""))
    require(receiver.collection == collection and len(receiver.objects) == len(bpy.data.objects),
            "lost mirror, duplicate owner or unexpected helper")
    objects = {}
    for oid, obj in receiver.objects.items():
        require(tuple(obj.users_collection) == (collection,), "detached owner")
        objects[str(oid)] = dict(name=obj.name, parent=int(obj.parent["blendity_id"]) if obj.parent else 0)
    images = {}
    report = dict(run=(ROOT / "run").read_text(), pid=os.getpid(), version=bpy.app.version_string,
                  mirror=collection["blendity_mirror"], objects=objects, durable=durable(receiver),
                  meshes={str(i): observe_mesh(receiver, i, None, images) for i in (10, 20, 30)})
    publish("offline.json", json.dumps(report, allow_nan=False))


def capture(stage, request, wire, family):
    bpy.context.view_layer.update()
    receiver = LINK.applier
    objects = {}
    for obj in bpy.data.objects:
        if "blendity_id" not in obj:
            require(obj.session_uid in family and stage < 2, f"unexpected helper {obj.name}")
            continue
        oid = int(obj["blendity_id"])
        require(str(oid) not in objects and receiver.objects[oid] == obj
                and tuple(obj.users_collection) == (receiver.collection,), "duplicate or detached owner")
        objects[str(oid)] = dict(name=obj.name, uid=obj.session_uid,
                                 parent=int(obj.parent["blendity_id"]) if obj.parent else 0)
    require(set(map(int, objects)) == receiver.objects.keys(), "stale receiver table")
    return dict(stage=stage, request=request, pid=os.getpid(), version=bpy.app.version_string,
                mirror=receiver.collection["blendity_mirror"], binding=LINK.session.binding.copy(),
                counts=receiver.counts.copy(), objects=objects, family=sorted(family),
                instances=[o.session_uid for o in bpy.data.objects],
                meshes={str(i): observe_mesh(receiver, i, wire) for i in (10, 20, 30)})


def follow(stage, request, manifest, wire, family, reports):
    deadline = time.monotonic() + 115
    previous = -1
    last_slots = None
    reason = "no complete sync"
    while time.monotonic() < deadline and not (ROOT / "abort").exists():
        LINK.tick()
        time.sleep(.01)
        if LINK.pending:
            continue
        require(LINK.sock is not None, f"{LINK.status}, phase {stage} last observation {reason}")
        receiver = LINK.applier
        if not receiver:
            continue
        stair = receiver.objects.get(12)
        if stair:
            family.update(o.session_uid for o in [stair, *stair.children_recursive])
        if previous != LINK.messages:
            previous = LINK.messages
            quiet = time.monotonic()
            continue
        if time.monotonic() - quiet < .15 or LINK.stream.pending_bytes() or LINK.session.jobs:
            continue
        if receiver.seen is not None or not LINK.session.binding:
            continue
        if stage < 2 and receiver.counts.get("delete"):
            raise RuntimeError("missed pre-delete capture")
        if stage == 2 and not receiver.counts.get("delete"):
            continue
        diagnostic = {str(i): active_slots(receiver, i) for i in (10, 20, 30)}
        if diagnostic != last_slots:
            print(stage, "active slots", json.dumps(diagnostic), flush=True)
            last_slots = diagnostic
        try:
            report = capture(stage, request, wire, family)
            check_stage(report, stage, manifest)
        except (ValueError, KeyError, AttributeError, IndexError) as error:
            # Texture messages and the rebuilt mesh can trail sync_end/delete.
            if reason != repr(error):
                reason = repr(error)
                print(stage, reason, flush=True)
            continue
        reports.append(report)
        if stage == 2:
            check_history(reports)
            if TRIAL_ARGS[1:] == ["--persist"]:
                report["durable"] = durable(receiver)
        publish(f"{stage}.json", json.dumps(report, allow_nan=False))
        return
    raise RuntimeError(f"phase {stage}: {reason}")


def run():
    require(bpy.app.background and not bpy.data.filepath and ROOT.is_absolute(), "expected fresh background trial")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    manifest = read("source/room.json")
    token = (ROOT / "run").read_text()
    reports, family, wire = [], set(), {}
    original = apply.Applier.on_mesh

    def observe(self, msg, att):
        # Forward unchanged. Keep a reference from the actual GLB even on replay.
        original(self, msg, att)
        md = apply.MeshData(att, msg["verts"])
        layers = {"UVMap": md.uv} if md.has_uv else {}
        if md.uv2 is not None:
            layers[mesh_assets.UV2_NAME] = md.uv2
        wire[int(msg["id"])] = {k: [[float(u), 1 - float(v)] for u, v in pairs]
                                 for k, pairs in layers.items()}

    apply.Applier.on_mesh = observe
    try:
        publish("ready", token)
        for epoch in range(2):
            name = f"connect{epoch}.json"
            deadline = time.monotonic() + 300
            while not (ROOT / name).exists():
                require(time.monotonic() < deadline and not (ROOT / "abort").exists(), "no sender")
                time.sleep(.02)
            request = read(name)
            info = discovery.read()
            require(request["run"] == token and request["sender"] == info["pid"]
                    and request["port"] == info["port"], "stale discovery")
            wire.clear()
            require(LINK.connect(request["port"]), LINK.status)
            follow(epoch, request, manifest, wire, family, reports)
            if epoch:
                follow(2, request, manifest, wire, family, reports)
            LINK.disconnect()
        if TRIAL_ARGS[1:] == ["--persist"]:
            path = ROOT / "room.blend"
            require(not path.exists(), "existing project")
            result = bpy.ops.wm.save_as_mainfile(filepath=str(path), check_existing=True)
            require(result == {"FINISHED"} and Path(bpy.data.filepath).samefile(path), "save failed")
    finally:
        apply.Applier.on_mesh = original
        LINK.disconnect()


if __name__ == "__main__":
    if TRIAL_ARGS[1:] == ["--reopen"]:
        reopen()
    else:
        run()
