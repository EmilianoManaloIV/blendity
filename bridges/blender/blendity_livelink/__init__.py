# SPDX-License-Identifier: GPL-2.0-or-later
"""Blendity Live Link for Blender (tasks 0173, 0275): connects to Blendity's Live Link (docs/LIVELINK.md) and keeps a
collection of this scene in step with the scene open in Blendity - objects, hierarchy, meshes (and vertices as they
move), materials, lights, cameras, poses. One way: Blendity is the source.

It connects by itself: while Blendity's Live Link listens it writes ~/.blendity/livelink.json, and with Auto Connect on
(the add-on's preferences; on by default) the add-on reads it every 2 seconds while not connected, connects, and after
Blendity closes or restarts waits for it again. View3D > Sidebar (N) > Blendity shows the state; Connect / Disconnect
and a port in the preferences stay for a manual link."""

bl_info = {
    "name": "Blendity Live Link",
    "author": "Blendity",
    "version": (1, 2, 7),
    "blender": (4, 2, 0),
    "location": "View3D > Sidebar > Blendity",
    "description": "Follow the scene open in Blendity live (blendity-livelink/1)",
    "category": "Import-Export",
}

import errno
import json
import select
import socket
import time
import uuid

import bpy

from . import apply as _apply
from . import vg124, sync126
from . import discovery as _discovery
from . import snapshot as _snapshot
from . import stream as _stream

WATCH_INTERVAL = 2.0
CONNECT_SECONDS = 1.5
_IN_PROGRESS = {0, errno.EINPROGRESS, errno.EWOULDBLOCK, getattr(errno, "WSAEWOULDBLOCK", 10035)}


class _Import:
    """Count applied owners in one snapshot. The end of the owner list can precede the GLBs."""

    def __init__(self, initial):
        self.initial = initial
        self.owners = set()
        self.meshes = set()
        self.expected = None
        self.listed = False
        self.failed = False
        self.last_operator = None
        self.active_until = 0.0

    def record(self, msg, target):
        kind = msg["t"]
        if kind == "object":
            oid = msg["id"]
            if self.listed and oid not in self.owners:
                self.expected = None
                self.initial = False
            self.owners.add(oid)
            if msg.get("kind") != "mesh":
                self.meshes.discard(oid)
        elif kind == "sync_end":
            self.listed = True
            count = msg.get("baseMeshes")
            if type(count) is int and 0 <= count <= len(self.owners):
                self.expected = count
            else:
                self.initial = False
                self.failed |= "baseMeshes" in msg
        elif kind == "mesh" and msg.get("level", 0) == 0:
            if msg.get("prepare127") or msg.get("revision126", {}).get("op") in ("preview", "cancel"):
                return
            oid = msg.get("id")
            if oid in self.owners and target.applied_mesh == oid:
                self.meshes.add(oid)
            else:
                self.failed = True
                self.initial = False
        elif kind in ("delete", "restore126"):
            self.owners.discard(msg.get("id"))
            self.meshes.discard(msg.get("id"))
            self.expected = None
            self.initial = False
        if self.expected is not None and len(self.meshes) >= self.expected:
            self.initial = False
            self.failed |= len(self.meshes) > self.expected

    def labels(self, target, session):
        count = len(self.meshes)
        if self.expected is None:
            yield f"Meshes applied {count}"
        else:
            yield f"Meshes applied {count}/{self.expected}"
        if self.failed:
            yield "Some updates skipped or rejected"
        if not self.listed:
            yield "Registering objects"
        elif (session.jobs or target.pending_skins or target.volumes.pending
              or getattr(target, "catalog_due126", None)):
            yield "Finishing assets"
        elif self.expected is not None and count < self.expected:
            yield "Waiting for meshes"

    def busy(self, context, now):
        window = context.window
        operators = context.window_manager.operators
        last = operators[-1].as_pointer() if operators else None
        if last != self.last_operator:
            self.last_operator = last
            self.active_until = now + 0.25
        return (now < self.active_until or bool(getattr(window, "modal_operators", ()))
                or bool(getattr(context.screen, "is_animation_playing", False)))


class _Link:
    """Apply socket messages in bounded main-thread slices, leaving unread bytes in the socket."""

    BUDGET = 0.02
    INTERVAL = 1.0 / 60.0

    def __init__(self):
        self.saved = sync126.SavedReferences()
        self.session = None
        self.mirror126 = None
        self.modules = []
        self.destination = None
        self.endpoint = None
        self.sock = None
        self.stream = _stream.Stream()
        self.applier = None
        self.status = "Not connected"
        self.messages = 0
        self.progress = None
        self.scene_name = ""
        self.resume = None
        self.held = False  # Disconnect pressed: no auto-connect until Connect
        self.pending = None  # a connection under way: (socket, port, scene, deadline)

    def connect(self, port, scene_name=""):
        """Starts connecting to `port`: never waited for here (Blender's frame goes on), finish_pending sees it through."""
        self.disconnect(self.status)
        self.destination = bpy.context.scene
        self.endpoint = (port, scene_name)
        self.modules = [_apply.optional_module(name) for name in (
            "bulk", "mesh_assets", "surfaces", "photometry", "lightmaps", "native_bake",
            "look", "compare_capture", "snapshot", "vg124", "volume_preview")]
        handlers = {}
        for module in self.modules:
            for key, entry in getattr(module, "LL125_HANDLERS", {}).items():
                if key in handlers or hasattr(_apply.Applier, "on_" + key):
                    raise ValueError("Conflicting Live Link handler " + key)
                handlers[key] = entry
        peer = "blender-" + uuid.uuid4().hex
        self.session = _stream.Session(peer, handlers)
        features = {key: entry[0] for key, entry in handlers.items()}
        if "atlas" in handlers:
            features["bake127"] = 1
        features["transport"] = 1
        features["ack"] = 1
        photometry = _apply.optional_module("photometry")
        if photometry:
            features.update(photometry.offer_features(handlers))
        pair = _pair()
        app = "Blender %s" % bpy.app.version_string
        if pair:
            try:
                self.hello = sync126.hello(app, peer, pair, "atlas" in handlers)
            except ValueError as error:
                self.status = str(error)
                return False
            self.session.paired_atlas = b",bake127=1" in self.hello
            self.mirror126 = sync126.Mirror(pair, references=b",references127=1" in self.hello,
                                             history=b",history127=1" in self.hello)
            self.mirror126.saved = self.saved
            if self.mirror126.references:
                self.saved.capture_clean(bpy.context, self.mirror126.scope)
        else:
            try:
                self.hello = _discovery.hello(app, peer, features)
            except ValueError:
                features.pop("bake127", None)
                self.hello = _discovery.hello(app, peer, features)
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.setblocking(False)
        err = s.connect_ex(("127.0.0.1", port))
        if err not in _IN_PROGRESS:
            s.close()
            self.status = "Couldn't connect to 127.0.0.1:%d (%s). Start Live Link in Blendity first." % (port, errno.errorcode.get(err, err))
            return False
        self.pending = (s, port, scene_name, time.perf_counter() + CONNECT_SECONDS)
        self.status = "Connecting to 127.0.0.1:%d..." % port
        if not bpy.app.timers.is_registered(_tick):
            bpy.app.timers.register(_tick, first_interval=0.0, persistent=True)
        return True

    def finish_pending(self):
        """A connection under way: connected (the hello sent, the session begun), refused, out of time, or not yet."""
        if self.pending is None:
            return
        s, port, scene_name, deadline = self.pending
        _, writable, failed = select.select([], [s], [s], 0)
        if not writable and not failed:
            if time.perf_counter() < deadline:
                return
            err = errno.ETIMEDOUT
        else:
            err = s.getsockopt(socket.SOL_SOCKET, socket.SO_ERROR)
        self.pending = None
        if err == 0:
            try:
                s.sendall(self.hello)
            except OSError as e:
                err = e.errno or -1
        if err != 0:
            s.close()
            self.status = ("Waiting for Blendity... (port %d not answering)" % port if auto_connect() else
                           "Couldn't connect to 127.0.0.1:%d. Start Live Link in Blendity first." % port)
            return
        self.sock = s
        self.stream = _stream.Stream()
        self.messages = 0
        self.scene_name = scene_name
        self.held = False
        self.status = "Connected to Blendity (%s)" % scene_name if scene_name else "Connected to 127.0.0.1:%d" % port

    def disconnect(self, why="Not connected"):
        self.resume = None
        self.progress = None
        if self.mirror126:
            self.mirror126.close()
            self.mirror126 = None
        previous, self.applier = self.applier, None
        self.session = self.destination = None
        self.stream = _stream.Stream()
        for s in (self.sock, self.pending[0] if self.pending else None):
            if s is None:
                continue
            try:
                s.close()
            except OSError:
                pass
        self.sock = None
        self.pending = None
        self.status = why
        if previous is not None:
            try:
                previous.volumes.reset()
                previous.restore_look()
                self.reset_handlers(previous)
                previous.binding = {}
            except ReferenceError:
                pass  # The destination scene was removed.

    def reset_handlers(self, target):
        for module in self.modules:
            reset = getattr(module, "reset125", None)
            if reset:
                reset(target)

    def _read(self):
        """More bytes into the stream: True when some came, False when none are waiting, None when Blendity closed."""
        try:
            data = self.sock.recv(1 << 20)
        except BlockingIOError:
            return False
        except OSError:
            return None
        if not data:
            return None
        self.stream.feed(data)
        return True

    def tick(self):
        if self.pending is not None:
            self.finish_pending()
            return self.INTERVAL if self.pending is not None or self.sock is not None else None
        if self.sock is None:
            return None
        if self.destination != bpy.context.scene:
            self.disconnect("Scene changed. Reconnect to follow here.")
            return None
        if self.mirror126:
            if _pair() != "/".join(self.mirror126.scope):
                self.disconnect("Project pairing changed")
                return None
            catalog = self.mirror126.catalog
            if catalog.pending:
                catalog.current(self.mirror126, self.applier, self.session)
                oid = int(catalog.pending["owner"])
                record, obj = self.mirror126.check(self.applier, oid)
                if obj is not None or not catalog.removed(oid, record):
                    self.disconnect("Local removal changed. Reconnect to refresh.")
                    return None
        if not self.session.flush(self.sock):
            return self.INTERVAL
        # Leave both complete and partial frames in place. TCP backpressure
        # keeps Edit Mode from growing an unbounded Python message queue.
        if bpy.context.mode != "OBJECT":
            self.status = "Paused until Object Mode"
            return self.INTERVAL
        if self.applier is None:
            pair = "/".join(self.mirror126.scope) if self.mirror126 else ""
            self.applier = _apply.Applier(self.destination, pair)
        mirror = self.applier.collection
        try:
            owned = mirror.users == 1 and self.destination.collection.children.get(mirror.name) == mirror
        except ReferenceError:
            owned = False
        if not owned:
            self.disconnect("Mirror moved or shared. Reconnect to create a scene-local mirror.")
            return None
        if self.mirror126:
            self.mirror126.flush_saved(self.session)
            self.mirror126.tick(self.applier)
            catalog = self.mirror126.catalog
            catalog.refresh(self.mirror126, self.applier, self.session)
            if self.mirror126.reconnect:
                endpoint = self.endpoint
                self.disconnect("Requesting a fresh project snapshot")
                self.resume = endpoint
                return None
        if self.status.startswith("Paused"):
            self.status = "Connected to Blendity"
        start = time.perf_counter()
        budget = self.BUDGET
        got_work = False
        if self.progress and self.progress.initial and self.progress.busy(bpy.context, start):
            budget = 0.004
        while time.perf_counter() - start < budget:
            m = self.stream.next_message()
            if m is not None:
                msg, att = m
                got_work = True
                self.applier.applied_mesh = None
                had_binding = bool(self.session.binding)
                try:
                    if self.mirror126:
                        result = self.mirror126.dispatch(self.session, self.applier, msg, att)
                    else:
                        result = self.session.dispatch(self.applier, msg, att, self.reset_handlers)
                    if result is not None and msg.get("feature", msg["t"]) == "edits":
                        self.applier.status125 = "Use Propose Transform to submit a selected change."
                except ValueError as error:
                    if not self.mirror126 and "session" not in msg and not msg["t"].startswith("ll125"):
                        raise
                    if self.mirror126 and msg["t"] in ("sync126", "ll125", "inventory126"):
                        self.disconnect(str(error))
                        return None
                    self.applier.status125 = str(error)
                    if self.progress:
                        self.progress.failed = True
                        self.progress.initial = False
                        # A rejected update leaves the last successful mesh on screen.
                else:
                    if msg["t"] == "ll125" and had_binding and self.progress:
                        self.progress = _Import(False)
                    if msg["t"] == "sync" and self.applier.seen is not None:
                        self.progress = _Import(self.progress is None)
                    if self.progress and (not self.mirror126 or self.mirror126.snapshot):
                        self.progress.record(msg, self.applier)
                        if result is False or result == "rejected":
                            self.progress.failed = True
                            self.progress.initial = False
                self.messages += 1
                if not self.session.flush(self.sock):
                    return self.INTERVAL
                continue
            got = self._read()
            if got is None:
                self.disconnect("Blendity closed the connection - waiting for it again" if auto_connect() else "Blendity closed the connection")
                return None
            if not got:
                break  # (nothing more for now)
        self.applier.flush_skins()  # (review 378: skins that waited for Object Mode)
        # Only shorten the idle interval while the initial import has work left.
        if self.progress and self.progress.initial and budget == self.BUDGET and got_work:
            return self.INTERVAL / 4
        return self.INTERVAL


LINK = _Link()


def _prefs():
    addon = bpy.context.preferences.addons.get(__package__)
    return addon.preferences if addon is not None else None


def _pair():
    return getattr(_prefs(), "pair126", "").strip()


def auto_connect():
    if _pair():
        return False
    p = _prefs()
    return True if p is None else p.auto_connect


def _manual_port():
    p = _prefs()
    return p.port if p is not None else 0


def try_auto_connect():
    """One look at the discovery file (or the typed port): connected, or why not in LINK.status. Never waits: a
    connection starts here and finishes on later ticks."""
    if LINK.resume and not LINK.held:
        LINK.connect(*LINK.resume)
        return False
    if LINK.pending is not None:
        LINK.finish_pending()
        return LINK.sock is not None
    if LINK.sock is not None or LINK.held or not auto_connect():
        return LINK.sock is not None
    info = _discovery.read()
    port = _manual_port() or info.get("port", 0)
    if not port:
        LINK.status = "Waiting for Blendity... (start it, or Window > Live Link > Start)"
        return False
    if not LINK.connect(port, info.get("scene", "")):
        LINK.status = "Waiting for Blendity... (port %d not answering)" % port
    return False


def _tick():
    try:
        return LINK.tick()
    except Exception as e:  # (a bad message must not leave a dead timer behind with the socket open)
        LINK.disconnect("Stopped: %s" % e)
        raise


def _watch():
    """Every 2 s while not connected: Blendity found through its discovery file, again after it closed or restarted."""
    try:
        try_auto_connect()
    except Exception as e:  # (the watcher keeps going: a broken file is a failed try)
        LINK.status = "Waiting for Blendity... (%s)" % e
    return WATCH_INTERVAL


class BLENDITY_LivelinkPreferences(bpy.types.AddonPreferences):
    bl_idname = __package__

    pair126: bpy.props.StringProperty(
        name="Project pairing", default="", description="Project/branch/scene from Blendity. Blank uses legacy sync")
    auto_connect: bpy.props.BoolProperty(
        name="Auto Connect", default=True,
        description="Connect by itself whenever Blendity's Live Link is running (it writes ~/.blendity/livelink.json)")
    port: bpy.props.IntProperty(
        name="Port", default=0, min=0, max=65535,
        description="0: the port Blendity's discovery file names. Another: always this one")

    def draw(self, context):
        col = self.layout.column()
        col.prop(self, "auto_connect")
        col.prop(self, "port")
        col.prop(self, "pair126")
        col.label(text="Discovery file: %s" % _discovery.path())


class BLENDITY_OT_connect(bpy.types.Operator):
    bl_idname = "blendity.livelink_connect"
    bl_label = "Connect"
    bl_description = "Connect to Blendity's Live Link on this computer"

    def execute(self, context):
        info = _discovery.read()
        port = _manual_port() or info.get("port", 0) or context.scene.blendity_livelink_port
        if not LINK.connect(port, info.get("scene", "")):
            self.report({"WARNING"}, LINK.status)
            return {"CANCELLED"}
        return {"FINISHED"}


class BLENDITY_OT_disconnect(bpy.types.Operator):
    bl_idname = "blendity.livelink_disconnect"
    bl_label = "Disconnect"
    bl_description = "Stop following Blendity (the objects stay; Connect starts again)"

    def execute(self, context):
        LINK.disconnect("Disconnected (Connect to follow Blendity again)")
        LINK.held = True
        return {"FINISHED"}


class BLENDITY_OT_send(bpy.types.Operator):
    bl_idname = "blendity.send_to_blendity"
    bl_label = "Send to Blendity"
    bl_description = ("This scene (or the selection) to Blendity as a snapshot: meshes, rigs, shape keys, actions, materials, "
                      "lights, cameras and custom properties. Blendity imports it as one Undo step (round 374)")

    selected_only: bpy.props.BoolProperty(name="Selected Only", default=False)

    def execute(self, context):
        folder = _snapshot.inbox()
        if not folder:
            self.report({"WARNING"}, "Blendity's Live Link isn't running: start it in Blendity (Window > Live Link) and send again")
            return {"CANCELLED"}
        name = bpy.path.display_name_from_filepath(bpy.data.filepath) or "Blender Scene"
        try:
            _snapshot.write(folder, name, self.selected_only)
        except Exception as e:  # (the exporter's errors, a full disk: said, not raised into Blender's UI)
            self.report({"ERROR"}, "Send to Blendity: %s" % e)
            return {"CANCELLED"}
        self.report({"INFO"}, "Sent to Blendity: %s" % name)
        return {"FINISHED"}


class BLENDITY_OT_propose_transform(bpy.types.Operator):
    bl_idname = "blendity.propose_transform"
    bl_label = "Propose Transform"
    bl_description = "Send the active object's local transform change for source review"

    def execute(self, context):
        if LINK.applier is None:
            return {"CANCELLED"}
        try:
            _snapshot.propose_transform(LINK.applier, LINK.session, context.active_object)
        except (TypeError, ValueError, ReferenceError) as error:
            self.report({"WARNING"}, str(error))
            return {"CANCELLED"}
        return {"FINISHED"}


class BLENDITY_OT_missing(bpy.types.Operator):
    bl_idname = "blendity.missing_owner"
    bl_label = "Resolve missing object"
    owner: bpy.props.StringProperty()
    choice: bpy.props.StringProperty()

    def execute(self, context):
        mirror = LINK.mirror126
        if not mirror or context.scene != LINK.destination:
            return {"CANCELLED"}
        if _pair() != "/".join(mirror.scope) or LINK.session.binding != mirror.binding:
            return {"CANCELLED"}
        mirror.catalog.cancel(LINK.session)
        try:
            mirror.resolve(LINK.applier, int(self.owner), self.choice)
        except ValueError as error:
            self.report({"WARNING"}, str(error))
            return {"CANCELLED"}
        return {"FINISHED"}


class BLENDITY_OT_catalog(bpy.types.Operator):
    bl_idname = "blendity.catalog_action"
    bl_label = "Confirm Blender recovery action"
    action: bpy.props.StringProperty()
    key: bpy.props.StringProperty()
    ticket: bpy.props.StringProperty()

    def invoke(self, context, event):
        if self.action in ("reverse", "expire", "automatic"):
            self.confirmed = self.ticket, self.action, self.key
            message = (f"I removed object {self.key}. Request deletion in Blendity?"
                       if self.action == "reverse" else
                       "Permanently delete this mesh? Confirm no other file uses it.")
            if self.action == "automatic":
                message = f"I removed object {self.key}. Apply automatic restore?"
            return context.window_manager.invoke_confirm(self, event, message=message)
        return self.execute(context)

    def execute(self, context):
        mirror = LINK.mirror126
        if (not mirror or not mirror.binding or context.scene != LINK.destination or context.mode != "OBJECT"
                or _pair() != "/".join(mirror.scope) or not LINK.sock
                or self.ticket != json.dumps(mirror.catalog.receipt)):
            return {"CANCELLED"}
        if self.action in ("reverse", "expire", "automatic") and getattr(self, "confirmed", None) != (
                self.ticket, self.action, self.key):
            return {"CANCELLED"}
        self.confirmed = None
        catalog = mirror.catalog
        try:
            if self.action in ("reverse", "automatic"):
                catalog.request(mirror, LINK.applier, LINK.session, int(self.key), self.action == "automatic")
            elif self.action == "cancel":
                catalog.cancel(LINK.session)
            elif self.action in ("restore", "expire"):
                catalog.resolve(mirror, LINK.applier, LINK.session, self.key, self.action == "expire")
            else:
                return {"CANCELLED"}
        except (ValueError, KeyError, RuntimeError, ReferenceError) as error:
            self.report({"WARNING"}, str(error))
            return {"CANCELLED"}
        return {"FINISHED"}


def _catalog_controls(col, mirror):
    catalog = mirror.catalog
    if not catalog.receipt:
        return

    def button(row, text, action, key=""):
        op = row.operator(BLENDITY_OT_catalog.bl_idname, text=text)
        op.ticket, op.action, op.key = json.dumps(catalog.receipt), action, key

    if catalog.pending:
        col.label(text="Awaiting confirmation in Blendity")
        button(col, "Cancel request", "cancel")
    elif mirror.mode in ("automatic", "two_way") and mirror.missing:
        oid = min(mirror.missing)
        if oid in catalog.live and mirror.mode == "automatic":
            button(col, f"Confirm removal of {oid} for auto restore", "automatic", str(oid))
        elif oid in catalog.live:
            button(col, f"I removed {oid} — request source deletion", "reverse", str(oid))
    if catalog.recovery:
        col.label(text=f"Recovery / Meshes ({catalog.days} days)")
        for key, (name, at) in catalog.recovery.items():
            col.label(text=name)
            row = col.row()
            button(row, "Keep in Meshes", "restore", key)
            if time.time() >= at + catalog.days * 86400:
                button(row, "Permanently delete", "expire", key)


class BLENDITY_PT_livelink(bpy.types.Panel):
    bl_label = "Live Link"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Blendity"

    def draw(self, context):
        col = self.layout.column()
        p = _prefs()
        if p is not None:
            col.prop(p, "auto_connect")
        if LINK.sock is None and LINK.pending is None:
            if p is not None:
                col.prop(p, "pair126")
            col.operator(BLENDITY_OT_connect.bl_idname, icon="LINKED")
        else:
            col.operator(BLENDITY_OT_disconnect.bl_idname, icon="UNLINKED")
        col.label(text=LINK.status)
        mirror = LINK.mirror126
        if mirror and mirror.binding:
            _catalog_controls(col, mirror)
        if mirror and mirror.binding and mirror.missing:
            oid = min(mirror.missing)
            col.label(text=f"Linked object {oid} missing")
            if mirror.mode == "two_way":
                col.label(text="Confirm source changes in Blendity")
            row = col.row()
            for choice in ("restore", "unlink"):
                op = row.operator(BLENDITY_OT_missing.bl_idname, text=choice.title())
                op.owner, op.choice = str(oid), choice
        row = col.row(align=True)
        row.operator(BLENDITY_OT_send.bl_idname, icon="EXPORT").selected_only = False
        row.operator(BLENDITY_OT_send.bl_idname, text="Selected", icon="RESTRICT_SELECT_OFF").selected_only = True
        if LINK.applier is not None:
            if getattr(LINK.applier, "transform_bases", None):
                col.operator(BLENDITY_OT_propose_transform.bl_idname)
            if LINK.applier.status125:
                status = LINK.applier.status125
                col.label(text="Session connected" if status == "Ready" else status)
            col.label(text="%d messages, %d objects" % (LINK.messages, len(LINK.applier.objects)))
            if LINK.progress:
                for label in LINK.progress.labels(LINK.applier, LINK.session):
                    col.label(text=label)
            if LINK.applier.playing:
                col.label(text="Blendity is in Play mode", icon="PLAY")


@bpy.app.handlers.persistent
def _on_load_pre(*_):
    """Another file is opening: the objects the link held belong to the old one (the watcher connects the new one)."""
    LINK.saved = sync126.SavedReferences()
    LINK.disconnect("Disconnected: another file was opened")
    LINK.applier = None  # The next Connect must not restore the old scene after Blender frees it.


@bpy.app.handlers.persistent
def _before_history(*_):
    # Undo can invalidate every RNA handle even when the scene name stays.
    if LINK.sock or LINK.pending:
        endpoint = LINK.endpoint
        LINK.disconnect("Refreshing after history change")
        LINK.resume = endpoint


class BLENDITY_PT_volume_groups(bpy.types.Panel):
    bl_label = "Blendity Volume Groups"
    bl_space_type = "PROPERTIES"
    bl_region_type = "WINDOW"
    bl_context = "object"
    bl_options = {"DEFAULT_CLOSED"}

    @classmethod
    def poll(cls, context):
        return context.object is not None and vg124.KEY in context.object

    def draw(self, context):
        self.layout.label(text="Metadata only (no gameplay)")
        try:
            record = json.loads(context.object[vg124.KEY])
            if record["version"] != 1:
                raise ValueError()
            for group in record["groups"]:
                box = self.layout.box()
                state = "" if group["enabled"] else " (disabled)"
                box.label(text=f'#{group["group"]} {group["name"]}{state}')
                effects = {e["id"]: e for e in group["effects"]}
                for key in group["profiles"]:
                    effect = effects.get(key)
                    detail = f'{effect["purpose"]} / {effect["key"]}' if effect else "unresolved"
                    box.label(text=f"Profile {key}  {detail}")
                for item in group["members"]:
                    state = "" if item["enabled"] else " (disabled)"
                    kind = "part " + item["part"] if item["shape"] == "part" else item["shape"]
                    box.label(text=f'Member {item["id"]}  {kind}{state}')
        except (KeyError, ValueError, TypeError, RecursionError):
            self.layout.label(text="Unreadable volume metadata", icon="ERROR")


_classes = (BLENDITY_OT_catalog, BLENDITY_OT_missing, BLENDITY_OT_propose_transform, BLENDITY_PT_volume_groups, BLENDITY_LivelinkPreferences, BLENDITY_OT_connect, BLENDITY_OT_disconnect, BLENDITY_OT_send, BLENDITY_PT_livelink)


@bpy.app.handlers.persistent
def _save_pre(filepath, *_):
    LINK.saved.pending = None
    pair = _pair()
    if not pair:
        return
    scope = tuple(pair.split("/"))
    if LINK.mirror126:
        if not LINK.mirror126.save_mode or LINK.mirror126.scope != scope or LINK.destination != bpy.context.scene:
            return
    elif not LINK.saved.origin or LINK.saved.origin[:2] != (scope, bpy.context.scene.session_uid):
        return
    LINK.saved.prepare(bpy.context, scope, filepath)


@bpy.app.handlers.persistent
def _save_post(*_):
    scope = tuple(_pair().split("/"))
    if (LINK.saved.commit(bpy.context, scope) and LINK.mirror126 and
            LINK.mirror126.scope == scope and LINK.destination == bpy.context.scene):
        LINK.mirror126.notify_saved(LINK.session)


def register():
    bpy.types.Scene.blendity_livelink_port = bpy.props.IntProperty(name="Port", default=40100, min=1, max=65535)
    for c in _classes:
        bpy.utils.register_class(c)
    for handlers in (bpy.app.handlers.undo_pre, bpy.app.handlers.redo_pre):
        handlers.append(_before_history)
    bpy.app.handlers.load_pre.append(_on_load_pre)
    bpy.app.handlers.save_pre.append(_save_pre)
    bpy.app.handlers.save_post.append(_save_post)
    if not bpy.app.timers.is_registered(_watch):
        bpy.app.timers.register(_watch, first_interval=1.0, persistent=True)


def unregister():
    LINK.disconnect()
    for handlers in (bpy.app.handlers.undo_pre, bpy.app.handlers.redo_pre):
        if _before_history in handlers:
            handlers.remove(_before_history)
    if _on_load_pre in bpy.app.handlers.load_pre:
        bpy.app.handlers.load_pre.remove(_on_load_pre)
    for handlers, callback in ((bpy.app.handlers.save_pre, _save_pre), (bpy.app.handlers.save_post, _save_post)):
        if callback in handlers:
            handlers.remove(callback)
    for t in (_tick, _watch):
        if bpy.app.timers.is_registered(t):
            bpy.app.timers.unregister(t)
    for c in reversed(_classes):
        bpy.utils.unregister_class(c)
    del bpy.types.Scene.blendity_livelink_port
