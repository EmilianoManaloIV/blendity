# SPDX-License-Identifier: GPL-2.0-or-later
"""Only run via run.py in a new background Blender."""
import json
from pathlib import Path
import sys
import time
from types import SimpleNamespace

import bpy

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[4]
sys.path[:0] = [str(HERE), str(REPO / "bridges/blender"), str(REPO / "tests/artist126/blender")]
from run import FLAG, check_inventory, read, require, write
import blendity_livelink as bridge
from blendity_livelink import LINK, apply, catalog126 as cat, sync126 as sync
from scene_fixture import OBJECT, MESH, room_glb


def live(root):
    info = read(root / "sender/connect.json")
    require(info["mode"] == "protect" and info["pair126"] ==
            "/".join(info[k] for k in ("project", "branch", "scene")), "unexpected sender")
    bridge._pair = lambda: info["pair126"]
    require(LINK.connect(info["port"]), LINK.status)
    sent = bytearray()
    session = LINK.session
    flush = session.flush

    def observe(sock):
        before = bytes(session.outgoing)
        result = flush(sock)
        sent.extend(before[:len(before) - len(session.outgoing)])
        return result

    session.flush = observe
    dispatch = LINK.mirror126.dispatch

    def protected(session, target, msg, att):
        if msg["t"] in ("delete", "restore126") or (msg["t"] == "sync126" and msg.get("mode") != "protect"):
            raise RuntimeError("unexpected operation in inventory-only trial")
        return dispatch(session, target, msg, att)

    LINK.mirror126.dispatch = protected
    try:
        deadline = time.monotonic() + 110
        while time.monotonic() < deadline:
            LINK.tick()
            time.sleep(.01)
            if LINK.pending:
                continue
            require(LINK.sock is not None, LINK.status)
            mirror = LINK.mirror126
            if not mirror.catalog.receipt:
                continue
            target = LINK.applier
            mirror.catalog.current(mirror, target, LINK.session)
            require(mirror.mode == "protect" and mirror.catalog.days == 7, "wrong policy")
            while LINK.session.outgoing and time.monotonic() < deadline:
                LINK.session.flush(LINK.sock)
                time.sleep(.01)
            require(not LINK.session.outgoing, "ready not flushed")
            require(sent.endswith(b"\n"), "unterminated live receipt")
            lines = [json.loads(line) for line in sent.splitlines()]
            ready, = [line for line in lines if line.get("t") == "catalog126"]
            require(ready == dict(mirror.catalog.receipt, action="ready"), "ready mismatch")
            objects = {str(k): dict(name=o.name, parent=int(o.parent["blendity_id"]) if o.parent else 0)
                       for k, o in target.objects.items()}
            check_inventory(objects, 0)
            require(set(mirror.catalog.live) == set(target.objects), "native inventory incomplete")
            return dict(run=info["run"], objects=objects, ready=ready,
                        inventory=[str(i) for i in sorted(mirror.sources)])
        raise RuntimeError("no live inventory")
    finally:
        LINK.disconnect()


SCOPE = dict(project="p", branch="b", scene="s")
PAIR = "p/b/s"


class Trial:
    def __init__(self, epoch, mode="protect"):
        self.target = apply.Applier(bpy.context.scene, PAIR)
        self.mirror = sync.Mirror(PAIR)
        self.session = bridge._stream.Session("blender-a", {})
        self.peer = dict(peer="blender-a", session=f"socket-{epoch}")
        self.mode = mode
        self.send(dict(t="ll125", v=1, ready=True, scene="s", **self.peer))
        self.send(dict(t="sync126", mode=mode, **SCOPE, **self.peer))

    def send(self, msg, data=b""):
        self.mirror.dispatch(self.session, self.target, msg, data)

    def mesh(self, rev):
        header = dict(type="revision126", object="17", component="mesh", asset="", op="final",
                      revision=str(rev), **SCOPE)
        self.send(dict(MESH, revision126=header, **self.peer), room_glb(x=rev / 8))

    def inventory(self, rev):
        self.send(dict(t="inventory126", catalog126=1, retention_days=7, revision=str(rev),
                       mode=self.mode, objects=["17"], **SCOPE, **self.peer))
        catalog = self.mirror.catalog
        catalog.current(self.mirror, self.target, self.session)
        require(catalog.days == 7 and json.loads(self.target.collection[sync.INVENTORY]) == [rev, [17]],
                "local inventory")

    def snapshot(self, rev, mesh=True):
        self.send(dict(t="sync"))
        self.send(OBJECT)
        self.send(dict(t="sync_end"))
        if mesh:
            self.mesh(rev)
        self.inventory(rev)


def reload_trial(root, name, trial):
    col = trial.target.collection
    keys = (cat.DEST, cat.INDEX, sync.INVENTORY, sync.PREFIX + "17", sync.PAIR)
    before = [col[k] for k in keys]
    path = root / (name + ".blend")
    require(not path.exists() and not path.is_symlink(), "refuse overwrite")
    require(bpy.ops.wm.save_as_mainfile(filepath=str(path)) == {"FINISHED"}, "save failed")
    require(bpy.ops.wm.open_mainfile(filepath=str(path), load_ui=False, use_scripts=False) == {"FINISHED"}
            and Path(bpy.data.filepath).samefile(path), "reload failed")
    target = apply.Applier(bpy.context.scene, PAIR)
    require(before == [target.collection[k] for k in keys], "catalog changed across reopen")
    return target


def recovery(root):
    trial = Trial(1)
    trial.snapshot(10)
    col = trial.target.collection
    previous = col[cat.INDEX]
    pending = trial.target._get(17).data
    trial.mesh(11)
    require(pending.use_fake_user and json.loads(pending[cat.TAG])["state"] == "pending", "no recovery pin")
    trial.session.outgoing.clear()
    trial.send(dict(t="sync"))
    trial.send(OBJECT)
    try:
        trial.send(dict(t="inventory126", catalog126=1, retention_days=7, revision="11",
                        mode="protect", objects=["17"], **SCOPE, **trial.peer))
    except ValueError:
        require(not trial.session.outgoing and trial.mirror.catalog.receipt is None and
                col[cat.INDEX] == previous and json.loads(col[sync.INVENTORY]) == [10, [17]], "partial commit")
    else:
        raise ValueError("accepted partial inventory")
    interrupted = [json.loads(col[sync.INVENTORY])[0]]
    trial = Trial(2)
    trial.snapshot(11, mesh=False)
    interrupted.append(json.loads(col[sync.INVENTORY])[0])
    require(json.loads(pending[cat.TAG])["id"] in trial.mirror.catalog.recovery, "lost interrupted pin")
    trial.mesh(12)
    trial.inventory(12)
    catalog = trial.mirror.catalog
    edited, shared = sorted(catalog.recovery)
    old, referenced = [bpy.data.meshes[catalog.recovery[key][0]] for key in (edited, shared)]
    old.vertices[0].co.x += 2
    old.update()
    value = old.vertices[0].co.x
    user = bpy.data.objects.new("Artist reference", referenced)
    bpy.context.scene.collection.objects.link(user)
    trial.inventory(13)
    require(not catalog.recovery, "edited or referenced mesh still eligible")
    reload_trial(root, "recovery", trial)
    meshes = {json.loads(m[cat.TAG])["id"]: m for m in bpy.data.meshes if cat.TAG in m}
    require(meshes[edited].use_fake_user and meshes[edited].vertices[0].co.x == value
            and bpy.data.objects["Artist reference"].data == meshes[shared], "lost edit or reference")
    return [edited, shared], interrupted


def reverse_event(trial):
    # Headless equivalent of the confirmation callback. No socket or sender attached.
    bridge._pair = lambda: PAIR
    bridge.LINK = SimpleNamespace(destination=bpy.context.scene, sock=object(), mirror126=trial.mirror,
                                  applier=trial.target, session=trial.session)
    ticket = json.dumps(trial.mirror.catalog.receipt)
    op = SimpleNamespace(ticket=ticket, key="17", action="reverse")
    execute = bridge.BLENDITY_OT_catalog.execute
    before = bytes(trial.session.outgoing)
    require(execute(op, bpy.context) == {"CANCELLED"} and trial.session.outgoing == before,
            "unconfirmed reverse")
    op.confirmed = (ticket, op.action, op.key)
    require(execute(op, bpy.context) == {"FINISHED"} and trial.mirror.catalog.pending, "reverse")
    op.action = "cancel"
    require(execute(op, bpy.context) == {"FINISHED"} and not trial.mirror.catalog.pending, "cancel")
    require(trial.session.outgoing.endswith(b"\n"), "unterminated local event")
    return [json.loads(line) for line in trial.session.outgoing.splitlines()]


def local(root):
    retained, interrupted = recovery(root)
    states = []
    for choice in ("restore", "unlink", "reverse"):
        require(bpy.ops.wm.read_factory_settings(use_empty=True) == {"FINISHED"} and not bpy.data.objects, "reset")
        trial = Trial(1, "two_way" if choice == "reverse" else "protect")
        trial.snapshot(10)
        obj = trial.target._get(17)
        require(obj.users == 1 and tuple(obj.users_collection) == (trial.target.collection,)
                and obj[sync.OWNER] == trial.mirror.catalog.live[17], "foreign object")
        bpy.data.objects.remove(obj, do_unlink=True)
        trial.mirror.tick(trial.target)
        if choice == "reverse":
            events = reverse_event(trial)
        else:
            trial.mirror.resolve(trial.target, 17, choice)
            require(trial.mirror.reconnect == (choice == "restore"), "wrong replay policy")
        target = reload_trial(root, choice, trial)
        if choice != "reverse":
            trial = Trial(2)
            trial.snapshot(11, mesh=choice == "restore")
            target = trial.target
        obj = target._get(17)
        record = json.loads(target.collection[sync.PREFIX + "17"])
        if choice == "restore":
            require(obj and obj[sync.OWNER] == record["token"] and len(obj.data.polygons) == 2, "restore")
        else:
            require(obj is None, "unexpected recreation")
        states.append(record["state"])
    return dict(states=states, retained=retained, events=events, interrupted=interrupted)


if __name__ == "__main__":
    path, token, kind, *flags = sys.argv[sys.argv.index("--") + 1:]
    root = Path(path)
    require(bpy.app.background and not bpy.data.filepath and "--factory-startup" in sys.argv
            and root.is_absolute() and token == read(root / "stage.json")
            and ((kind == "local" and flags == [FLAG]) or (kind == "live" and not flags)), "unsafe invocation")
    require(bpy.ops.wm.read_factory_settings(use_empty=True) == {"FINISHED"} and not bpy.data.objects,
            "factory reset failed")
    result = local(root / "local") if kind == "local" else live(root)
    write(root / (kind + ".json"), dict(stage=token, version=bpy.app.version_string, **result))
