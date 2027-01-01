# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with Blender --background --factory-startup --python-exit-code 1 --python this_file."""
import json
from pathlib import Path
import sys
from types import SimpleNamespace
from unittest.mock import patch

import bpy

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / "tests/artist126/blender")]
import blendity_livelink as addon
from blendity_livelink import stream, sync126
from scene_fixture import MESH, OBJECT, room_glb


class Socket:
    def __init__(self):
        self.inbox = bytearray()
        self.sent = bytearray()

    def recv(self, size):
        if not self.inbox:
            raise BlockingIOError
        data = self.inbox[:size]
        del self.inbox[:size]
        return data

    def send(self, data):
        self.sent.extend(data)
        return len(data)

    def close(self):
        self.inbox.clear()


def link(pair=""):
    client = addon._Link()
    client.destination = bpy.context.scene
    client.sock = Socket()
    client.session = stream.Session("blender-a", {})
    if pair:
        client.mirror126 = sync126.Mirror(pair)
    return client


def send(client, msg, data=b""):
    packet = dict(msg, bin=len(data)) if data else msg
    client.sock.inbox.extend(json.dumps(packet).encode() + b"\n" + data)
    while client.sock.inbox or client.stream.pending_bytes():
        client.tick()


def labels(client):
    return list(client.progress.labels(client.applier, client.session))


def snapshot(client):
    send(client, dict(t="sync", objects=3))
    send(client, OBJECT)
    send(client, dict(OBJECT, id=18, name="Window"))
    send(client, dict(t="object", id=19, name="Light", kind="light",
                      position=[0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1]))


def initial():
    client = link()
    snapshot(client)
    assert labels(client) == ["Meshes applied 0", "Registering objects"]
    send(client, MESH, room_glb())
    send(client, dict(t="sync_end", baseMeshes=2))
    assert labels(client) == ["Meshes applied 1/2", "Waiting for meshes"]
    assert client.progress.initial
    # A legacy snapshot can precede the first negotiated binding.
    send(client, dict(t="ll125", v=1, ready=True, scene="s", peer="blender-a", session="late"))
    assert labels(client)[0] == "Meshes applied 1/2" and client.progress.initial
    original = client.applier.objects[17].data
    send(client, MESH, room_glb())
    assert client.applier.objects[17].data == original
    assert labels(client)[0] == "Meshes applied 1/2"
    send(client, dict(MESH, id=18), room_glb())
    assert labels(client) == ["Meshes applied 2/2"]
    assert not client.progress.initial
    client.session.jobs["atlas"] = object()
    assert labels(client)[-1] == "Finishing assets"
    client.session.jobs.clear()
    assert not client.sock.sent
    snapshot(client)
    assert not client.progress.initial
    send(client, dict(t="sync_end", baseMeshes=2))
    send(client, MESH, room_glb(x=.25))
    assert client.applier.objects[17].data.vertices[0].co.x == .25
    send(client, dict(t="delete", id=18))
    send(client, dict(MESH, id=18), room_glb())
    assert 18 not in client.applier.objects and client.progress.failed
    assert labels(client)[0] == "Meshes applied 1"
    client.disconnect()
    assert client.progress is None
    client = link()
    send(client, dict(t="sync"))
    send(client, OBJECT)
    send(client, dict(t="sync_end"))
    assert not client.progress.initial and labels(client) == ["Meshes applied 0"]
    send(client, MESH, room_glb(x=.25))
    assert labels(client) == ["Meshes applied 1"]
    assert len(client.applier.objects) == 1
    client.disconnect()
    print("PASS Blender initial progress, replay, supersession, deletion and reconnect")


def paired():
    pair = "p/b/s"
    client = link(pair)
    peer = dict(peer="blender-a", session="one")
    scope = dict(project="p", branch="b", scene="s")
    with patch.object(addon, "_pair", return_value=pair):
        send(client, dict(t="ll125", v=1, ready=True, scene="s", **peer))
        send(client, dict(t="sync126", mode="protect", **scope, **peer))
        snapshot(client)
        send(client, dict(t="sync_end", baseMeshes=2))
        send(client, MESH, room_glb())
        client.applier.objects[18]["blendity_override"] = True
        send(client, dict(MESH, id=18), room_glb())
        assert not len(client.applier.objects[18].data.vertices)
        assert labels(client)[0] == "Meshes applied 1/2" and client.progress.failed
        change = dict(type="revision126", object="17", component="mesh", asset="", op="final", revision="3", **scope)
        send(client, dict(MESH, revision126=change, **peer), room_glb(x=.5))
        assert client.applier.objects[17].data.vertices[0].co.x == .5
        send(client, dict(MESH, revision126=dict(change, revision="2"), **peer), room_glb(x=.25))
        assert labels(client)[0] == "Meshes applied 1/2"
        assert client.applier.objects[17].data.vertices[0].co.x == .5
        header = dict(type="revision126", object="17", component="root", asset="",
                      op="delete", revision="4", **scope)
        send(client, dict(t="delete", id=17, revision126=header, **peer))
        assert client.applier.objects[17].hide_viewport
        header.update(op="final", component="mesh", revision="2")
        send(client, dict(MESH, revision126=header, **peer), room_glb(x=.25))
        assert client.applier.objects[17].data.vertices[0].co.x == .5
        assert labels(client)[0] == "Meshes applied 0"
        assert not client.sock.sent
        client.disconnect()
    print("PASS Blender paired local override and stale mesh after deletion")


def failures():
    client = link()
    send(client, dict(t="sync"))
    send(client, dict(t="sync_end", baseMeshes=0))
    assert labels(client) == ["Meshes applied 0/0"] and not client.progress.initial
    snapshot(client)
    send(client, dict(t="sync_end", baseMeshes=True))
    assert labels(client) == ["Meshes applied 0", "Some updates skipped or rejected"]
    client.disconnect()
    client = link("p/b/failure")
    with patch.object(addon, "_pair", return_value="p/b/failure"):
        peer = dict(peer="blender-a", session="first")
        send(client, dict(t="ll125", v=1, ready=True, scene="failure", **peer))
        send(client, dict(t="sync126", project="p", branch="b", scene="failure", mode="protect", **peer))
        snapshot(client)
        send(client, dict(t="sync_end", baseMeshes=2))
        send(client, MESH, room_glb())
        old = client.applier.objects[17].data
        send(client, MESH, room_glb(failure="position"))
        assert client.applier.objects[17].data == old
        # The rejected replacement leaves the prior successful binding intact.
        assert labels(client)[0] == "Meshes applied 1/2"
        assert client.progress.failed and not client.progress.initial
        client.disconnect()
    print("PASS Blender empty import, invalid totals and rejected mesh")


def scheduling():
    progress = addon._Import(True)
    context = SimpleNamespace(window=SimpleNamespace(modal_operators=[]),
                              window_manager=SimpleNamespace(operators=[]),
                              screen=SimpleNamespace(is_animation_playing=False))
    assert not progress.busy(context, 1)
    context.window.modal_operators.append(object())
    assert progress.busy(context, 1)
    context.window.modal_operators.clear()
    context.screen.is_animation_playing = True
    assert progress.busy(context, 1)
    context.screen.is_animation_playing = False
    context.window_manager.operators.append(SimpleNamespace(as_pointer=lambda: 3))
    assert progress.busy(context, 1) and not progress.busy(context, 2)
    print("PASS Blender activity detection")


if __name__ == "__main__":
    if not bpy.app.background or bpy.data.filepath or "--factory-startup" not in sys.argv:
        raise RuntimeError("A fresh, unsaved background Blender is required")
    initial()
    paired()
    failures()
    scheduling()
