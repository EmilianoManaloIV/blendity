# SPDX-License-Identifier: GPL-2.0-or-later
"""Receiver-local catalog. Blender stores IDs, references and the recovery pin in the blend."""
import hashlib
import json
import time
import uuid

import bpy
import numpy as np

from . import mesh_assets

TAG = "blendity_asset126"
INDEX = "blendity_catalog126"
DEST = "blendity_mirror"
GROUPS = (("Meshes", "meshes"), ("Materials", "materials"), ("Textures", "images"))


def require(ok):
    if not ok:
        raise ValueError("Refresh the paired Blender inventory")


def fingerprint(mesh):
    try:
        return _fingerprint(mesh)
    except (AttributeError, RuntimeError, TypeError, ValueError):
        # Unknown RNA attribute layouts must not break mesh delivery or grant expiry.
        return None


def _fingerprint(mesh):
    # Include edge topology, smooth/sharp flags, selection, UVs and other native attributes.
    digest = hashlib.sha256()
    formats = {"FLOAT": ("value", 1, np.float32), "FLOAT2": ("vector", 2, np.float32),
               "FLOAT_VECTOR": ("vector", 3, np.float32), "INT": ("value", 1, np.int32),
               "INT32_2D": ("value", 2, np.int32), "BOOLEAN": ("value", 1, np.bool_)}
    for attr in mesh.attributes:
        if attr.data_type not in formats:
            return None
        name, width, dtype = formats[attr.data_type]
        data = np.empty(len(attr.data) * width, dtype=dtype)
        if len(data):
            attr.data.foreach_get(name, data)
        digest.update(repr((attr.name, attr.domain, attr.data_type, len(data))).encode())
        digest.update(data)
    # Polygon boundaries and edge connectivity are not implied by vertex order.
    for items, name, width in ((mesh.polygons, "loop_start", 1), (mesh.polygons, "loop_total", 1),
                               (mesh.loops, "vertex_index", 1), (mesh.loops, "edge_index", 1),
                               (mesh.edges, "vertices", 2)):
        data = np.empty(len(items) * width, dtype=np.int32)
        if len(data):
            items.foreach_get(name, data)
        digest.update(repr((name, len(data))).encode())
        digest.update(data)
    # Collection properties may be read-only even when their elements are writable.
    for layer in mesh.uv_layers:
        digest.update(repr((layer.name, layer.active_render, layer.active_clone)).encode())
    if getattr(mesh, "skin_vertices", None) or getattr(mesh, "color_attributes", None):
        return None
    # Include persisted RNA settings (mirror, sculpt/remesh, UV and display options).
    # Runtime tags and our own fake user change independently of artist edits.
    for prop in mesh.bl_rna.properties:
        if prop.is_readonly or prop.identifier in ("use_fake_user", "tag"):
            continue
        if prop.type == "POINTER" and getattr(mesh, prop.identifier) is None:
            continue
        if prop.type not in ("BOOLEAN", "INT", "FLOAT", "ENUM", "STRING"):
            return None
        value = getattr(mesh, prop.identifier)
        if getattr(prop, "is_array", False):
            value = tuple(value)
        digest.update(repr((prop.identifier, value)).encode())
    props = [(key, mesh[key]) for key in sorted(mesh.keys()) if key != TAG]
    if any(type(value) is not str for _, value in props):
        return None
    digest.update(repr((props, mesh.name_full, mesh.use_auto_texspace, tuple(mesh.texspace_location),
                        tuple(mesh.texspace_size), mesh.uv_layers.active_index,
                        tuple(m.name_full if m else None for m in mesh.materials))).encode())
    return digest.hexdigest()


def mark(target, data, folder, origin, placeholder=False):
    """Only called at allocation. Never claim an existing or imported ID."""
    dest = target.collection.get(DEST)
    if not dest:
        return
    entry = dict(id=uuid.uuid4().hex, pair=target.pair, destination=dest, folder=folder,
                 origin=str(origin), state="placeholder" if placeholder else "live", name=data.name_full)
    if folder == "Meshes":
        entry.update(id=data[mesh_assets._BINDING], stamp=fingerprint(data))
    data[TAG] = json.dumps(entry)
    target.catalog_due126 = time.monotonic() + 1.0


def entry_for(target, data):
    try:
        item = json.loads(data.get(TAG, "null"))
        if (isinstance(item, dict) and item.get("pair") == target.pair
                and item.get("destination") == target.collection.get(DEST)
                and isinstance(item.get("id"), str) and len(item["id"]) == 32):
            return item
    except (TypeError, ValueError):
        pass
    return None


def eligible(mesh, item):
    return (not mesh.library and not mesh.override_library and not mesh.asset_data
            and not mesh.animation_data and not mesh.shape_keys and not mesh.is_editmode
            and not mesh.has_custom_normals and not mesh.get("blendity_override")
            and mesh.get(mesh_assets._BINDING) == item["id"] and item.get("stamp")
            and item["stamp"] == fingerprint(mesh))


def before_change(target, mesh):
    """Check the previous stamp before making, or signing, another native edit."""
    item = entry_for(target, mesh)
    if (not item or item.get("state") not in ("live", "placeholder") or not eligible(mesh, item)
            or (item["state"] == "placeholder" and len(mesh.vertices))):
        raise ValueError("Preserving unverified Blender mesh. Use a fresh paired collection.")
    return item


def changed(mesh, item):
    if item:
        mesh[TAG] = json.dumps(dict(item, stamp=fingerprint(mesh)))


def supersede(target, old, successor):
    """After a successful native swap, pin before journaling. Interrupted pins stay safe."""
    item = entry_for(target, old)
    if not item or old.users or old.library or old.override_library or old.use_fake_user:
        return
    if item.get("state") == "live" and eligible(old, item):
        old.use_fake_user = True
        item.update(state="pending", successor=successor[mesh_assets._BINDING])
        old[TAG] = json.dumps(item)


def scan(target):
    folders = {folder: {} for folder, _ in GROUPS}
    refs = {}
    for obj in bpy.data.objects:
        if obj.type != "MESH" or obj.data is None:
            continue
        if TAG not in obj.data and not obj.material_slots:
            continue
        for scene in obj.users_scene:
            ref = [scene.name_full, obj.name_full, str(obj.get("blendity_id", ""))]
            refs.setdefault(obj.data.as_pointer(), []).append(ref)
            for slot in obj.material_slots:
                mat = slot.material
                if mat:
                    refs.setdefault(mat.as_pointer(), []).append(ref)
                    if mat.node_tree:
                        for node in mat.node_tree.nodes:
                            image = getattr(node, "image", None)
                            if image:
                                refs.setdefault(image.as_pointer(), []).append(ref)
    meshes = {}
    for folder, attr in GROUPS:
        for data in getattr(bpy.data, attr):
            item = entry_for(target, data)
            if not item or item.get("state") == "placeholder":
                continue
            key = item["id"]
            require(item.get("folder") == folder and key not in folders[folder])
            folders[folder][key] = dict(name=data.name_full, origin=item["origin"],
                                        users=refs.get(data.as_pointer(), []), count=data.users)
            if folder == "Meshes":
                meshes[key] = (data, item)
    return folders, meshes


def replaced(item, current, meshes):
    """Multiple final swaps may land between completed inventories."""
    successor = item.get("successor")
    visited = set()
    while successor in meshes and successor not in visited:
        if successor == current:
            return True
        visited.add(successor)
        other = meshes[successor][1]
        if other.get("origin") != item["origin"] or other.get("state") not in ("pending", "recovery"):
            break
        successor = other.get("successor")
    return False


def unique(target):
    col = target.collection
    require(isinstance(col.get(DEST), str) and col[DEST] and not col.library and not col.override_library and col.users == 1
            and target.scene.collection.children.get(col.name) == col
            and [c for c in bpy.data.collections if c.get(DEST) == col[DEST]] == [col])


class Catalog:
    def __init__(self):
        self.reset()

    def reset(self):
        self.receipt = self.pending = None
        self.seen = set()
        self.complete = self.collecting = False
        self.live = {}
        self.inventory = self.index = None
        self.recovery = {}
        self.days = 7

    def begin(self):
        self.reset()
        self.collecting = True

    def ready(self, mirror, target, session, msg):
        self.cancel(session)
        self.receipt = None
        require(self.complete and not self.collecting and self.seen == mirror.sources)
        unique(target)
        days = msg.get("retention_days", 7)
        require(type(days) is int and 0 <= days <= 2147483647)
        folders, meshes = scan(target)
        live = {}
        for oid in mirror.sources:
            record, obj = mirror.check(target, oid)
            require(record and record["state"] in ("live", "unlink"))
            if obj is not None and record["state"] == "live":
                live[oid] = record["token"]
        col = target.collection
        self.live, self.days = live, days
        self.inventory = col["blendity_inventory126"]
        self.receipt = dict(t="catalog126", v=1, project=mirror.scope[0], branch=mirror.scope[1],
                            destination=col[DEST], revision=msg["revision"], **mirror.binding)
        line = self.line(session, "ready")
        self.commit(target, folders, meshes)
        session.outgoing.extend(line)

    def refresh(self, mirror, target, session):
        # The sender emits another inventory only for membership changes. Coalesce
        # replacements and require the original complete epoch to remain current.
        due = getattr(target, "catalog_due126", None)
        if (self.receipt and self.seen == mirror.sources and due and time.monotonic() >= due):
            self.current(mirror, target, session)
            self.commit(target, *scan(target))

    def commit(self, target, folders, meshes):
        col = target.collection
        previous = col.get(INDEX)
        staged = {}
        try:
            # A temporary user or a closed owner makes a pin unavailable this
            # epoch. Only successful Restore or expiry consumes the proof.
            pins = json.loads(previous or "{}").get("pins", {})
            self.maintain(target, meshes, staged, pins)
            folders["Recovery"] = {}
            for key in self.recovery:
                row = folders["Meshes"].pop(key)
                folders["Recovery"][key] = row
            self.index = json.dumps(dict(v=1, revision=self.receipt["revision"], folders=folders, pins=pins))
            col[INDEX] = self.index
            target.catalog_due126 = None
        except Exception:
            for key, original in staged.items():
                meshes[key][0][TAG] = original
            if previous is None:
                col.pop(INDEX, None)
            else:
                col[INDEX] = previous
            raise

    def line(self, session, action, **fields):
        # Session.queue adds 'version', which is outside the strict catalog v1 schema.
        line = json.dumps(dict(self.receipt, action=action, **fields), separators=(",", ":")).encode() + b"\n"
        require(len(line) <= 4096 and len(session.outgoing) + len(line) <= 65536)
        return line

    def current(self, mirror, target, session):
        unique(target)
        col = target.collection
        require(self.receipt and session.binding == mirror.binding == target.binding
                and all(self.receipt[k] == session.binding[k] for k in ("peer", "session", "scene"))
                and col.get(DEST) == self.receipt["destination"]
                and col.get("blendity_pair126") == target.pair == "/".join(mirror.scope)
                and self.seen == mirror.sources and self.complete and not self.collecting
                and col["blendity_inventory126"] == self.inventory
                and self.receipt["revision"] == str(json.loads(self.inventory)[0])
                and col[INDEX] == self.index)

    def removed(self, oid, record):
        return (self.receipt and record.get("state") == "live" and self.live.get(oid) == record.get("token")
                and not any(o.get("blendity_owner126") == record["token"] for o in bpy.data.objects))

    def request(self, mirror, target, session, oid, automatic=False):
        self.current(mirror, target, session)
        record, obj = mirror.check(target, oid)
        require(mirror.mode == ("automatic" if automatic else "two_way")
                and not self.pending and obj is None and oid in mirror.missing
                and oid in mirror.sources and self.removed(oid, record)
                and record.get("event_owner") != record["token"])
        event = int(record.get("event", 0)) + 1
        require(0 < event < 2**64)
        record.update(event=event, event_owner=record["token"], event_revision=self.receipt["revision"])
        if automatic:
            record["state"] = "restore"
            target.collection["blendity_record126_" + str(oid)] = json.dumps(record)
            mirror.missing.remove(oid)
            mirror.reconnect = True
            return
        fields = dict(owner=str(oid), event=str(event))
        line = self.line(session, "reverse", **fields)
        target.collection["blendity_record126_" + str(oid)] = json.dumps(record)
        session.outgoing.extend(line)
        self.pending = fields

    def cancel(self, session):
        if self.pending:
            session.outgoing.extend(self.line(session, "cancel", **self.pending))
            self.pending = None

    def maintain(self, target, meshes, staged, pins):
        self.recovery.clear()
        now = int(time.time())
        for key, (mesh, item) in meshes.items():
            if item.get("state") not in ("pending", "recovery") or not mesh.use_fake_user or mesh.users != 1:
                continue
            oid = int(item["origin"])
            if oid not in self.live or not eligible(mesh, item):
                continue
            obj = target._get(oid)
            if obj is None or obj.get("blendity_owner126") != self.live[oid] or not mesh_assets.owned_data(obj):
                continue
            if item["state"] == "pending":
                if not replaced(item, obj.data.get(mesh_assets._BINDING), meshes):
                    continue
                staged[key] = mesh[TAG]
                item.update(state="recovery", at=now, revision=self.receipt["revision"], owner=self.live[oid])
                mesh[TAG] = json.dumps(item)
                pins[key] = mesh[TAG]
            elif pins.get(key) != mesh[TAG] or item.get("owner") != self.live[oid]:
                continue
            self.recovery[key] = (mesh.name_full, item["at"])

    def resolve(self, mirror, target, session, key, expire):
        self.current(mirror, target, session)
        _, meshes = scan(target)
        require(key in self.recovery and key in meshes)
        mesh, item = meshes[key]
        require(item.get("state") == "recovery" and mesh.use_fake_user and mesh.users == 1
                and (mesh.name_full, item["at"]) == self.recovery[key] and eligible(mesh, item)
                and 0 < int(item["revision"]) <= int(self.receipt["revision"]))
        oid = int(item["origin"])
        record, obj = mirror.check(target, oid)
        require(obj is not None and record["state"] == "live" and self.live.get(oid) == record["token"])
        updated = json.loads(self.index)
        folders = updated["folders"]
        row = folders["Recovery"].pop(key)
        require(updated["pins"].pop(key) == mesh[TAG] and mesh_assets.owned_data(obj)
                and not obj.get("blendity_override") and item["owner"] == record["token"])
        if expire:
            require(0 < item["at"] <= int(time.time()) - self.days * 86400
                    and not any(mesh.materials) and not any(v.groups for v in mesh.vertices))
            # Never unlink a user. Release only our pin, then let Blender enforce zero users.
            encoded = json.dumps(updated)
            target.collection[INDEX] = encoded
            try:
                mesh.use_fake_user = False
                bpy.data.meshes.remove(mesh, do_unlink=False)
            except Exception:
                target.collection[INDEX] = self.index
                mesh.use_fake_user = True
                raise
        else:
            # Keep the original native ID available in the mesh picker, outside future cleanup.
            folders["Meshes"][key] = row
            encoded = json.dumps(updated)
            target.collection[INDEX] = encoded
            try:
                mesh[TAG] = json.dumps(dict(item, state="restored"))
            except Exception:
                target.collection[INDEX] = self.index
                raise
        self.index = encoded
        del self.recovery[key]
