# SPDX-License-Identifier: GPL-2.0-or-later
"""Paired Blender mirrors. Only the local Connect action supplies the scope."""
import json
import re
import uuid
from collections import deque

from . import apply
from . import discovery
from . import overlay126, catalog126

PAIR = "blendity_pair126"
OWNER = "blendity_owner126"
INVENTORY = "blendity_inventory126"
PREFIX = "blendity_record126_"
TOKEN = re.compile(r"[A-Za-z0-9_-]{1,128}")
MODES = ("protect", "automatic", "two_way")


def require(ok):
    if not ok:
        raise ValueError("Unmatched Blender project, owner or revision")


def number(value):
    require(isinstance(value, str) and re.fullmatch("[1-9][0-9]{0,19}", value) and int(value) < 2**64)
    return int(value)


def hello(app, peer, pair):
    require(len(pair.split("/")) == 3 and all(TOKEN.fullmatch(s) for s in pair.split("/")))
    # The full legacy offer plus three project tokens can exceed the handshake budget.
    features = "alpha126=1,geometry126=1,recovery126=1,texture126=1"
    data = dict(t="client", app=app, bridge=discovery.BRIDGE_VERSION,
                ll125=f"1|{peer}|ready|{features}", pair126=pair, png126=True)
    line = json.dumps(data, separators=(",", ":")).encode()
    if len(line) > 511:
        raise ValueError("Project pairing exceeds the Live Link handshake limit")
    return line + b"\n"


def _scope(msg):
    return tuple(msg.get(k) for k in ("project", "branch", "scene"))


def texture_binding(target, oid, msg, header):
    key = msg["key"]
    require(type(key) is int and key > 0 and msg.get("format") == "png")
    matches = [(k, name, ref) for k, m in target.material_msgs.items()
               for name, ref in m.get("maps", {}).items() if ref.get("texture") == key]
    require(len(matches) == 1)
    material, channel, ref = matches[0]
    token = target.material_msgs[material].get("material126")
    require(isinstance(token, str) and TOKEN.fullmatch(token) and channel in apply._MATERIAL_MAPS
            and header["component"] == f"map_{len(token)}_{token}_{channel.replace(' ', '_')}"
            and header["asset"] == "material_" + token
            and type(msg.get("non_color")) is bool and msg["non_color"] is ref.get("non_color", False))
    require([i for i, keys in target.slots.items() if material in keys] == [oid])
    obj = target._get(oid)
    mat = target._material(material)
    require(mat is not None and mat.get("material126") == token and target._exclusive_material(mat)
            and all(obj.data.materials[i] == mat for i, k in enumerate(target.slots[oid]) if k == material))


class Mirror:
    def __init__(self, pair):
        self.scope = tuple(pair.split("/"))
        self.binding = None
        self.mode = "protect"
        self.overlay = overlay126.Overlay()
        self.missing = set()
        self.poll = deque()
        self.sources = set()
        self.saved_materials = {}
        self.snapshot = False
        self.reconnect = False
        self.catalog = catalog126.Catalog()
        self.negotiated = False

    def close(self):
        self.overlay.clear()
        self.catalog.reset()
        self.binding = None

    def dispatch(self, session, target, msg, att):
        try:
            return self._dispatch(session, target, msg, att)
        except Exception:
            self.catalog.cancel(session)
            self.catalog.reset()
            raise

    def _dispatch(self, session, target, msg, att):
        kind = msg["t"]
        if kind == "ll125":
            self.close()
            session.dispatch(target, msg, att)
            return
        if kind == "hello":
            return
        if kind == "sync126":
            session._check(msg)
            require(not att and "revision126" not in msg and not self.binding and _scope(msg) == self.scope and msg["mode"] in MODES)
            self.mode = msg["mode"]
            target.catalog126 = bool(target.collection.get(catalog126.DEST))
            require(target.collection.get(PAIR) == "/".join(self.scope))
            self.reconcile(target)
            self.sources.clear()
            self.saved_materials.clear()
            for obj in target.objects.values():
                if not apply._editable_mesh_slots(obj):
                    continue
                for mat in obj.data.materials:
                    if mat and mat.get("material126"):
                        token = mat["material126"]
                        if self.saved_materials.setdefault(token, mat) != mat:
                            self.saved_materials[token] = None
            self.binding = session.binding.copy()
            self.snapshot = False
            target.materials.clear()
            target.material_msgs.clear()
            target.textures.clear()
            target.slots.clear()
            return
        if not self.binding:
            target.status125 = "Waiting for matching Blendity project"
            return
        require(session.binding == self.binding == target.binding and
                target.collection.get(PAIR) == "/".join(self.scope))
        if "revision126" in msg or kind == "inventory126":
            require(msg.get("scene", self.scope[2]) == self.scope[2]
                    and msg.get("project", self.scope[0]) == self.scope[0]
                    and msg.get("branch", self.scope[1]) == self.scope[1])
            require(all(msg.get(k) == self.binding[k] for k in ("session", "peer")))
            if kind == "inventory126":
                require(not att and _scope(msg) == self.scope and msg["mode"] in MODES
                        and "revision126" not in msg and isinstance(msg["objects"], list))
                revision = number(msg["revision"])
                owners = [number(s) for s in msg["objects"]]
                require(len(owners) == len(set(owners)) and
                        revision > json.loads(target.collection.get(INVENTORY, "[0,[]]"))[0])
                try:
                    self.reconcile(target)
                except Exception:
                    self.close()
                    raise
                if "catalog126" in msg:
                    require(type(msg["catalog126"]) is int and msg["catalog126"] == 1 and msg["mode"] == self.mode)
                    self.negotiated = True
                else:
                    require(not self.negotiated)
                previous_sources = self.sources
                self.sources = set(owners)
                if self.negotiated:
                    previous = target.collection.get(INVENTORY)
                    try:
                        target.collection[INVENTORY] = json.dumps([revision, owners])
                        self.catalog.ready(self, target, session, msg)
                    except Exception:
                        self.sources = previous_sources
                        if previous is None:
                            target.collection.pop(INVENTORY, None)
                        else:
                            target.collection[INVENTORY] = previous
                        raise
                else:
                    target.collection[INVENTORY] = json.dumps([revision, owners])
                    self.catalog.receipt = None
                    self.mode = msg["mode"]
            else:
                self.revision(target, msg, att)
            return
        require("session" not in msg and "peer" not in msg and kind != "delete")
        if kind == "sync":
            self.catalog.cancel(session)
            self.catalog.begin()
            self.snapshot = True
            self.overlay.clear()
        if self.snapshot:
            self.exact(target, msg, att)
            if kind == "object":
                self.catalog.seen.add(msg["id"])
            if kind == "sync_end":
                self.catalog.complete = self.catalog.collecting
                self.catalog.collecting = False

    def reconcile(self, target):
        """Never infer an authorized deletion from absence in either inventory."""
        self.poll.clear()
        self.missing.clear()
        counts = {}
        for obj in target.collection.objects:
            if "blendity_id" in obj:
                oid = int(obj["blendity_id"])
                counts[oid] = counts.get(oid, 0) + 1
        for key in list(target.collection.keys()):
            if key.startswith(PREFIX):
                oid = number(key[len(PREFIX):])
                require(counts.get(oid, 0) <= 1)
                self.poll.append(oid)
                self.check(target, oid)
                require(not counts.get(oid) or target._get(oid) is not None)
                counts.pop(oid, None)
        require(not counts)

    def check(self, target, oid):
        record = json.loads(target.collection.get(PREFIX + str(oid), "{}"))
        obj = target._get(oid)
        if obj is not None:
            require(record.get("token") and obj.get(OWNER) == record["token"]
                    and int(obj["blendity_id"]) == oid and not obj.override_library)
            self.missing.discard(oid)
        elif record.get("state") == "live":
            self.missing.add(oid)
        return record, obj

    def tick(self, target):
        if self.binding and self.poll:
            self.check(target, self.poll[0])
            self.poll.rotate(-1)
            # Catalog v1 waits for an explicit original removal event. A missing
            # token alone can also mean the artist moved or retagged the object.
            if self.mode == "automatic" and self.missing and not self.negotiated:
                oid = self.poll[-1]
                if oid in self.missing and oid in self.sources:
                    self.resolve(target, oid, "restore")

    def resolve(self, target, oid, choice):
        record, obj = self.check(target, oid)
        require(self.binding and oid in self.missing and obj is None and choice in ("restore", "unlink"))
        require(not self.negotiated or (self.catalog.receipt and oid in self.sources
                and not any(o.get(OWNER) == record["token"] for o in apply.bpy.data.objects)))
        record["state"] = choice
        target.collection[PREFIX + str(oid)] = json.dumps(record)
        self.missing.remove(oid)
        self.reconnect = choice == "restore"

    def exact(self, target, msg, att):
        kind = msg["t"]
        # Global animation, scene look, kit and pose handlers have no scoped ownership.
        if kind not in ("sync", "sync_end", "object", "transform", "mesh", "deform", "material", "texture", "play"):
            return
        if kind == "sync_end":
            target.seen = None  # Legacy sync_end removes unseen owners.
            return
        if kind == "material":
            self.overlay.clear()
            key = msg["key"]
            require(type(key) is int and key > 0)
            previous = target.material_msgs.get(key)
            if previous:
                require(previous.get("material126") == msg.get("material126"))
            # Never read sender filesystem paths in a paired project.
            maps = {k: dict(v, path="") for k, v in msg.get("maps", {}).items()}
            msg = dict(msg, maps=maps)
            token = msg.get("material126")
            saved = self.saved_materials.get(token)
            if saved is not None and msg["key"] not in target.materials and target._exclusive_material(saved):
                target.materials[msg["key"]] = saved
        if kind == "texture":
            self.overlay.clear()
        if kind in ("sync", "material", "texture", "play"):
            target.apply(msg, att)
            return
        oid = msg["id"]
        require(type(oid) is int and 0 < oid < 2**64)
        record, obj = self.check(target, oid)
        if record.get("state") in ("delete", "unlink") or oid in self.missing:
            return
        if obj is None and kind != "object":
            return
        if obj is not None:
            if obj.get("blendity_override"):
                return
            if kind == "object":
                require(obj["blendity_kind"] == msg.get("kind", "empty"))
        if kind in ("object", "mesh", "deform"):
            self.overlay.drop(oid)
        target.apply(msg, att)
        if kind == "object" and obj is None:
            if not record:
                self.poll.append(oid)
            obj = target._get(oid)
            record.update(token=uuid.uuid4().hex, state="live")
            obj[OWNER] = record["token"]
            target.collection[PREFIX + str(oid)] = json.dumps(record)

    def revision(self, target, msg, att):
        h = msg["revision126"]
        require(isinstance(h, dict) and set(h) == {
            "type", "project", "branch", "scene", "object", "component", "asset", "revision", "op"})
        require(h.get("type") == "revision126" and _scope(h) == self.scope)
        oid, rev = number(h["object"]), number(h["revision"])
        op, component = h["op"], h["component"]
        require(isinstance(component, str) and TOKEN.fullmatch(component))
        record, obj = self.check(target, oid)
        require(record and record["state"] != "unlink")
        stamps = record.setdefault("stamps", {})
        prior, stage = stamps.get(component, [0, ""])
        require(rev > prior or (rev == prior and stage == "preview" and op in ("final", "cancel")))
        require(rev > stamps.get("root", [0])[0])
        require(all(key == component or value[0] != rev for key, value in stamps.items()))
        if component == "root":
            require(not att and h["asset"] == "" and type(msg["id"]) is int and msg["id"] == oid
                    and (msg["t"], op) in (("delete", "delete"), ("restore126", "restore"))
                    and all(rev > value[0] for value in stamps.values()))
            self.overlay.drop(oid)
            if op == "delete":
                self.catalog.seen.discard(oid)
            else:
                self.catalog.seen.add(oid)
            self.catalog.receipt = self.catalog.pending = None
            if op == "delete":
                require(record["state"] == "live")
                if obj is not None:
                    require(not obj.get("blendity_override") and not obj.library)
                    record["hidden"] = [obj.hide_viewport, obj.hide_render]
                    if obj.type == "MESH":
                        require(apply._editable_mesh_slots(obj))
                        apply._check_geometry(obj)
                    obj["blendity_archived126"] = True
                    obj.hide_viewport = obj.hide_render = True
                    target.slots.pop(oid, None)
                record["state"] = "delete"
                self.missing.discard(oid)
            else:
                require(record["state"] == "delete")
                if obj is not None and "hidden" in record:
                    require(not obj.get("blendity_override") and obj.get("blendity_archived126"))
                    if obj.type == "MESH":
                        require(apply._editable_mesh_slots(obj))
                        apply._check_geometry(obj)
                    obj.pop("blendity_archived126", None)
                    obj.hide_viewport, obj.hide_render = record.pop("hidden")
                record["state"] = "live" if obj is not None else "restore"
        else:
            require(record["state"] == "live" and obj is not None and apply._editable_mesh_slots(obj)
                    and op in ("preview", "final", "cancel"))
            if msg["t"] == "mesh":
                require(component == "mesh" and h["asset"] == "" and type(msg["id"]) is int and msg["id"] == oid)
            else:
                require(msg["t"] == "texture")
                texture_binding(target, oid, msg, h)
            if op == "preview":
                self.overlay.show(target, oid, component, msg, att)
            else:
                if op == "final":
                    clean = {k: v for k, v in msg.items() if k not in ("revision126", "peer", "session")}
                    target.apply(clean, att)
                self.overlay.drop(oid, component)
        stamps[component] = [rev, op]
        target.collection[PREFIX + str(oid)] = json.dumps(record)
