# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls for persistent identity on the Unreal room lane."""
import asyncio
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import AsyncMock, Mock, patch

HERE = Path(__file__).resolve().parent
with patch.object(sys, "path", [str(HERE), *sys.path]):
    import test_four1374

room = test_four1374.room
SCENE = "0123456789abcdef" * 2


class Sink(io.BytesIO):
    async def drain(self):
        pass


class Identity(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=HERE)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.marker = self.root / "sender/room.scene.ll125/identity"
        self.t = room.Trial(self.root, {}, {}, 30)

    def test_sender_enables_identity_once_before_listening(self):
        source = (room.HERE / "sender.cpp").read_text(encoding="utf8")
        enable = 'ed.command("livelink identity enable")'
        self.assertEqual(source.count(enable), 1)
        self.assertLess(source.index('ed.command("open '), source.index(enable))
        self.assertLess(source.index(enable), source.index("ed.livelink_start("))

    async def test_stale_sidecar_prevents_sender(self):
        self.marker.parent.mkdir(parents=True)
        self.t.sender = AsyncMock()
        with self.assertRaisesRegex(ValueError, "stale"):
            await self.t.run(None, None)
        self.t.sender.assert_not_awaited()

    async def test_missing_marker_prevents_launch(self):
        self.t.sender = AsyncMock()
        self.t.start = AsyncMock()
        with self.assertRaisesRegex(ValueError, "identity"):
            await self.t.run(None, None)
        self.t.start.assert_not_awaited()

    def test_exact_marker_bytes_and_single_link(self):
        self.marker.parent.mkdir(parents=True)
        for value in [b"", b"a" * 31, b"a" * 32 + b"\n", b"A" * 32, b"z" * 32]:
            self.marker.write_bytes(value)
            with self.subTest(value=value), self.assertRaises(ValueError):
                room.identity_digest(self.root)
        self.marker.write_bytes(SCENE.encode())
        self.assertEqual(room.identity_digest(self.root), hashlib.sha256(SCENE.encode()).hexdigest())
        (self.root / "alias").hardlink_to(self.marker)
        with self.assertRaisesRegex(ValueError, "linked"):
            room.identity_digest(self.root)

    async def test_marker_changed_after_clean(self):
        def replace(event, *args):
            if event == "verified":
                self.marker.write_bytes(b"b" * 32)

        self.t.log = replace
        with self.assertRaisesRegex(ValueError, "identity changed"):
            await test_four1374.Controls.simulate(self)

    async def relay(self, peer, *scenes):
        peer.allowed += 1
        peer.connected += 1
        peer.active, peer.synced = True, False
        frames = [dict(t="ll125", scene=s, session=str(peer.connected)) for s in scenes]
        frames.append(dict(t="sync_end"))
        payload = b"".join(json.dumps(f).encode() + b"\n" for f in frames)
        reader, sink = asyncio.StreamReader(), Sink()
        reader.feed_data(payload)
        reader.feed_eof()
        await peer.forward(reader, sink)
        self.assertEqual(sink.getvalue(), payload)
        peer.barrier()

    async def test_forwarded_identity_by_connection(self):
        self.marker.parent.mkdir(parents=True)
        self.marker.write_bytes(SCENE.encode())
        t = self.t
        t.identity = room.identity_digest(self.root)
        t.folders["unreal"] = self.root
        job = t.jobs["unreal"] = Mock(pid=42)
        job.poll.return_value = None
        for phase in ("initial", "reconnect", "clean"):
            room.publish(self.root / f"{phase}.result.json", dict(run=t.token, pid=42, phase=phase))
            for scenes in [(), ("live_" + SCENE,), ("b" * 32,), (SCENE, SCENE), (SCENE,)]:
                with self.subTest(phase=phase, scenes=scenes):
                    peer = t.peers["unreal"] = room.Peer("unreal", 0, t.log)
                    if phase == "reconnect":
                        await self.relay(peer, SCENE)
                        await t.results("initial", ["unreal"])
                    await self.relay(peer, *scenes)
                    if scenes == (SCENE,):
                        await t.results(phase, ["unreal"])
                    else:
                        with self.assertRaisesRegex(ValueError, "identity"):
                            await t.results(phase, ["unreal"])
