# SPDX-License-Identifier: GPL-2.0-or-later
"""Applies Live Link messages (docs/LIVELINK.md) to a Blender scene. The objects live in a collection "Blendity Live
Link" and carry their Blendity id as the custom property blendity_id; what Blendity didn't make is never touched.

Axes: Live Link sends glTF's (right-handed, Y up); Blender is Z up. As Blender's own glTF importer does, a point
(x, y, z) becomes (x, -z, y), a rotation (x, y, z, w) the quaternion (w, x, -z, y), a scale (x, y, z) (x, z, y).
A Blendity camera or light looks along its +Z (Unity's forward, kept by the mirror); Blender's look down -Z: FIX turns
one onto the other (its scale stays glTF's own: the turned frame's axes are glTF's), and the children of a camera or
light undo the turn through their parent inverse."""
import json
import importlib
import uuid
import math
import os

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

from . import ac123, vg124
from .glb import MeshData

def optional_module(name):
    try:
        return importlib.import_module("." + name, __package__)
    except ModuleNotFoundError as error:
        if error.name != __package__ + "." + name:
            raise
        return None


mesh_assets = optional_module("mesh_assets")
COLLECTION = "Blendity Live Link"
SKIN_MODIFIER = "Blendity Skin"  # (round 378: a skinned mesh's Armature modifier)
JOINT_GROUP = "joint_"  # (...its bones and vertex groups: joint_0, joint_1...)
_LINEAR = 1  # (a keyframe's interpolation, as foreach_set takes it: 'LINEAR')
SAMPLE_FLOATS = 10  # (a clip's sample: position 3, rotation 4, scale 3)
CONV = Matrix(((1.0, 0.0, 0.0, 0.0), (0.0, 0.0, -1.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0)))  # (glTF's axes to Blender's)
CONV_INV = CONV.inverted()
FIX = Matrix(((-1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 1.0, 0.0))).to_quaternion()
FIX_INV = FIX.to_matrix().to_4x4().inverted()


def to_location(p):
    return Vector((p[0], -p[2], p[1]))


def to_rotation(q):
    return Quaternion((q[3], q[0], -q[2], q[1]))


def to_scale(s):
    return Vector((s[0], s[2], s[1]))


def to_blender(points):
    """glTF-axes points (n, 3) as Blender's."""
    return points[:, [0, 2, 1]] * np.array([1.0, -1.0, 1.0], np.float32)


def _socket(node, name, kind=None):
    """An input by name (and type: ShaderNodeMix has one socket per type under the same name)."""
    for s in node.inputs:
        if s.name == name and (kind is None or s.type == kind):
            return s
    return None


def _output(node, kind):
    for s in node.outputs:
        if s.type == kind:
            return s
    return node.outputs[0]


def _compound_valid(parts):
    """An entire snapshot in wire coordinates. Keep uint64 IDs as decimal strings."""
    def scalar(x):
        return type(x) in (int, float) and -1e6 <= x <= 1e6

    def vector(v, n):
        return isinstance(v, list) and len(v) == n and all(scalar(x) for x in v)

    if not isinstance(parts, list) or not parts or len(parts) > 65535:
        return False
    seen = set()
    for part in parts:
        if not isinstance(part, dict):
            return False
        key = part.get("part")
        if (not isinstance(key, str) or not 1 <= len(key) <= 20 or key[0] == "0" or not key.isascii()
                or not key.isdecimal() or int(key) >= 1 << 64 or key in seen):
            return False
        seen.add(key)
        q, size = part.get("rotation"), part.get("size")
        r, h = part.get("radius"), part.get("height")
        if (not vector(part.get("center"), 3) or not vector(size, 3) or not vector(q, 4)
                or abs(sum(c * c for c in q) - 1) > 0.0002 or not scalar(r) or not scalar(h) or min(r, h) < 0):
            return False
        shape = part.get("shape")
        if shape == "box":
            if min(size) < 0.002:
                return False
        elif shape not in ("sphere", "capsule") or r < 0.001 or (shape == "capsule" and h <= 2 * r):
            return False
    return True


def _owned(obj, collection):
    return (obj is not None and not obj.library and collection.users == 1
            and collection.objects.get(obj.name) == obj
            and (obj.users == 1 or len(obj.users_collection) == 1))


def _collider_preview(child, collection):
    # Actual linked objects can themselves carry collider JSON, including on reconnect.
    return (child.type == "EMPTY" and child.get("blendity_collider") == True
            and "blendity_id" not in child and _owned(child, collection)
            and child.empty_display_type in ("CUBE", "SPHERE") and child.hide_render)


def _replace_materials(mesh, materials):
    # Clearing slots resets even indices assigned before the first material existed.
    indices = np.empty(len(mesh.polygons), dtype=np.int32)
    mesh.polygons.foreach_get("material_index", indices)
    mesh.materials.clear()
    for material in materials:
        mesh.materials.append(material)
    mesh.polygons.foreach_set("material_index", indices)


class Applier:
    def __init__(self, scene):
        self.scene = scene
        self.binding = {}
        self.photometry = optional_module("photometry")
        self.status125 = ""
        self.textures = {}  # (round 377: texture key -> image, from its PNG bytes)
        self.shape_weights = {}  # (round 378: a keyed mesh's last weights)
        self.pending_skins = {}  # (review 378: id -> (mesh data, joints) of a skin waiting for Object Mode)
        self.material_msgs = {}  # (round 377: each material key's last message)
        self.fog, self.effects = {}, []  # (round 376: the look the compositor draws)
        self.objects = {}     # id -> bpy object
        self.parents = {}     # id -> its parent's id (0: a root)
        self.children = {}    # id -> the ids naming it as their parent
        self.active = {}      # id -> its own active flag (an inactive parent hides its children, as in Blendity)
        self.materials = {}   # key -> bpy material
        self.slots = {}       # id -> material keys, slot by slot
        self.lights = {}      # id -> its last light message (the area's power follows the object's scale)
        self.seen = None      # ids met during a sync (None: not in one)
        self.playing = False
        self.collider_events = {}
        self.volumes = vg124.Receiver(self._get)
        self.counts = {}
        self.collection = self._collection()
        self._adopt_existing()

    # -------------------------------------------------------------- bookkeeping

    def _collection(self):
        children = self.scene.collection.children
        for col in children:
            # A linked copy shares the collection. Never write through it.
            if col.library or col.users != 1:
                continue
            if col.get("blendity_mirror") or (col.name == COLLECTION and any(
                    "blendity_id" in obj and "blendity_kind" in obj for obj in col.objects)):
                return col
        col = bpy.data.collections.new(COLLECTION)
        col["blendity_mirror"] = uuid.uuid4().hex
        children.link(col)
        return col

    def _adopt_existing(self):
        """Only direct members, excluding objects also linked outside the mirror."""
        for obj in self.collection.objects:
            if (not _owned(obj, self.collection) or "blendity_id" not in obj
                    or "blendity_kind" not in obj):
                continue
            self.objects.setdefault(int(obj["blendity_id"]), obj)
            for slot in obj.material_slots:
                mat = slot.material
                if mat and not mat.library and "blendity_key" in mat:
                    self.materials[int(mat["blendity_key"])] = mat

    def _get(self, oid):
        """The object for an id, or None - also when the user deleted it in Blender (or undo removed it): then it is
        forgotten, and the next message about it makes it again."""
        obj = self.objects.get(oid)
        if obj is None:
            return None
        try:
            if _owned(obj, self.collection) and self.scene.collection.children.get(self.collection.name) == self.collection:
                return obj
        except ReferenceError:
            pass
        del self.objects[oid]
        self.volumes.invalidate(oid)
        return None

    def _exclusive_material(self, mat):
        """Account for every material user before rebuilding its nodes in place."""
        remaining = mat.users
        if not remaining:
            return True
        for oid in list(self.objects):
            obj = self._get(oid)
            if obj is None or obj.type != "MESH" or obj.data.users != 1:
                continue
            remaining -= sum(slot.material == mat and slot.link == "DATA" for slot in obj.material_slots)
            if not remaining:
                return True
        return False

    def _material(self, key):
        mat = self.materials.get(key)
        if mat is None:
            return None
        try:
            mat.name
        except ReferenceError:
            del self.materials[key]
            return None
        return mat

    def apply(self, msg, att=b""):
        t = msg.get("t")
        self.counts[t] = self.counts.get(t, 0) + 1
        if t in ("world", "light"):
            self.lighting_epoch = getattr(self, "lighting_epoch", 0) + 1
        if t in ("object", "transform", "delete") and hasattr(self, "transform_bases"):
            self.transform_bases.pop(int(msg["id"]), None)
        handler = getattr(self, "on_" + str(t), None)
        if handler is not None:  # (unknown messages are ignored: the protocol grows by adding)
            handler(msg, att)

    # -------------------------------------------------------------- the stream

    def on_hello(self, msg, att):
        if msg.get("protocol") != "blendity-livelink/1":
            print("Blendity Live Link: unknown protocol", msg.get("protocol"))

    def on_sync(self, msg, att):
        self.volumes.reset()
        self.transform_bases = {}
        if hasattr(self, "instances") or hasattr(self, "atlas_items"):
            optional_module("bulk").reset125(self)
        for oid in list(self.objects):
            obj = self._get(oid)
            if obj is not None:
                obj.pop(vg124.KEY, None)
                if not obj.get("blendity_override"):
                    # A new sender has no removal history for saved probe owners.
                    obj.pop("blendity_probe_irradiance", None)
                    obj.pop("blendity_probe_reflection", None)
        self.collider_events.clear()
        self.seen = set()
        self.playing = bool(msg.get("playing", False))

    def on_sync_end(self, msg, att):
        """What Blendity no longer has (deleted while no one listened) goes."""
        gone = [i for i in self.objects if i not in self.seen]
        for i in gone:
            self.on_delete({"id": i}, b"")
        self.seen = None

    def on_play(self, msg, att):
        self.playing = bool(msg.get("playing", False))

    # -------------------------------------------------------------- objects

    def _new_object(self, oid, msg):
        kind = msg.get("kind", "empty")
        name = msg.get("name", "Object")
        data = None
        if kind == "mesh":
            data = bpy.data.meshes.new(name)
        elif kind == "light":
            data = bpy.data.lights.new(name, "POINT")
        elif kind == "camera":
            data = bpy.data.cameras.new(name)
        obj = bpy.data.objects.new(name, data)
        if data is None:
            obj.empty_display_type = "ARROWS" if kind == "armature" else "SPHERE" if "bone_of" in msg else "PLAIN_AXES"
            obj.empty_display_size = 0.05 if "bone_of" in msg else 0.5
        obj["blendity_id"] = oid if oid < 2**31 else str(oid)
        obj["blendity_kind"] = kind
        self.collection.objects.link(obj)
        if kind == "light" and self.photometry:
            self.photometry.mark_light(obj)
        obj.rotation_mode = "QUATERNION"
        return obj

    def on_object(self, msg, att):
        oid = int(msg["id"])
        first_in_sync = self.seen is not None and oid not in self.seen
        if self.seen is not None:
            self.seen.add(oid)
        obj = self._get(oid)
        kind = msg.get("kind", "empty")
        if obj is not None and obj.get("blendity_kind") != kind:
            self._remove(oid)  # (a new kind is a new Blender object: an object's data type is fixed)
            obj = None
        if obj is None:
            obj = self._new_object(oid, msg)
            self.objects[oid] = obj
        # A fresh sync replaces the last connection's collision. Old senders
        # may omit hasCollider, and true only announces a following snapshot.
        if msg.get("hasCollider") is False or (first_in_sync and "blendity_collider" in obj):
            self.on_collider({"id": oid, "shape": "none"}, b"")
        if msg.get("name") and obj.name != msg["name"]:
            obj.name = msg["name"]
        self.active[oid] = bool(msg.get("active", True))
        self._set_parent_id(oid, int(msg.get("parent", 0)))
        self._set_trs(oid, obj, msg)
        self._parent(oid)
        for child in list(self.children.get(oid, ())):  # (children that came before their parent)
            self._parent(child)
        self._refresh_visibility(oid)
        if "materials" in msg:
            self.slots[oid] = [int(k) for k in msg["materials"]]
            self._assign_materials(oid)

    def _set_parent_id(self, oid, pid):
        old = self.parents.get(oid, 0)
        if old in self.children:
            self.children[old].discard(oid)
        self.parents[oid] = pid
        self.children.setdefault(pid, set()).add(oid)

    def _visible(self, oid):
        """Active itself and every parent up (Blendity's active in hierarchy)."""
        seen = set()
        while oid and oid not in seen:
            seen.add(oid)
            if not self.active.get(oid, True):
                return False
            oid = self.parents.get(oid, 0)
        return True

    def _refresh_visibility(self, oid):
        stack = [oid]
        while stack:
            i = stack.pop()
            obj = self._get(i)
            if obj is not None:
                hidden = not self._visible(i)
                if obj.hide_viewport != hidden:
                    obj.hide_viewport = obj.hide_render = hidden
            stack.extend(self.children.get(i, ()))

    @staticmethod
    def _is_turned(obj):
        return obj.type in ("CAMERA", "LIGHT")

    def _set_trs(self, oid, obj, msg):
        obj.location = to_location(msg["position"])
        q = to_rotation(msg["rotation"])
        turned = self._is_turned(obj)
        obj.rotation_quaternion = q @ FIX if turned else q
        s = msg["scale"]
        obj.scale = Vector((s[0], s[1], s[2])) if turned else to_scale(s)
        if turned and oid in self.lights:
            self._legacy_light(obj, self.lights[oid])  # (an area light's power over its scaled panel)

    def _parent(self, oid):
        obj = self._get(oid)
        pid = self.parents.get(oid, 0)
        parent = self._get(pid) if pid else None
        if obj is None or (pid and parent is None):
            return  # (its parent comes later)
        if obj.parent != parent:
            obj.parent = parent
        obj.matrix_parent_inverse = FIX_INV.copy() if parent is not None and self._is_turned(parent) else Matrix.Identity(4)

    def on_transform(self, msg, att):
        oid = int(msg["id"])
        obj = self._get(oid)
        if obj is not None:
            self._set_trs(oid, obj, msg)

    def on_pose(self, msg, att):
        for b in msg.get("bones", []):
            oid = int(b[0])
            obj = self._get(oid)
            if obj is not None:
                self._set_trs(oid, obj, {"position": b[1:4], "rotation": b[4:8], "scale": b[8:11]})

    def _remove(self, oid):
        self.volumes.invalidate(oid)
        obj = self._get(oid)
        self.objects.pop(oid, None)
        if obj is None:
            return
        self._unskin(obj)  # (review 378: its armature with it)
        self._drop_kit(obj)  # (round 380: its levels and collider)
        data = obj.data
        bpy.data.objects.remove(obj)
        if data is None or data.users:
            return
        if isinstance(data, bpy.types.Mesh):
            bpy.data.meshes.remove(data)
        elif isinstance(data, bpy.types.Light):
            bpy.data.lights.remove(data)
        elif isinstance(data, bpy.types.Camera):
            bpy.data.cameras.remove(data)

    def on_delete(self, msg, att):
        oid = int(msg["id"])
        self._remove(oid)
        self._set_parent_id(oid, 0)
        self.children[0].discard(oid)
        self.parents.pop(oid, None)
        self.active.pop(oid, None)
        self.slots.pop(oid, None)
        self.lights.pop(oid, None)
        self.shape_weights.pop(oid, None)
        self.pending_skins.pop(oid, None)

    # -------------------------------------------------------------- meshes

    def on_mesh(self, msg, att):
        oid = int(msg["id"])
        obj = self._get(oid)
        if obj is None or obj.type != "MESH":
            return  # (a mesh for an object already gone)
        if mesh_assets and mesh_assets.preserve_existing(obj, msg, att):
            return
        md = MeshData(att, int(msg["verts"]))
        me = bpy.data.meshes.new(obj.name)
        fill_mesh(me, md)
        old = obj.data
        obj.data = me
        if old is not None and old.users == 0:
            bpy.data.meshes.remove(old)
        obj["blendity_topology"] = str(msg.get("topology", ""))
        obj["blendity_verts"] = int(msg["verts"])
        self._assign_materials(oid)
        self._skin(obj, md, msg)  # (round 378)
        self._apply_weights(oid)

        if mesh_assets:
            mesh_assets.remember(obj, msg, att)

    def on_deform(self, msg, att):
        obj = self._get(int(msg["id"]))
        if obj is None or obj.type != "MESH":
            return
        same = obj.get("blendity_topology") == str(msg.get("topology")) and obj.get("blendity_verts") == int(msg["verts"])
        if not same or len(obj.data.vertices) != int(msg["verts"]):
            return  # (a newer mesh is on its way; a deform follows it)
        if obj.modifiers.get(SKIN_MODIFIER) is not None or obj.data.shape_keys is not None:
            return  # (round 378: it moves by its skin and shape keys)
        if obj.data.users > 1 or (mesh_assets and mesh_assets.preserve_deform(obj)):
            return
        co = to_blender(np.frombuffer(att, dtype="<f4").reshape(-1, 3))
        obj.data.vertices.foreach_set("co", co.ravel())
        obj.data.update()  # (normals follow: smooth faces, the binary's hard edges marked sharp)

        if mesh_assets:
            mesh_assets.deformed(obj)

    # -------------------------------------------------------------- materials

    def _assign_materials(self, oid):
        obj = self._get(oid)
        if obj is None or obj.type != "MESH":
            return
        mats = [self._material(k) for k in self.slots.get(oid, [])]
        me = obj.data
        if [m for m in me.materials] == mats:
            return
        if me.users > 1 or (mesh_assets and mesh_assets.preserve_materials(obj)):
            return
        _replace_materials(me, mats)
        if mesh_assets:
            mesh_assets.remember_materials(obj)
        self._lod_materials(obj)  # (round 380: its levels wear the same)

    def on_material(self, msg, att):
        key = int(msg["key"])
        mat = self._material(key)
        if mat is None or not self._exclusive_material(mat):
            mat = bpy.data.materials.new(msg.get("name", "Material"))
            mat["blendity_key"] = key
            self.materials[key] = mat
        if msg.get("name") and mat.name != msg["name"]:
            mat.name = msg["name"]
        gltf = msg.get("gltf", {})
        toon = gltf.get("extensions", {}).get("BLENDITY_toon")
        mat["blendity_toon"] = json.dumps(toon) if toon else ""
        self.material_msgs[key] = msg  # (round 377: built again when one of its textures arrives)
        TEXTURES.clear()
        TEXTURES.update(self.textures)  # (this session's keys only: a restarted Blendity numbers them from 1 again - review 377)
        build_material(mat, gltf, msg.get("maps", {}), toon)
        for oid, keys in self.slots.items():
            if key in keys:
                self._assign_materials(oid)

    def on_texture(self, msg, att):
        """Round 377: a texture's pixels as PNG bytes (painted, generated or a file's): an image of its own, written to
        Blender's temporary folder and loaded from there (reloaded when it comes again); the materials naming its key
        built again."""
        key = int(msg["key"])
        path = os.path.join(bpy.app.tempdir or os.environ.get("TEMP", "."), "blendity_texture_%d.png" % key)
        with open(path, "wb") as f:
            f.write(att)
        name = "Blendity %s" % msg.get("name", key)
        img = self.textures.get(key)
        if img is None or img.name not in bpy.data.images:
            img = bpy.data.images.load(path)
            self.textures[key] = img
        else:
            img.filepath = path
            img.reload()
        img.name = name
        img.colorspace_settings.name = "Non-Color" if msg.get("non_color") else "sRGB"
        img["blendity_texture"] = key
        for mkey, mmsg in list(self.material_msgs.items()):
            if any(isinstance(m, dict) and m.get("texture") == key for m in mmsg.get("maps", {}).values()):
                self.on_material(mmsg, b"")

    # -------------------------------------------------------------- lights and cameras

    def on_light(self, msg, att):
        oid = int(msg["id"])
        obj = self._get(oid)
        if obj is None or obj.type != "LIGHT":
            return
        self.lights[oid] = msg
        self._legacy_light(obj, msg)

    def _legacy_light(self, obj, msg):
        if obj.data.users > 1:
            return
        if self.photometry:
            self.photometry.legacy_light(obj, msg, apply_light)
        else:
            apply_light(obj, msg)

    def on_camera(self, msg, att):
        obj = self._get(int(msg["id"]))
        if obj is None or obj.type != "CAMERA":
            return
        if obj.data.users == 1:
            apply_camera(obj.data, msg)

    # -------------------------------------------------------------- the look (round 376)

    def on_world(self, msg, att):
        apply_world(self.scene, msg, self.photometry)
        self.fog = msg.get("fog", {})
        apply_compositor(self.scene, self.fog, self.effects)

    def on_render(self, msg, att):
        vs = self.scene.view_settings
        vs.exposure = float(msg.get("exposure", 0.0))
        for name in (_VIEWS.get(msg.get("view_transform", ""), msg.get("view_transform", "")), "AgX"):
            try:
                vs.view_transform = name
                return
            except TypeError:  # (not one of this Blender's views: the next)
                continue

    def on_filters(self, msg, att):
        """The render camera's stack (Live Link sends only that one): drawn by the compositor, kept on the camera."""
        obj = self._get(int(msg.get("id", 0)))
        self.effects = msg.get("effects", [])
        if obj is not None:
            obj["blendity_filters"] = json.dumps(self.effects)
        apply_compositor(self.scene, self.fog, self.effects)

    # -------------------------------------------------------------- skins (round 378)

    def _skin(self, obj, md, msg):
        """A skinned mesh: an armature under it (its bones at the joints' rest, each following its joint's object - the
        bone empties Live Link sends), vertex groups of the joints' weights and an Armature modifier; each key a shape
        key on a Basis. A mesh sent again, or no longer a rig, loses what the last one made first (review 378)."""
        oid = int(obj.get("blendity_id", 0))
        self._unskin(obj)
        self.pending_skins.pop(oid, None)
        joints = msg.get("skin", {}).get("joints", [])
        if joints and md.joints is not None and md.inverse_binds is not None and len(md.inverse_binds) == len(joints):
            self._armature_when_possible(oid, obj, md, joints)
        shapes = msg.get("shapes", [])
        if shapes and len(md.targets) == len(shapes):
            obj.shape_key_add(name="Basis", from_mix=False)
            base = to_blender(md.co)
            for name, delta in zip(shapes, md.targets):
                kb = obj.shape_key_add(name=str(name), from_mix=False)
                kb.data.foreach_set("co", (base + to_blender(delta)).ravel())

    def _unskin(self, obj):
        for mod in [m for m in obj.modifiers if m.type == "ARMATURE" and m.name.startswith(SKIN_MODIFIER)]:
            if _owned(mod.object, self.collection):
                _drop_armature(mod.object)
            obj.modifiers.remove(mod)
        for child in [c for c in obj.children if c.type == "ARMATURE" and c.get("blendity_skin") and _owned(c, self.collection)]:
            _drop_armature(child)
        if obj.data is None or obj.data.users > 1:
            return
        for vg in [g for g in obj.vertex_groups if g.name.startswith(JOINT_GROUP)]:
            obj.vertex_groups.remove(vg)

    def _armature_when_possible(self, oid, obj, md, joints):
        """The bones are made in Edit Mode: a user in another mode (sculpting, editing) isn't taken out of it - the skin
        waits for Object Mode (flush_skins)."""
        if bpy.context.mode != "OBJECT":
            self.pending_skins[oid] = (md, joints)
            return
        self._armature(obj, md, joints)

    def flush_skins(self):
        """The skins that waited for Object Mode, once it's back."""
        if not self.pending_skins or bpy.context.mode != "OBJECT":
            return
        waiting, self.pending_skins = self.pending_skins, {}
        for oid, (md, joints) in waiting.items():
            obj = self._get(oid)
            if obj is not None and obj.type == "MESH" and len(obj.data.vertices) == len(md.co):
                self._armature(obj, md, joints)

    def _armature(self, obj, md, joints):
        arm = bpy.data.objects.new(obj.name + " Skin", bpy.data.armatures.new(obj.name + " Skin"))
        arm["blendity_skin"] = True
        arm.parent = obj  # (at the mesh, unturned: the armature's space is the mesh's, as the inverse binds are)
        rests = [CONV @ _matrix(md.inverse_binds[b]).inverted() @ CONV_INV for b in range(len(joints))]
        self._bones(arm, rests)
        self.collection.objects.link(arm)
        arm.hide_set(True)  # (hidden in the view, still evaluated: hide_viewport would stop its constraints)
        arm.hide_render = True
        for b, jid in enumerate(joints):
            self._follow(arm.pose.bones[JOINT_GROUP + str(b)], self._get(int(jid)), rests[b])
        for b in range(len(joints)):
            _weigh(obj.vertex_groups.new(name=JOINT_GROUP + str(b)), md, b)
        mod = obj.modifiers.new(SKIN_MODIFIER, "ARMATURE")
        mod.object = arm

    def _bones(self, arm, rests):
        """The bones at the joints' rest (their scale apart: a bone's rest holds none), made in Edit Mode through the
        scene's own collection - shown whatever the user hid of Live Link's."""
        self.scene.collection.objects.link(arm)
        layer = bpy.context.view_layer
        was = layer.objects.active
        selected = list(bpy.context.selected_objects)
        try:
            for other in selected:
                other.select_set(False)
            arm.select_set(True)
            layer.objects.active = arm
            bpy.ops.object.mode_set(mode="EDIT")
            try:
                for b, rest in enumerate(rests):
                    eb = arm.data.edit_bones.new(JOINT_GROUP + str(b))
                    eb.head, eb.tail = (0.0, 0.0, 0.0), (0.0, 0.1, 0.0)
                    eb.matrix = rest.normalized()
            finally:
                bpy.ops.object.mode_set(mode="OBJECT")
        finally:
            arm.select_set(False)
            for other in selected:
                other.select_set(True)
            layer.objects.active = was
            self.scene.collection.objects.unlink(arm)

    @staticmethod
    def _follow(pb, target, rest):
        """A bone following its joint's object: its place and turn copied, its scale the object's over the joint's at rest
        (review 378: a scaled rig - an FBX armature at 0.01 - deforms as Blendity's)."""
        if target is None:
            return
        for kind in ("COPY_LOCATION", "COPY_ROTATION"):
            c = pb.constraints.new(kind)
            c.target = target
        s = rest.to_scale()
        pb.scale = (1.0 / s[0], 1.0 / s[1], 1.0 / s[2])
        c = pb.constraints.new("COPY_SCALE")
        c.target, c.owner_space, c.use_offset = target, "POSE", True

    def on_weights(self, msg, att):
        """A keyed mesh's shape weights, in its keys' order; kept, set again when its mesh comes."""
        oid = int(msg["id"])
        self.shape_weights[oid] = msg.get("weights", [])
        self._apply_weights(oid)

    def _apply_weights(self, oid):
        obj = self._get(oid)
        keys = obj.data.shape_keys if obj is not None and obj.type == "MESH" else None
        if keys is None or oid not in self.shape_weights:
            return
        for i, w in enumerate(self.shape_weights[oid]):
            if i + 1 < len(keys.key_blocks):
                keys.key_blocks[i + 1].value = float(w)

    # -------------------------------------------------------------- clips (round 379)

    def on_clip(self, msg, att):
        """A clip baked by Blendity: an Action named for it with a slot per object (location, rotation_quaternion and
        scale curves, a key a frame), kept with a fake user and not assigned - Live Link still poses the objects."""
        oid = int(msg["id"])
        tracks = [int(t) for t in msg.get("tracks", [])]
        frames = int(msg.get("frames", 0))
        fps = float(msg.get("fps", 60.0))
        if self._get(oid) is None or frames <= 0 or fps <= 0.0 or len(att) < len(tracks) * frames * SAMPLE_FLOATS * 4:
            return
        samples = np.frombuffer(att, dtype="<f4", count=len(tracks) * frames * SAMPLE_FLOATS).reshape(len(tracks), frames, SAMPLE_FLOATS)
        action = _clip_action(str(msg.get("asset", "")), str(msg.get("name", "Clip")))
        step = self.scene.render.fps / self.scene.render.fps_base / fps  # (a clip frame in this scene's frames: it plays at Blendity's speed)
        for slot in list(action.slots):
            action.slots.remove(slot)
        layer = action.layers[0] if action.layers else action.layers.new("Blendity")
        strip = layer.strips[0] if layer.strips else layer.strips.new(type="KEYFRAME")
        for tid, rows in zip(tracks, samples):
            obj = self._get(tid)
            if obj is not None:
                self._clip_curves(action, strip, tid, obj, rows, step)
        action.use_frame_range = True
        action.frame_range = (0.0, max(float(frames - 1) * step, 1.0))
        action.use_cyclic = bool(msg.get("loop", False))
        action["blendity_fps"] = fps

    def _clip_curves(self, action, strip, tid, obj, rows, step):
        slot = action.slots.new(id_type="OBJECT", name=obj.name)
        bag = strip.channelbag(slot, ensure=True)
        frames = np.arange(len(rows), dtype=np.float32) * np.float32(step)
        for path, values in zip(("location", "rotation_quaternion", "scale"), self._trs_rows(tid, obj, rows)):
            for i in range(values.shape[1]):
                fc = bag.fcurves.new(path, index=i)
                fc.keyframe_points.add(len(rows))
                fc.keyframe_points.foreach_set("co", np.column_stack((frames, values[:, i])).ravel())
                fc.keyframe_points.foreach_set("interpolation", [_LINEAR] * len(rows))
                fc.update()

    def _trs_rows(self, oid, obj, rows):
        """A clip's frames (n, 10: Live Link's position, rotation, scale) as Blender's location, rotation_quaternion
        (each turned the short way from the last, so the keys between interpolate straight) and scale - as _set_trs."""
        loc = rows[:, [0, 2, 1]] * np.array([1.0, -1.0, 1.0], np.float32)
        rot = rows[:, [6, 3, 5, 4]] * np.array([1.0, 1.0, -1.0, 1.0], np.float32)
        scale = rows[:, [7, 9, 8]]
        if self._is_turned(obj):
            rot = _quat_mul(rot, np.array(tuple(FIX), np.float32))
            scale = rows[:, 7:10]
        flips = np.sign(np.einsum("ij,ij->i", rot[1:], rot[:-1]))  # (each turned the short way: numpy, not a loop - review 379)
        flips[flips == 0] = 1.0
        rot[1:] *= np.cumprod(flips)[:, None]
        return loc, rot, scale

    # -------------------------------------------------------------- LODs and colliders (round 380)

    def on_lod(self, msg, att):
        """An LOD Group: kept as a custom property; levels past those it has now dropped (Blender has no LODs: its
        levels are hidden children named as an export to Unity names them)."""
        obj = self._get(int(msg["id"]))
        if obj is None:
            return
        levels = len(msg.get("screen", []))
        obj["blendity_lod"] = json.dumps({"screen": msg.get("screen", []), "ratio": msg.get("ratio", []), "cull": bool(msg.get("cull", False))})
        for child in [c for c in obj.children if _owned(c, self.collection) and c.get("blendity_lod_level", 0) >= max(levels, 1)]:
            _drop_object(child)

    def on_lodmesh(self, msg, att):
        obj = self._get(int(msg["id"]))
        level = int(msg.get("level", 0))
        if obj is None or obj.type != "MESH" or level < 1:
            return
        if level >= len(json.loads(obj.get("blendity_lod", "{}")).get("screen", [])):
            return  # (a level the group no longer has: built before it shrank or went - review 380)
        me = bpy.data.meshes.new("%s_LOD%d" % (obj.name, level))
        fill_mesh(me, MeshData(att, int(msg["verts"])))
        lv = next((c for c in obj.children if _owned(c, self.collection) and c.get("blendity_lod_level") == level), None)
        if lv is None:
            lv = bpy.data.objects.new("%s_LOD%d" % (obj.name, level), me)
            lv["blendity_lod_level"] = level
            self.collection.objects.link(lv)
            lv.parent = obj
            lv.hide_set(True)
            lv.hide_render = True
        else:
            old, lv.data = lv.data, me
            if old.users == 0:
                bpy.data.meshes.remove(old)
        self._lod_materials(obj)

    def _lod_materials(self, obj):
        for lv in [c for c in obj.children if c.get("blendity_lod_level")]:
            if not _owned(lv, self.collection) or lv.data.users > 1:
                continue
            _replace_materials(lv.data, obj.data.materials)

    def on_vg1(self, msg, att):
        if att:
            raise ValueError("unexpected vg1 attachment")
        try:
            self.volumes.accept(msg)
        except ValueError as exc:
            print("Blendity volume group rejected", msg.get("group"), exc)

    def on_colliderSet(self, msg, att):
        oid = msg.get("id")
        previous = self.collider_events.get(oid) if type(oid) is int else None
        try:
            event = ac123.snapshot(msg, previous, att)
        except ValueError:
            print("Blendity collider rejected", oid, msg.get("seq"), "invalid or conflicting snapshot")
            raise
        if event is None:
            return
        obj = self._get(oid)
        if obj is None:
            raise ValueError("colliderSet without linked owner %s, reconnect for a fresh sync" % oid)
        if msg["op"] == "set":
            self.volumes.invalidate(oid, collider_only=True)
            obj["blendity_collider"] = event[1]
            for child in [c for c in obj.children if _collider_preview(c, self.collection)]:
                _drop_object(child)
            status = "metadata only"
        else:
            self.on_collider({"id": oid, "shape": "none"}, b"")
            status = "removed " + msg.get("reason", "")
        self.collider_events[oid] = event
        print("Blendity collider", oid, event[0], status)

    def on_collider(self, msg, att):
        """A collider: a custom property (for an export) and, for a box or sphere, a wire empty where it is."""
        obj = self._get(int(msg["id"]))
        if obj is None:
            return
        for child in [c for c in obj.children if _collider_preview(c, self.collection)]:
            _drop_object(child)
        self.volumes.invalidate(int(msg["id"]), collider_only=True)
        shape = str(msg.get("shape", "none"))
        if shape == "none" or "parts" in msg:
            parts = msg.get("parts") if msg.get("shape") == "none" else None
            if _compound_valid(parts):
                # Metadata only. Preserve the same glTF-space convention as the single collider property.
                obj["blendity_collider"] = json.dumps({"shape": "none", "parts": [
                    {k: p[k] for k in ("part", "shape", "center", "size", "rotation", "radius", "height")}
                    for p in parts]})
            else:
                obj.pop("blendity_collider", None)
            return
        obj["blendity_collider"] = json.dumps({k: msg[k] for k in ("shape", "center", "size", "radius", "height") if k in msg})
        if shape not in ("box", "sphere"):
            return
        empty = bpy.data.objects.new(obj.name + " Collider", None)
        empty["blendity_collider"] = True
        empty.empty_display_type = "CUBE" if shape == "box" else "SPHERE"
        empty.location = to_location(msg.get("center", [0.0, 0.0, 0.0]))
        empty.scale = to_scale([v * 0.5 for v in msg.get("size", [1.0, 1.0, 1.0])]) if shape == "box" else Vector([float(msg.get("radius", 0.5))] * 3)
        empty.hide_render = True
        self.collection.objects.link(empty)
        empty.parent = obj

    def _drop_kit(self, obj):
        for child in [c for c in obj.children if (_owned(c, self.collection) and c.get("blendity_lod_level")) or _collider_preview(c, self.collection)]:
            _drop_object(child)

    def restore_look(self):
        """The scene's own world and compositor back (the link stopped)."""
        restore_look(self.scene)


def _clip_action(asset, name):
    """The Action of a Blendity clip: one per clip asset, found again by it - a reconnect or a switch back to an earlier
    clip reuses it (review 379: each had made "Wave.001", "Wave.002"...)."""
    key = asset or name
    action = next((a for a in bpy.data.actions if a.get("blendity_clip_asset") == key), None)
    if action is not None:
        return action
    action = bpy.data.actions.new(name)
    action["blendity_clip_asset"] = key
    action["blendity_clip"] = name
    action.use_fake_user = True
    return action


def _quat_mul(a, b):
    """Quaternions (n, 4: w x y z) times one (4,)."""
    w1, x1, y1, z1 = a[:, 0], a[:, 1], a[:, 2], a[:, 3]
    w2, x2, y2, z2 = b
    return np.stack((w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2, w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
                     w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2, w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2), axis=1).astype(np.float32)


def _matrix(column_major):
    return Matrix([column_major[c * 4:c * 4 + 4] for c in range(4)]).transposed()


def _drop_object(obj):
    data = obj.data
    bpy.data.objects.remove(obj)
    if isinstance(data, bpy.types.Mesh) and data.users == 0:
        bpy.data.meshes.remove(data)


def _drop_armature(arm):
    if arm is None:
        return
    data = arm.data
    bpy.data.objects.remove(arm)
    if data is not None and data.users == 0:
        bpy.data.armatures.remove(data)


def _weigh(vg, md, b):
    """Joint b's weights into its vertex group: one add per distinct weight, not per vertex."""
    for k in range(4):
        rows = np.nonzero((md.joints[:, k] == b) & (md.weights[:, k] > 0.0))[0]
        values = md.weights[rows, k]
        for w in np.unique(values):
            vg.add(rows[values == w].tolist(), float(w), "ADD")


# ------------------------------------------------------------------ the look (round 376)

WORLD = "Blendity Live Link"
_VIEWS = {"ACES": "ACES 1.3"}  # (Blendity's built-in ACES; Standard and Filmic are Blender's names too)


def _take_over(scene, key, current):
    """The scene's own world or compositor, kept the first time Blendity's goes on (a fake user: saved with the file
    even while unused), so restore_look() can put it back (review 376: it was lost on save)."""
    if key in scene.keys() or (current is not None and current.get("blendity_look")):
        return
    if current is None:  # (none of its own: none back)
        scene[key] = ""
        return
    scene[key] = current.name
    scene[key + "_fake"] = bool(current.use_fake_user)
    current.use_fake_user = True


def restore_look(scene):
    """The scene's own world and compositor back, as they were before Live Link's look (the link stopped)."""
    for key, coll, attr in (("blendity_prev_world", bpy.data.worlds, "world"), ("blendity_prev_compositor", bpy.data.node_groups, "compositing_node_group")):
        if key not in scene.keys():
            continue
        prev = coll.get(scene[key]) if scene[key] else None
        current = getattr(scene, attr)
        if current is not None and (current.get("blendity_look") or current.name == WORLD):
            setattr(scene, attr, prev)
        if prev is not None:
            prev.use_fake_user = bool(scene.get(key + "_fake", False))
        del scene[key]
        if key + "_fake" in scene.keys():
            del scene[key + "_fake"]


def _node(nt, kind, name):
    n = nt.nodes.get(name)
    if n is None:
        n = nt.nodes.new(kind)
        n.name = name
    return n


def _world_key(msg):
    return msg.get("mode", "gradient") + "|" + (msg.get("hdri", "") if msg.get("mode") == "hdri" else "")


def _build_world(nt, msg):
    """The world's nodes for its mode (made again only when the mode or the HDRI changes: review 376)."""
    nt.nodes.clear()
    out = _node(nt, "ShaderNodeOutputWorld", "BL Output")
    bg = _node(nt, "ShaderNodeBackground", "BL Background")
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])
    mode = msg.get("mode", "gradient")
    if mode == "gradient":
        coord, xyz, half = _node(nt, "ShaderNodeTexCoord", "BL Coord"), _node(nt, "ShaderNodeSeparateXYZ", "BL XYZ"), _node(nt, "ShaderNodeMath", "BL Half")
        half.operation = "MULTIPLY_ADD"
        half.inputs[1].default_value, half.inputs[2].default_value = 0.5, 0.5
        ramp = _node(nt, "ShaderNodeValToRGB", "BL Ramp")
        ramp.color_ramp.elements.new(0.5)
        nt.links.new(coord.outputs["Generated"], xyz.inputs["Vector"])
        # Blendity gradient uses sqrt(Z) above the horizon and sqrt(-4Z) below.
        elevation = _node(nt, "ShaderNodeMath", "BL Elevation")
        elevation.operation = "SUBTRACT"
        for index, (name, scale) in enumerate((("BL Above", 1), ("BL Below", -4))):
            scaled = _node(nt, "ShaderNodeMath", name)
            scaled.operation, scaled.use_clamp = "MULTIPLY", True
            scaled.inputs[1].default_value = scale
            root = _node(nt, "ShaderNodeMath", name + " Root")
            root.operation = "SQRT"
            nt.links.new(xyz.outputs["Z"], scaled.inputs[0])
            nt.links.new(scaled.outputs[0], root.inputs[0])
            nt.links.new(root.outputs[0], elevation.inputs[index])
        nt.links.new(elevation.outputs[0], half.inputs[0])
        nt.links.new(half.outputs["Value"], ramp.inputs["Fac"])
        nt.links.new(ramp.outputs["Color"], bg.inputs["Color"])
    elif mode == "sky":
        sky = _node(nt, "ShaderNodeTexSky", "BL Sky")
        sky.sky_type = "HOSEK_WILKIE"  # (Blendity's own)
        nt.links.new(sky.outputs["Color"], bg.inputs["Color"])
    elif mode == "hdri" and msg.get("hdri"):
        env = _node(nt, "ShaderNodeTexEnvironment", "BL Environment")
        try:
            env.image = bpy.data.images.load(msg["hdri"], check_existing=True)
        except RuntimeError:  # (a file this Blender can't open: the sky stays plain)
            return
        coord, mapping = _node(nt, "ShaderNodeTexCoord", "BL Coord"), _node(nt, "ShaderNodeMapping", "BL Mapping")
        nt.links.new(coord.outputs["Generated"], mapping.inputs["Vector"])
        nt.links.new(mapping.outputs["Vector"], env.inputs["Vector"])
        nt.links.new(env.outputs["Color"], bg.inputs["Color"])


def _set_world(nt, msg):
    """The values on the world's nodes as they are: a colour or the strength moving rebuilds nothing."""
    bg = nt.nodes.get("BL Background")
    bg.inputs["Strength"].default_value = float(msg.get("strength", 1.0))
    bg.inputs["Color"].default_value = (*msg.get("color", [0.05, 0.05, 0.05]), 1.0)
    ramp, sky, mapping = nt.nodes.get("BL Ramp"), nt.nodes.get("BL Sky"), nt.nodes.get("BL Mapping")
    if ramp is not None:
        els = ramp.color_ramp.elements
        els[0].color = (*msg.get("ground", [0.16, 0.15, 0.14]), 1.0)
        els[1].color = (*msg.get("equator", [0.32, 0.34, 0.36]), 1.0)
        els[-1].color = (*msg.get("sky", [0.45, 0.52, 0.62]), 1.0)
    if sky is not None:
        sky.turbidity = float(msg.get("turbidity", 3.0))
    if mapping is not None:
        mapping.inputs["Rotation"].default_value[2] = -math.radians(float(msg.get("rotation", 0.0)))  # (about Y in Blendity: Z here, mirrored)


def apply_world(scene, msg, photometry=None):
    """Blendity's world as a "Blendity Live Link" world (the scene's own kept for restore_look). Its fog - distance fog on
    the surfaces, as Blendity's, not a volume (review 376: a world volume swallowed the sky and the sun) - is Blender's
    mist, drawn by the compositor (apply_compositor)."""
    def preserved(world):
        return photometry and photometry.preserve_gradient(world)

    if (preserved(scene.world) or ("blendity_prev_world" in scene.keys()
                                   and (not scene.world or not scene.world.get("blendity_look")))):
        return
    _take_over(scene, "blendity_prev_world", scene.world)
    w = scene.world
    if w is None or not w.get("blendity_look") or w.users > 1:
        w = next((item for item in bpy.data.worlds if not item.users and item.get("blendity_look")
                  and not item.library and not preserved(item)), None) or bpy.data.worlds.new(WORLD)
        w["blendity_look"] = True
    scene.world = w
    w.use_nodes = True
    if (w.get("blendity_key") != _world_key(msg) or w.node_tree.nodes.get("BL Background") is None
            or (_world_key(msg) == "gradient|" and not w.node_tree.nodes.get("BL Elevation"))):
        _build_world(w.node_tree, msg)
        w["blendity_key"] = _world_key(msg)
    _set_world(w.node_tree, msg)
    fog = msg.get("fog", {})
    w.mist_settings.start = float(fog.get("start", 10.0))
    w.mist_settings.depth = max(float(fog.get("end", 60.0)) - w.mist_settings.start, 0.01)
    w.mist_settings.falloff = "LINEAR"
    w["blendity_world"] = json.dumps(msg.get("fields", {}))
    if photometry:
        photometry.mark_gradient(w)


def _effect(effects, name):
    return next((e for e in effects if e.get("type") == name and e.get("enabled", True)), None)


def _comp_mix(g, image, other, factor, blend):
    mix = g.nodes.new("ShaderNodeMix")
    mix.data_type, mix.blend_type = "RGBA", blend
    if isinstance(factor, float):
        mix.inputs[0].default_value = factor
    else:
        g.links.new(factor, mix.inputs[0])
    g.links.new(image, mix.inputs[6])
    if isinstance(other, tuple):
        mix.inputs[7].default_value = other
    else:
        g.links.new(other, mix.inputs[7])
    return mix.outputs[2]


def apply_compositor(scene, fog, effects):
    """The look on the image as the scene's compositor: Render Layers > the fog (toward its colour by the mist pass) >
    Glare (Bloom) > Exposure > Bright/Contrast > Hue/Saturation (Color Grading) > a vignette > the output. Without fog
    or filters the scene's own compositor is put back."""
    if not fog.get("enabled") and not effects:
        restore_look_compositor(scene)
        return
    _take_over(scene, "blendity_prev_compositor", scene.compositing_node_group)
    g = scene.compositing_node_group
    if g is None or not g.get("blendity_look") or g.users > 1:
        g = next((item for item in bpy.data.node_groups if not item.users and item.get("blendity_look")
                  and not item.library), None) or bpy.data.node_groups.new(WORLD, "CompositorNodeTree")
        g["blendity_look"] = True
    g.nodes.clear()
    if not any(s.item_type == "SOCKET" and s.in_out == "OUTPUT" for s in g.interface.items_tree):
        g.interface.new_socket("Image", in_out="OUTPUT", socket_type="NodeSocketColor")
    scene.compositing_node_group = g
    layers = g.nodes.new("CompositorNodeRLayers")
    image = layers.outputs["Image"]
    if fog.get("enabled"):
        bpy.context.view_layer.use_pass_mist = True
        image = _comp_mix(g, image, (*fog.get("color", [0.6, 0.65, 0.75]), 1.0), layers.outputs["Mist"], "MIX")
    bloom, grade, vig = _effect(effects, "Bloom"), _effect(effects, "Color Grading"), _effect(effects, "Vignette")
    if bloom:
        f = bloom.get("fields", {})
        glare = g.nodes.new("CompositorNodeGlare")
        glare.inputs["Type"].default_value = "Bloom"
        glare.inputs["Strength"].default_value = float(f.get("Intensity", 0.6))
        glare.inputs["Threshold"].default_value = float(f.get("Threshold", 1.0))
        g.links.new(image, glare.inputs["Image"])
        image = glare.outputs["Image"]
    if grade:
        f = grade.get("fields", {})
        exp, bc, hs = g.nodes.new("CompositorNodeExposure"), g.nodes.new("CompositorNodeBrightContrast"), g.nodes.new("CompositorNodeHueSat")
        exp.inputs["Exposure"].default_value = float(f.get("Exposure", 0.0))
        bc.inputs["Contrast"].default_value = 100.0 * float(f.get("Contrast", 0.0))
        hs.inputs["Saturation"].default_value = 1.0 + float(f.get("Saturation", 0.0))
        for node in (exp, bc, hs):
            g.links.new(image, node.inputs["Image"])
            image = node.outputs["Image"]
    if vig:
        f = vig.get("fields", {})
        soft = float(f.get("Smoothness", 0.5))
        mask = g.nodes.new("CompositorNodeEllipseMask")
        mask.inputs["Size"].default_value = (1.0 - 0.5 * soft, 1.0 - 0.5 * soft)
        blur = g.nodes.new("CompositorNodeBlur")
        r = scene.render
        side = min(r.resolution_x, r.resolution_y) * r.resolution_percentage / 100.0
        blur.inputs["Size"].default_value = (0.3 * side, 0.3 * side)  # (a share of the frame, whatever its size: review 376)
        g.links.new(mask.outputs["Mask"], blur.inputs["Image"])
        image = _comp_mix(g, image, blur.outputs["Image"], float(f.get("Intensity", 0.4)), "MULTIPLY")
    g.links.new(image, g.nodes.new("NodeGroupOutput").inputs[0])


def restore_look_compositor(scene):
    if "blendity_prev_compositor" not in scene.keys():
        return
    prev = bpy.data.node_groups.get(scene["blendity_prev_compositor"]) if scene["blendity_prev_compositor"] else None
    current = scene.compositing_node_group
    if current is not None and (current.get("blendity_look") or current.name == WORLD):
        scene.compositing_node_group = prev
    if prev is not None:
        prev.use_fake_user = bool(scene.get("blendity_prev_compositor_fake", False))
    del scene["blendity_prev_compositor"]
    if "blendity_prev_compositor_fake" in scene.keys():
        del scene["blendity_prev_compositor_fake"]


# ------------------------------------------------------------------ meshes

def fill_mesh(me, md):
    """Blendity's vertices, the triangles as loops, material slots, UVs; every face smooth and the edges where the
    binary split a vertex by its normal marked sharp, so Blender works the normals out again when vertices move."""
    co = to_blender(md.co)
    nt = len(md.loops) // 3
    me.vertices.add(len(co))
    me.vertices.foreach_set("co", co.ravel())
    me.loops.add(len(md.loops))
    me.loops.foreach_set("vertex_index", md.loops)
    me.polygons.add(nt)
    me.polygons.foreach_set("loop_start", np.arange(0, len(md.loops), 3, dtype=np.int32))
    me.polygons.foreach_set("material_index", md.slots)
    if md.has_uv and len(md.uv):
        uv = md.uv.copy()
        uv[:, 1] = 1.0 - uv[:, 1]  # (glTF's V runs down the image)
        me.uv_layers.new(name="UVMap").data.foreach_set("uv", uv.ravel())
    if mesh_assets:
        mesh_assets.write_uv2(me, md)
    me.update(calc_edges=True)
    if not nt:
        return
    me.polygons.foreach_set("use_smooth", np.ones(nt, dtype=bool))
    sharp = sharp_edges(md)
    if not sharp:
        return
    ev = np.zeros(len(me.edges) * 2, np.int32)
    me.edges.foreach_get("vertices", ev)
    flags = np.zeros(len(me.edges), dtype=bool)
    for i, (a, b) in enumerate(ev.reshape(-1, 2)):
        if (min(a, b), max(a, b)) in sharp:
            flags[i] = True
    me.edges.foreach_set("use_edge_sharp", flags)
    me.update()


def sharp_edges(md):
    """Edges (a, b) whose two sides had different normals at either end in the binary: Blendity's hard edges."""
    side = {}
    sharp = set()
    loops, normals = md.loops, md.normals
    for t in range(len(loops) // 3):
        for i in range(3):
            la, lb = 3 * t + i, 3 * t + (i + 1) % 3
            a, b = int(loops[la]), int(loops[lb])
            key = (a, b) if a < b else (b, a)
            na, nb = (normals[la], normals[lb]) if a < b else (normals[lb], normals[la])
            other = side.get(key)
            if other is None:
                side[key] = (na, nb)
            elif float(np.dot(other[0], na)) < 0.9999 or float(np.dot(other[1], nb)) < 0.9999:
                sharp.add(key)
    return sharp


# ------------------------------------------------------------------ materials

def _image(path, non_color):
    try:
        img = bpy.data.images.load(path, check_existing=True)
    except RuntimeError:
        return None  # (a path this computer doesn't have)
    if non_color:
        img.colorspace_settings.name = "Non-Color"
    return img


TEXTURES = {}  # (round 377: the current session's texture keys -> images; an Applier's own, set while it builds)


def _texture(nt, maps, name, x, y):
    """A map's image: the one Live Link sent its bytes for (round 377), else the file at its path."""
    m = maps.get(name)
    if not m:
        return None
    img = TEXTURES.get(m.get("texture"))
    if img is not None and img.name not in bpy.data.images:
        img = None
    img = img or _image(m.get("path", ""), bool(m.get("non_color", False)))
    if img is None:
        return None
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = img
    node.location = (x, y)
    return node


def _mix(nt, blend, x, y):
    node = nt.nodes.new("ShaderNodeMix")
    node.data_type = "RGBA"
    node.blend_type = blend
    node.location = (x, y)
    _socket(node, "Factor", "VALUE").default_value = 1.0
    return node


def _base_color(nt, bsdf, base, base_tex):
    """The base colour: the map times the factor (the glTF importer's tint), or the factor alone. Returns the socket
    that carries it, or None for the plain factor."""
    color = (base[0], base[1], base[2], 1.0)
    bsdf.inputs["Base Color"].default_value = color
    if base_tex is None:
        return None
    tint = _mix(nt, "MULTIPLY", -250, 300)
    nt.links.new(base_tex.outputs["Color"], _socket(tint, "A", "RGBA"))
    _socket(tint, "B", "RGBA").default_value = color
    out = _output(tint, "RGBA")
    nt.links.new(out, bsdf.inputs["Base Color"])
    return out


def _alpha(nt, bsdf, gltf, base, base_tex):
    """Alpha: the factor times the map's alpha; a cutout (alphaMode MASK) as a step at alphaCutoff."""
    bsdf.inputs["Alpha"].default_value = base[3]
    source = None
    if base_tex is not None:
        times = nt.nodes.new("ShaderNodeMath")
        times.operation = "MULTIPLY"
        times.location = (-250, 100)
        nt.links.new(base_tex.outputs["Alpha"], times.inputs[0])
        times.inputs[1].default_value = base[3]
        source = times.outputs[0]
    if gltf.get("alphaMode") == "MASK":
        step = nt.nodes.new("ShaderNodeMath")
        step.operation = "GREATER_THAN"
        step.location = (-100, 100)
        if source is not None:
            nt.links.new(source, step.inputs[0])
        else:
            step.inputs[0].default_value = base[3]
        step.inputs[1].default_value = float(gltf.get("alphaCutoff", 0.5))
        source = step.outputs[0]
    if source is not None:
        nt.links.new(source, bsdf.inputs["Alpha"])


def build_material(mat, gltf, maps, toon):
    """Principled BSDF from the glTF material and its texture paths; a Toon material as a cel setup (Shader to RGB
    and a constant ramp: EEVEE's toon recipe - Cycles has no Shader to RGB and shows the ramp's flat colour)."""
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (600, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    pbr = gltf.get("pbrMetallicRoughness", {})
    base = pbr.get("baseColorFactor", [0.8, 0.8, 0.8, 1.0])
    bsdf.inputs["Metallic"].default_value = pbr.get("metallicFactor", 0.0)
    bsdf.inputs["Roughness"].default_value = pbr.get("roughnessFactor", 0.5)
    e = gltf.get("emissiveFactor", [0.0, 0.0, 0.0])
    strength = gltf.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1.0)
    bsdf.inputs["Emission Color"].default_value = (e[0], e[1], e[2], 1.0)
    bsdf.inputs["Emission Strength"].default_value = strength if any(e) else 0.0
    base_tex = _texture(nt, maps, "Base Map", -500, 300)
    tinted = _base_color(nt, bsdf, base, base_tex)
    _alpha(nt, bsdf, gltf, base, base_tex)
    rough = _texture(nt, maps, "Roughness Map", -500, 0)
    if rough is not None:
        nt.links.new(rough.outputs["Color"], bsdf.inputs["Roughness"])
    metal = _texture(nt, maps, "Metallic Map", -500, -250)
    if metal is not None:
        nt.links.new(metal.outputs["Color"], bsdf.inputs["Metallic"])
    emit = _texture(nt, maps, "Emission Map", -500, -750)  # (round 377: every map)
    if emit is not None and any(e):  # (Blendity's: colour x strength x map - a map alone gives none: review 377)
        times = _mix(nt, "MULTIPLY", -250, -750)
        nt.links.new(emit.outputs["Color"], _socket(times, "A", "RGBA"))
        _socket(times, "B", "RGBA").default_value = (e[0], e[1], e[2], 1.0)
        nt.links.new(_output(times, "RGBA"), bsdf.inputs["Emission Color"])
    normal = _texture(nt, maps, "Normal Map", -500, -500)
    if normal is not None:
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.location = (-200, -500)
        nt.links.new(normal.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    shader = bsdf.outputs["BSDF"]
    if toon:
        shader = _toon(nt, toon, base, tinted)
    nt.links.new(shader, out.inputs["Surface"])
    mode = gltf.get("alphaMode", "OPAQUE")
    mat.use_backface_culling = not gltf.get("doubleSided", False)
    try:  # (EEVEE Next's names, Blender 4.2 on)
        mat.surface_render_method = "BLENDED" if mode == "BLEND" else "DITHERED"
    except (AttributeError, TypeError):
        pass


def _toon(nt, toon, base, tinted):
    """Light through Shader to RGB into a constant ramp of Toon Bands steps from the threshold up: shadow colour x
    albedo below it, albedo above, as an emission (the cel look; EEVEE only, as Shader to RGB is)."""
    diffuse = nt.nodes.new("ShaderNodeBsdfDiffuse")
    diffuse.location = (-300, 600)
    to_rgb = nt.nodes.new("ShaderNodeShaderToRGB")
    to_rgb.location = (-100, 600)
    nt.links.new(diffuse.outputs["BSDF"], to_rgb.inputs["Shader"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.location = (100, 600)
    ramp.color_ramp.interpolation = "CONSTANT"
    bands = max(1, int(toon.get("Toon Bands", 1)))
    threshold = float(toon.get("Toon Threshold", 0.15))
    elems = ramp.color_ramp.elements
    elems[0].position, elems[0].color = 0.0, (0.0, 0.0, 0.0, 1.0)
    elems[1].position, elems[1].color = min(0.99, threshold), (1.0 / bands, 1.0 / bands, 1.0 / bands, 1.0)
    for i in range(2, bands + 1):
        e = elems.new(min(0.999, threshold + (1.0 - threshold) * (i - 1) / bands))
        e.color = (i / bands, i / bands, i / bands, 1.0)
    nt.links.new(to_rgb.outputs["Color"], ramp.inputs["Fac"])
    shadow = toon.get("Toon Shadow Color", [0.55, 0.5, 0.68])
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.location = (350, 500)
    nt.links.new(ramp.outputs["Color"], _socket(mix, "Factor", "VALUE") or mix.inputs[0])
    a, b = _socket(mix, "A", "RGBA"), _socket(mix, "B", "RGBA")
    a.default_value = (base[0] * shadow[0], base[1] * shadow[1], base[2] * shadow[2], 1.0)
    b.default_value = (base[0], base[1], base[2], 1.0)
    if tinted is not None:
        dark = _mix(nt, "MULTIPLY", 150, 300)
        nt.links.new(tinted, _socket(dark, "A", "RGBA"))
        _socket(dark, "B", "RGBA").default_value = (shadow[0], shadow[1], shadow[2], 1.0)
        nt.links.new(_output(dark, "RGBA"), a)
        nt.links.new(tinted, b)
    emit = nt.nodes.new("ShaderNodeEmission")
    emit.location = (450, 300)
    nt.links.new(_output(mix, "RGBA"), emit.inputs["Color"])
    return emit.outputs["Emission"]


# ------------------------------------------------------------------ lights and cameras

_LIGHT_TYPES = {"directional": "SUN", "point": "POINT", "spot": "SPOT", "area": "AREA"}


def light_energy(msg, scale=(1.0, 1.0)):
    """Blendity's intensity in Cycles' units, matched as the MoonRay export matches it (task 0155): a sun gives
    pi x intensity of irradiance; a point or spot pi x intensity at 1 m, shaped by Unity's range curve (Cycles' point
    power P gives P / 4 pi there); an area light is a panel of radiance pi x intensity (P = pi x radiance x its area
    as the object's scale stretches it, which is how Cycles spreads the power)."""
    i = float(msg.get("intensity", 1.0))
    kind = msg.get("type", "point")
    if kind == "directional":
        return math.pi * i
    if kind == "area":
        w, h = msg.get("area", [1.0, 1.0])
        area = math.pi * (0.5 * math.sqrt(w * h)) ** 2 if msg.get("disc") else w * h
        return math.pi * math.pi * i * area * abs(scale[0] * scale[1])
    f = 1.0 - 1.0 / max(float(msg.get("range", 10.0)), 1e-3)
    f = f * f if f > 0.0 else 0.0
    return 4.0 * math.pi * math.pi * i * f


def apply_light(obj, msg):
    light = obj.data
    want = _LIGHT_TYPES.get(msg.get("type"), "POINT")
    if light.type != want:
        light.type = want
    c = msg.get("color", [1.0, 1.0, 1.0])
    light.color = (c[0], c[1], c[2])
    light.energy = light_energy(msg, (obj.scale.x, obj.scale.y))
    if want == "SPOT":
        outer = max(1.0, min(180.0, float(msg.get("spot_angle", 30.0))))
        inner = max(0.0, min(outer, float(msg.get("inner_spot_angle", 21.8))))
        light.spot_size = math.radians(outer)
        light.spot_blend = max(0.0, min(1.0, 1.0 - inner / outer))
    if want == "AREA":
        w, h = msg.get("area", [1.0, 1.0])
        if msg.get("disc"):
            light.shape = "DISK"
            light.size = math.sqrt(w * h)
        else:
            light.shape = "RECTANGLE"
            light.size, light.size_y = w, h


def apply_camera(cam, msg):
    cam.clip_start = float(msg.get("near", 0.3))
    cam.clip_end = float(msg.get("far", 1000.0))
    if msg.get("orthographic"):
        cam.type = "ORTHO"
        cam.sensor_fit = "VERTICAL"
        cam.ortho_scale = 2.0 * float(msg.get("ortho_size", 5.0))
        return
    cam.type = "PERSP"
    if msg.get("physical"):
        sw, sh = msg.get("sensor", [36.0, 24.0])
        cam.sensor_fit = "AUTO"
        cam.sensor_width, cam.sensor_height = sw, sh
        cam.lens = float(msg.get("focal_length", 50.0))
        return
    cam.sensor_fit = "VERTICAL"
    cam.angle_y = math.radians(float(msg.get("fov", 60.0)))
