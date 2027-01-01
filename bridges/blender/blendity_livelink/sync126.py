# SPDX-License-Identifier: GPL-2.0-or-later
"""Paired Blender mirrors. Only the local Connect action supplies the scope."""
import base64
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
REFERENCE_LIMIT = 8 << 20
CHUNK = 2048
GRANT = 16


def require(ok):
    if not ok:
        raise ValueError("Unmatched Blender project, owner or revision")


def number(value):
    require(isinstance(value, str) and re.fullmatch("[1-9][0-9]{0,19}", value) and int(value) < 2**64)
    return int(value)


def hello(app, peer, pair, atlas=False):
    require(len(pair.split("/")) == 3 and all(TOKEN.fullmatch(s) for s in pair.split("/")))
    # The full legacy offer plus three project tokens can exceed the handshake budget.
    features = "alpha126=1,geometry126=1,managed127=1,recovery126=1,texture126=1"
    data = dict(t="client", app=app, bridge=discovery.BRIDGE_VERSION,
                ll125=f"1|{peer}|ready|{features}", pair126=pair, png126=True)
    line = json.dumps(data, separators=(",", ":")).encode()
    if len(line) > 511:
        data["ll125"] = data["ll125"].replace(",managed127=1", "")
        line = json.dumps(data, separators=(",", ":")).encode()
    if len(line) > 511:
        raise ValueError("Project pairing exceeds the Live Link handshake limit")
    imports = dict(data, ll125=data["ll125"] + ",auto127=1,enforce127=1")
    offer = json.dumps(imports, separators=(",", ":")).encode()
    if len(offer) <= 511:
        data, line = imports, offer
    references = dict(data, ll125=data["ll125"] + ",references127=1")
    offer = json.dumps(references, separators=(",", ":")).encode()
    if len(offer) <= 511:
        line = offer
    extended = dict(data, ll125=references["ll125"] + ",exrzip=1,hdr126=1,jpeg=1", png126=False)
    offer = json.dumps(extended, separators=(",", ":")).encode()
    if len(offer) <= 511:
        line = offer
    if atlas:
        offer = json.loads(line)
        offer["ll125"] += ",ack=1,transport=1,atlas=1,bake127=1"
        packed = json.dumps(offer, separators=(",", ":")).encode()
        if len(packed) <= 511:
            line = packed
    if "managed127=1" in data["ll125"]:
        selected = json.loads(line)
        selected["ll125"] += ",history127=1"
        offer = json.dumps(selected, separators=(",", ":")).encode()
        if len(offer) <= 511:
            line = offer
    if b",references127=1" in line:
        selected = json.loads(line)
        selected["ll125"] += ",save1549=1"
        offer = json.dumps(selected, separators=(",", ":")).encode()
        if len(offer) <= 511:
            line = offer
    return line + b"\n"


def _scope(msg):
    return tuple(msg.get(k) for k in ("project", "branch", "scene"))


def texture_binding(target, oid, msg, header):
    key = msg["key"]
    require(type(key) is int and key > 0 and msg.get("format") in ("png", "jpeg", "exr"))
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


def _destroyed_references(tracked, objects):
    # Blender invalidates an RNA handle when the local Object datablock is
    # destroyed. Unlinking it from a collection or view layer keeps it alive.
    if not tracked:
        return []
    live = set()
    tokens = set()
    for obj in objects:
        live.add(obj.session_uid)
        token = obj.get("_blendity_reference127")
        if isinstance(token, str):
            tokens.add(token)
    deleted = []
    for key, (obj, uid, asset) in list(tracked.items()):
        if uid in live or key in tokens:
            continue
        try:
            obj.session_uid
        except ReferenceError:
            deleted.append(dict(object=key, component="instance1544" if key == asset else "mesh", asset=asset))
    return deleted


def _reference_document(rows, deleted=()):
    # A view layer is never proof that missing placements were deleted.
    payload = bytearray(b'{"complete":false,"deleted":[')
    for target in deleted:
        encoded = json.dumps(target, separators=(",", ":")).encode()
        if len(payload) + len(encoded) + 16 > REFERENCE_LIMIT:
            break
        if payload[-1] != ord("["):
            payload.extend(b",")
        payload.extend(encoded)
    payload.extend(b'],"rows":[')
    count = 0
    for row in rows:
        encoded = json.dumps(row, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode()
        if len(payload) + bool(count) + len(encoded) + 2 > REFERENCE_LIMIT:
            continue
        if count:
            payload.extend(b",")
        payload.extend(encoded)
        count += 1
        if count == 65536:
            break
    return bytes(payload) + b"]}"


def _reference_grant(binding, request, payload, offset):
    lines = bytearray()
    stop = min(len(payload), offset + GRANT * CHUNK)
    for start in range(offset, stop, CHUNK):
        data = base64.b64encode(payload[start:start + CHUNK]).decode("ascii")
        msg = dict(t="referenceChunk127", peer=binding["peer"], session=binding["session"],
                   request=request, offset=start, total=len(payload), data=data)
        line = json.dumps(msg, separators=(",", ":")).encode() + b"\n"
        require(len(line) <= 4096)
        lines.extend(line)
    return lines, stop


class SavedReferences:
    """Capture before serialization (including stable IDs), publish only after success."""

    def __init__(self):
        self.origin = None
        self.ack = None
        self.objects = {}
        self.document = None
        self.pending = None

    def key(self, context, pair, path):
        return pair, context.scene.session_uid, path

    def prepare(self, context, pair, path):
        self.pending = None
        if not path or not pair or context.mode not in ("OBJECT", "EDIT_MESH"):
            return
        from . import snapshot
        key = self.key(context, pair, path)
        tracked = self.objects.copy() if self.origin == key else {}
        deleted = _destroyed_references(tracked, apply.bpy.data.objects)
        document = _reference_document(snapshot.reference_rows(context, REFERENCE_LIMIT, tracked), deleted)
        self.pending = (key, tracked, document)

    def commit(self, context, pair):
        pending, self.pending = self.pending, None
        if not pending or pending[0] != self.key(context, pair, apply.bpy.data.filepath):
            return False
        changed = self.origin != pending[0] or self.document != pending[2]
        self.origin, self.objects, self.document = pending
        return changed

    def capture_clean(self, context, pair):
        data = apply.bpy.data
        if self.origin == self.key(context, pair, data.filepath) or data.is_dirty or context.mode != "OBJECT":
            return
        self.prepare(context, pair, data.filepath)
        self.commit(context, pair)

    def current(self, context, pair):
        if self.origin == self.key(context, pair, apply.bpy.data.filepath):
            return self.document
        return _reference_document([])


def _reference_delta(previous, current):
    if previous is None:
        return current
    old = json.loads(previous)
    new = json.loads(current)
    def index(doc):
        groups = {}
        for row in doc["rows"]:
            groups.setdefault(row["object"], []).append(row)
        return groups
    before, after = index(old), index(new)
    retired = {item["object"]: item for item in old["deleted"]}
    # An instance is atomic. A changed child needs the other parts as well.
    return _reference_document((row for key, rows in after.items() if before.get(key) != rows for row in rows),
                               (item for item in new["deleted"] if retired.get(item["object"]) != item))


class Mirror:
    def __init__(self, pair, references=False, history=False):
        self.history = history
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
        self.references = references
        self.saved = SavedReferences()
        self.save_mode = False
        self.include_autosaves = False
        self.epoch = ""
        self.last_document = None
        self.notice_pending = False
        self.reference_objects = {}
        self.reference_file = None
        self.completed_request = 0
        self.reference_request = 0
        self.reference_cache = None

    def notify_saved(self, session):
        if self.save_mode and self.binding and self.reference_request:
            self.notice_pending = True
            self.flush_saved(session)

    def flush_saved(self, session):
        if not self.notice_pending or self.reference_cache or len(session.outgoing) > 65472:
            return
        self.notice_pending = False
        current = self.saved.current(apply.bpy.context, self.scope)
        if current != self.last_document and _reference_delta(self.last_document, current) != _reference_document([]):
            session.outgoing.extend(b'{"t":"saved1549"}\n')

    def close(self):
        self.save_mode = False
        self.notice_pending = False
        self.last_document = None
        self.reference_objects.clear()
        self.reference_file = None
        self.completed_request = 0
        self.reference_request = 0
        self.reference_cache = None
        self.overlay.clear()
        self.catalog.reset()
        self.binding = None

    def dispatch(self, session, target, msg, att):
        if msg.get("t") == "save1549":
            if self.references and not att and isinstance(msg.get("autosaves"), bool) and isinstance(msg.get("epoch", ""), str):
                self.epoch = msg.get("epoch", "")
                self.save_mode = True
                self.include_autosaves = msg["autosaves"]
            return
        if msg.get("t") == "savedAck1549":
            if (self.save_mode and self.epoch and not att and msg.get("request") == str(self.reference_request)
                    and self.completed_request == self.reference_request and self.last_document is not None):
                self.saved.ack = self.completed_key, self.last_document
            return
        # A delayed poll must never cancel an unrelated recovery transaction.
        if msg.get("t") == "referencePoll127":
            try:
                self._reference_poll(session, target, msg, att)
            except (KeyError, ReferenceError, RuntimeError, TypeError, ValueError):
                self.reference_cache = None
            return
        try:
            return self._dispatch(session, target, msg, att)
        except Exception:
            self.reference_cache = None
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
        if kind == "ll125_chunk" and msg.get("key") == "atlas":
            require(getattr(session, "paired_atlas", False))
            target.atlas_owner = lambda oid: self.check(target, oid)[1]
            return session.dispatch(target, msg, att)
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
                history = "history127" in msg
                prepare = msg.get("prepare127") is True
                require("prepare127" not in msg or (history and prepare))
                if history:
                    r = msg["revision126"]
                    require(self.history and msg["history127"] is True and kind == "mesh"
                            and r["op"] == ("preview" if prepare else "final") and msg.get("instanceMode") == "follow"
                            and msg.get("meshSource") == "mesh_" + r["object"]
                            and getattr(target, "catalog126", False))
                outcome = self.revision(target, msg, att)
                if outcome and history:
                    receipt = dict(self.binding, t="ll125_ack", feature="history127", v=1, version=1,
                                   owner=r["object"], revision=r["revision"],
                                   status="prepared" if prepare else "applied")
                    if outcome == "rejected":
                        receipt.update(status="rejected", phase="final")
                    elif prepare and msg.get("guard127") is True:
                        receipt["phase"] = "prepare"
                    line = json.dumps(receipt, separators=(",", ":")).encode() + b"\n"
                    require(len(session.outgoing) + len(line) <= 65536)
                    session.outgoing.extend(line)
            return
        require("session" not in msg and "peer" not in msg and kind != "delete")
        if kind == "sync":
            self.reference_cache = None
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

    def _reference_source(self, session, target, context):
        self.catalog.current(self, target, session)
        require(target.scene == context.scene and (self.save_mode or context.mode == "OBJECT" and apply.bpy.data.filepath))
        return context.scene, context.view_layer, apply.bpy.data.filepath, self.catalog.inventory

    def reference_rows(self, session, target, context):
        from . import snapshot
        self._reference_source(session, target, context)
        return snapshot.reference_rows(context, REFERENCE_LIMIT, self.reference_objects)

    def _reference_poll(self, session, target, msg, att):
        require(self.references and self.binding and not att and _scope(msg) == self.scope
                and set(msg) == {"t", "project", "branch", "scene", "peer", "session", "request", "offset"})
        session._check(msg)
        request, offset = number(msg["request"]), msg["offset"]
        require(type(offset) is int and 0 <= offset < REFERENCE_LIMIT)
        context = apply.bpy.context
        source = self._reference_source(session, target, context)
        if offset == 0:
            require(request > self.reference_request)
            self.reference_request = request
            self.reference_cache = None
            if self.save_mode:
                document = self.saved.current(context, self.scope)
                self.transfer_key = self.epoch, self.saved.origin
                ack = self.saved.ack
                baseline = ack[1] if ack and ack[0] == self.transfer_key else None
                payload = _reference_delta(baseline, document)
            else:
                origin = (source[0], source[2], self.binding["session"])
                if self.reference_file != origin:
                    self.reference_objects.clear()
                    self.reference_file = origin
                deleted = _destroyed_references(self.reference_objects, apply.bpy.data.objects)
                payload = _reference_document(self.reference_rows(session, target, context), deleted)
                require(source == self._reference_source(session, target, context))
        else:
            require(request == self.reference_request and self.reference_cache is not None)
            expected, original, payload = self.reference_cache
            require(source == original and offset == expected)
        lines, stop = _reference_grant(self.binding, msg["request"], payload, offset)
        require(len(session.outgoing) + len(lines) <= 65536)
        session.outgoing.extend(lines)
        if self.save_mode:
            if offset == 0:
                self.transfer_document = document
            if stop == len(payload):
                self.last_document = self.transfer_document
                self.completed_key = self.transfer_key
                self.completed_request = request
        self.reference_cache = (stop, source, payload) if stop < len(payload) else None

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
        if kind == "mesh" and obj.get("blendity_instance127") == "unlinked":
            record["state"] = "unlink"
            target.collection[PREFIX + str(oid)] = json.dumps(record)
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
        if record.get("state") == "unlink" and obj is not None and obj.get("blendity_instance127") == "unlinked":
            return
        require(record and record["state"] != "unlink")
        stamps = record.setdefault("stamps", {})
        prior, stage = stamps.get(component, [0, ""])
        guarded = msg.get("guard127") is True and msg.get("history127") is True and op == "final"
        if guarded and rev == prior and stage == "rejected":
            return "rejected"
        require(rev > prior or (rev == prior and stage == "preview" and op in ("final", "cancel")))
        require(rev > stamps.get("root", [0])[0])
        require(all(key == component or value[0] != rev for key, value in stamps.items()))
        if component == "root":
            require(not att and h["asset"] == "" and type(msg["id"]) is int and msg["id"] == oid
                    and (msg["t"], op) in (("delete", "delete"), ("restore126", "restore"))
                    and all(rev > value[0] for value in stamps.values()))
            if op == "delete":
                require(record["state"] == "live")
                if obj is not None:
                    require(not obj.get("blendity_override") and not obj.library)
                    record["hidden"] = [obj.hide_viewport, obj.hide_render]
                    if obj.type == "MESH" and getattr(target, "catalog126", False) and obj.get("blendity_source127"):
                        apply.optional_module("managed_geometry").archive(target, obj)
                    elif obj.type == "MESH":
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
            self.overlay.drop(oid)
            if op == "delete":
                self.catalog.seen.discard(oid)
            else:
                self.catalog.seen.add(oid)
            self.catalog.receipt = self.catalog.pending = None
        else:
            if guarded and component == "mesh" and h["asset"] == "" and msg.get("id") == oid:
                # Validate again before target.apply. A failure after that call
                # starts cannot safely be reported as a definite non-application.
                try:
                    require(obj is not None and obj.type == "MESH" and record["state"] == "live")
                    md = apply.MeshData(att, msg["verts"])
                    require(not obj.data.shape_keys and not apply._validate_rig(md, msg))
                    apply._validate_mesh_slots(md, target.slots.get(oid))
                    geometry = apply.optional_module("managed_geometry")
                    require(obj in geometry._followers(target, msg["meshSource"]))
                except (ValueError, TypeError, KeyError, ReferenceError, AttributeError, RuntimeError):
                    stamps[component] = [rev, "rejected"]
                    target.collection[PREFIX + str(oid)] = json.dumps(record)
                    return "rejected"
            managed = msg["t"] == "mesh" and "meshSource" in msg and getattr(target, "catalog126", False)
            if managed:
                apply.optional_module("managed_geometry").route(msg)
                require(obj is not None and obj.type == "MESH")
            require(record["state"] == "live" and obj is not None and (managed or apply._editable_mesh_slots(obj))
                    and op in ("preview", "final", "cancel"))
            if msg["t"] == "mesh":
                require(component == "mesh" and h["asset"] == "" and type(msg["id"]) is int and msg["id"] == oid)
            else:
                require(msg["t"] == "texture")
                require("import_mode" not in msg or op == "final")
                texture_binding(target, oid, msg, h)
            if msg.get("prepare127") is True:
                require(managed and op == "preview" and rev > prior)
                md = apply.MeshData(att, msg["verts"])
                require(not apply._validate_rig(md, msg) and not obj.data.shape_keys)
                apply._validate_mesh_slots(md, target.slots.get(oid))
                geometry = apply.optional_module("managed_geometry")
                require(obj in geometry._followers(target, msg["meshSource"]))
                return True
            if op == "preview":
                self.overlay.show(target, oid, component, msg, att)
            else:
                if op == "final":
                    clean = {k: v for k, v in msg.items() if k not in ("revision126", "peer", "session")}
                    target.apply(clean, att)
                    if managed and obj.get("blendity_instance127") == "unlinked":
                        record["state"] = "unlink"
                self.overlay.drop(oid, component)
        stamps[component] = [rev, op]
        target.collection[PREFIX + str(oid)] = json.dumps(record)
        return record["state"] == "live"
