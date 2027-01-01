# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU sockets, no editors. Exercise production Blender framing and offer."""
import asyncio
import json
from pathlib import Path
import runpy
import tempfile
import unittest

import relay
import stage
import verify

BRIDGE = Path(__file__).resolve().parents[3] / "bridges/blender/blendity_livelink"
hello = runpy.run_path(str(BRIDGE / "discovery.py"))["hello"]
Stream = runpy.run_path(str(BRIDGE / "stream.py"))["Stream"]


def frame(**data):
    return json.dumps(data).encode() + b"\n"


class TestRelay(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.connections = {}
        self.clients = []
        self.sender = await asyncio.start_server(self.send, relay.HOST, 0)
        self.relay = relay.Relay(self.root / "wire", self.sender.sockets[0].getsockname()[1], "unity",
                                 bridge_version=relay.CANDIDATE_BRIDGE)
        self.server = await asyncio.start_server(self.relay.accept, relay.HOST, 0, limit=512)

    async def asyncTearDown(self):
        self.server.close()
        self.sender.close()
        await self.relay.close()
        for writer in self.clients + list(self.connections.values()):
            writer.close()
            await writer.wait_closed()

    async def send(self, reader, writer):
        app, peer = relay.offer(await reader.readline(), relay.CANDIDATE_BRIDGE)
        self.connections[peer] = writer
        writer.write(frame(t="hello", protocol="blendity-livelink/1") +
                     frame(t="mesh", bin=3) + b"a\nb" + frame(t="sync_end") +
                     frame(t="ll125", v=1, peer=peer, session="s-"+peer, scene="room", ready=True))
        await writer.drain()

    async def connect(self, app, peer):
        reader, writer = await asyncio.open_connection(relay.HOST, self.server.sockets[0].getsockname()[1])
        self.clients.append(writer)
        line = hello(app.title()+" 1", peer, {"lights": 1})
        writer.write(line[:10])
        await writer.drain()
        writer.write(line[10:])
        await writer.drain()
        return reader

    async def ready(self, app, peer):
        reader = await self.connect(app, peer)
        stream = Stream()
        messages = []
        while len(messages) < 4:
            data = await asyncio.wait_for(reader.read(1024), 3)
            self.assertTrue(data)
            stream.feed(data)
            messages.extend(stream.messages())
        self.assertEqual(messages[1][1], b"a\nb")
        self.assertEqual(messages[-1][0]["peer"], peer)
        return reader

    async def test_four_real_sockets_and_recovery(self):
        readers = {app: await self.ready(app, app) for app in verify.APPS}
        for step in relay.STEPS:
            await asyncio.sleep(.01)
            await self.relay.advance()
            if step == "down":
                self.assertEqual(await asyncio.wait_for(readers["unity"].read(), 3), b"")
            if step == "isolated":
                for app in verify.APPS[1:]:
                    self.connections[app].write(frame(t="transform", id=3))
                    self.assertEqual(await asyncio.wait_for(readers[app].readline(), 3),
                                     frame(t="transform", id=3))
            if step == "deleted":
                for app in verify.APPS:
                    peer = "fresh" if app == "unity" else app
                    self.connections[peer].write(frame(t="delete", id=4))
                    await asyncio.wait_for(readers[app].readline(), 3)
            if step == "up":
                readers["unity"] = await self.ready("unity", "fresh")
        await self.relay.close()
        folder = self.root / "wire"
        result = verify.read(folder / "end.json")
        src = dict(ms=result["ms"], drop="unity", binding="room")
        for app in verify.APPS:
            record = dict(app=app, peer=app, events=[dict(stage="initial", session="s-"+app,
                                                          ms=src["ms"]["initial"])])
            verify.check_wire(folder, src, record, victim=4)
        up = verify.read(folder / "up.json")
        up["connections"]["blender"][0]["transforms"] += 1
        (folder / "up.json").write_text(json.dumps(up))
        with self.assertRaisesRegex(ValueError, "counters"):
            verify.check_wire(folder, src, record, victim=4)
        up["connections"]["blender"][0]["transforms"] -= 1
        (folder / "up.json").write_text(json.dumps(up))
        path = folder / "blender-0.bin"
        path.write_bytes(path.read_bytes().replace(b"mesh", b"fish"))
        with self.assertRaisesRegex(ValueError, "digest"):
            verify.check_wire(folder, src, record, victim=4)
        self.assertEqual(len(result["connections"]["unity"]), 2)
        for app in verify.APPS[1:]:
            self.assertEqual(result["connections"][app][0]["frames"], 6)

    async def test_quota(self):
        self.relay.remaining = 1
        reader = await self.connect("godot", "a")
        self.assertEqual(await asyncio.wait_for(reader.read(), 3), b"")
        self.assertIn("quota", self.relay.error)
        with self.assertRaises(ValueError):
            await self.relay.advance()

    async def test_stale_binding(self):
        reader = await self.ready("unity", "x")
        self.connections["x"].write(frame(t="ll125_lights", peer="x", scene="room", session="old"))
        self.assertEqual(await asyncio.wait_for(reader.read(), 3), b"")
        self.assertIn("misrouted", self.relay.error)

    def test_baseline_and_candidate_hellos_are_distinct(self):
        candidate = hello("Blender 1", "b", {"lights": 1})
        self.assertEqual(relay.offer(candidate, relay.CANDIDATE_BRIDGE), ("blender", "b"))
        baseline = candidate.replace(relay.CANDIDATE_BRIDGE.encode(), relay.BASELINE_BRIDGE.encode())
        self.assertEqual(relay.offer(baseline), ("blender", "b"))
        with self.assertRaisesRegex(ValueError, "wrong client"):
            relay.offer(candidate)
        with self.assertRaisesRegex(ValueError, "wrong client"):
            relay.offer(baseline, relay.CANDIDATE_BRIDGE)

    def test_stage(self):
        root = self.root / "scratch"
        stage.prepare(root)
        with self.assertRaises(FileExistsError):
            stage.prepare(root)
        for name in verify.SCENES[3:]:
            path = root / "sender" / (name + ".scene")
            self.assertEqual(verify.digest(path), verify.read(root / "gallery" / (name+".json"))["sha256"])


if __name__ == "__main__":
    unittest.main()
