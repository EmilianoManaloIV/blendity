# SPDX-License-Identifier: GPL-2.0-or-later
"""Loopback acceptance driver for an isolated, explicitly named scratch scene."""
import argparse
from contextlib import ExitStack
import importlib.util
import json
from pathlib import Path
import socket
import sys
import time
from types import SimpleNamespace as NS
from unittest.mock import patch


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def blender_module(name):
    path = Path(__file__).resolve().parents[3] / "bridges/blender/blendity_livelink" / (name + ".py")
    spec = importlib.util.spec_from_file_location("bridge." + name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def receiver(grant, current, move):
    """Execute the production return adapter. Only the Blender object API is doubled."""
    oid = int(grant["id"])
    obj = NS(get=lambda key: oid, session_uid=oid, name="Probe", type="MESH", mode="OBJECT",
             library=None, parent=None, animation_data=None, constraints=[], location=[current, 0, 0],
             scale=[1, 1, 1], rotation_mode="QUATERNION", rotation_quaternion=NS(x=0, y=0, z=0, w=1))
    scene = NS(objects={"Probe": obj})
    with patch.dict(sys.modules, {"bridge": NS(discovery=None), "bpy": NS(context=NS(mode="OBJECT", scene=scene))}):
        adapter = blender_module("snapshot")
    binding = {key: grant[key] for key in ("peer", "scene", "session")}
    app = NS(counts={}, collection=scene, scene=scene, playing=False, binding=binding, _get={oid: obj}.get)

    def send(op, **kwargs):
        return adapter.receive(app, dict(binding, t="ll125_edits", v=1, feature="edits",
                                         body=dict(op=op, **kwargs)))

    send("bind", id=oid, target=grant["target"], base=grant["base"],
         sequence=grant["sequence"], field="transform")
    require(app.return_edit and send("poll") is None, "import echoed or grant refused")
    obj.location[0] = move
    proposal = send("poll")
    require(proposal and send("poll") is None, "missing proposal or repeated pending edit")
    packet = dict(proposal, **binding, feature="edits", t="ll125_proposal", v=1)

    def finish(ack):
        send("ack", ack=ack)
        if ack["status"] == "applied":
            require(app.return_edit and app.return_edit["pending"] is None, "receipt refused")
        else:
            require(app.return_edit is None, "conflict did not stop return")
        require(send("poll") is None, "receipt echoed")

    return packet, finish


def encode(msg):
    return json.dumps(msg, allow_nan=False, separators=(",", ":")).encode() + b"\n"


class Peer:
    def __init__(self, stack, args, name, log, x):
        self.log = log
        self.name = name
        self.sock = stack.enter_context(socket.create_connection(("127.0.0.1", args.port), args.timeout))
        self.stream = blender_module("stream").Stream()
        self.timeout = args.timeout
        self.send(dict(t="client", app="Blender", ll125=f"1|{name}|ready|edits=1,ack=1"))
        self.binding = None
        self.grant = None
        snapshot = False
        for msg in self.frames():
            if msg["t"] == "ll125":
                require(msg["peer"] == name and msg["scene"] == args.scene and msg["ready"] is True
                        and msg["v"] == 1 and msg["session"], "unexpected binding")
                self.binding = {k: msg[k] for k in ("peer", "scene", "session")}
            elif msg["t"] == "object" and msg["id"] == args.id:
                require(msg["position"] == [-x, 0, 0] and msg["scale"] == [1, 1, 1]
                        and msg["rotation"] == [0, 0, 0, 1], "scratch snapshot mismatch")
                snapshot = True
            elif msg["t"] == "ll125_edit_base" and msg["id"] == str(args.id) and msg["field"] == "transform":
                require(self.bound(msg) and msg["target"] == f"v1/{args.scene}/object/{args.id}/root",
                        "unexpected grant")
                require(msg["origin"] == name and msg["project"] == args.scene
                        and msg["bases"]["transform"] == msg["base"]
                        and json.loads(msg["value"]) == [x, 0, 0, 0, 0, 0, 1, 1, 1, 1],
                        "grant disagrees with snapshot")
                self.grant = msg
            if snapshot and self.grant:
                return

    def bound(self, msg):
        return (self.binding and all(msg.get(k) == v for k, v in self.binding.items())
                and msg.get("feature") == "edits" and msg.get("v") == 1 and msg.get("version") == 1)

    def send(self, msg, abort=False):
        self.log(self.name, "abort" if abort else "send", msg)
        data = encode(msg)
        require(len(data) <= 4097, "oversize return")
        self.sock.sendall(data[:-1] if abort else data)
        if abort:
            self.sock.close()

    def frames(self):
        end = time.monotonic() + self.timeout

        while True:
            frame = self.stream.next_message()
            if frame is None:
                require(self.stream.pending_bytes() <= 17 * 1024 * 1024, "oversize scratch frame")
                remaining = end - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError(self.name)
                self.sock.settimeout(remaining)
                data = self.sock.recv(65536)
                require(data, "sender closed connection")
                self.stream.feed(data)
                continue
            msg, attachment = frame
            if msg["t"].startswith("ll125"):
                require(not attachment, "unexpected extension attachment")
            if msg["t"].startswith("ll125") or msg["t"] in ("object", "transform"):
                self.log(self.name, "receive", msg)
            yield msg

    def submit(self, packet, finish, status, duplicate=None):
        self.send(packet)
        for msg in self.frames():
            if msg["t"] != "ll125_ack" or msg.get("feature") != "edits":
                continue
            ack = msg
            require(ack.get("kind") == "ack" and type(ack.get("version")) is int
                    and ack["version"] == 1, "invalid receipt envelope")
            require(self.bound(msg) and ack["origin"] == packet["origin"]
                    and ack["project"] == packet["project"], "unbound receipt")
            if duplicate and ack["sequence"] == duplicate["sequence"]:
                require(ack["status"] in ("applied", "replay") and ack["revision"] == packet["changes"][0]["base"],
                        "duplicate changed state")
                duplicate = None
                continue
            require(ack["sequence"] == packet["sequence"]
                    and ack["status"] == status, f"unexpected receipt {msg}")
            finish(ack)
            return ack["revision"]


def run(args, log):
    with ExitStack() as stack:
        sessions = set()

        def connect(name, x):
            peer = Peer(stack, args, name, log, x)
            token = peer.binding["session"]
            require((name, token) not in sessions, "reused session")
            sessions.add((name, token))
            return peer

        old = connect("probe-a", 0)
        aborted, _ = receiver(old.grant, 0, 9)
        old.send(aborted, abort=True)
        a = connect("probe-a", 0)
        b = connect("probe-b", 0)
        require(old.grant["base"] == a.grant["base"] == b.grant["base"]
                and old.grant["sequence"] == a.grant["sequence"], "abort affected state")
        first, accept = receiver(a.grant, 0, 1)
        second, refuse = receiver(b.grant, 0, 2)
        a.send(aborted)  # valid current base and sequence, disconnected session
        a.send(dict(aborted, session="wrong-" + a.binding["session"]))
        revision = a.submit(first, accept, "applied")
        require(int(revision) == int(a.grant["base"]) + 1, "unexpected revision advance")
        require(b.submit(second, refuse, "conflict") == revision, "conflict changed revision")
        witness = connect("probe-c", 1)
        require(witness.grant["base"] == revision, "wrong-session or competing edit changed state")
        witness.sock.close()
        a.send(first)
        # Same connection and ordered stream. A later accepted change fences the duplicate.
        next_grant = dict(a.grant, base=revision, sequence=str(int(first["sequence"]) + 1))
        follow, done = receiver(next_grant, 1, 3)
        final = a.submit(follow, done, "applied", duplicate=first)
        require(int(final) == int(revision) + 1, "duplicate advanced revision")
        a.sock.close()
        again = connect("probe-a", 3)
        require(again.grant["base"] == final and int(again.grant["sequence"]) == int(follow["sequence"]) + 1,
                "reconnect lost revision or receipt")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, type=int)
    parser.add_argument("--scene", required=True)
    parser.add_argument("--id", required=True, type=int)
    parser.add_argument("--timeout", type=float, default=10)
    parser.add_argument("--trace", required=True, type=Path)
    args = parser.parse_args()
    with args.trace.open("x", encoding="utf-8") as stream:
        def log(peer, direction, message):
            print(json.dumps(dict(peer=peer, direction=direction, message=message)), file=stream, flush=True)
        run(args, log)
        print("Joined conflict probe passed")


if __name__ == "__main__":
    main()
