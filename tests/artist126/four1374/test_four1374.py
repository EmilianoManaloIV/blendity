"""Round 1374 offline acceptance cases.

1. Verify canonical fixture and reject tampering or stale run, PID, phase.
2. Require slow-peer ordering, selective reconnect isolation and staircase deletion with bake intact.
3. Reject missing evidence, lost peers, timeouts, and divergent reopen or clean state.
4. Check staging and watchdog guidance separately. Native acceptance requires Hub scheduling.
"""
import asyncio
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

HERE = Path(__file__).resolve().parent
with patch.object(sys, "path", [str(HERE.parents[2] / "tools/artist126/hub/four/four1374"), *sys.path]):
    import room


class Controls(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=HERE)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.t = room.Trial(self.root, {}, {}, 30)

    def test_canonical_and_changed(self):
        room.prepare(self.root)
        fixture = room.module(room.FIXTURE)
        source = self.root / "source"
        fixture.verify(source)
        data = room.read(self.root / "changed.json")
        path = data["materials"]["2"]["maps"]["Base_Map"]
        self.assertEqual(path, "Assets/room/changed/albedo.png")
        expected = [[[255 - c for c in p] for p in row] for row in fixture.CEILING_PIXELS]
        self.assertEqual(data["images"][path]["pixels_rgb"], expected)
        fixture.verify_png(self.root / "sender" / path, expected)
        (source / "room.scene").write_bytes(b"altered")
        with self.assertRaises(ValueError):
            fixture.verify(source)

    def test_reject_project_ancestor(self):
        (self.root / "Assets").mkdir()
        with self.assertRaises(ValueError):
            room.fresh(self.root / "test")

    def test_receipt_identity(self):
        for i, change in enumerate([dict(pid=2), dict(pid=True), dict(run="old"), dict(phase="saved")]):
            path = self.root / str(i)
            room.publish(path, dict(run="r", pid=1, phase="clean") | change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                room.receipt(path, "r", 1, "clean")

    async def test_health(self):
        t = self.t
        with self.assertRaises(TimeoutError):
            await t.wait(lambda: False, "no reply", 0)
        t.jobs["unity"] = Mock()
        t.jobs["unity"].poll.return_value = 0
        with self.assertRaises(ValueError):
            t.health()
        t.exiting.add("unity")
        t.health()
        t.folders["unity"] = self.root
        with self.assertRaisesRegex(ValueError, "missing saved"):
            await t.results("saved", ["unity"])
        t.jobs["unity"].poll.return_value = 1
        with self.assertRaises(ValueError):
            t.health()
        t.deadline = 0
        with self.assertRaises(TimeoutError):
            await t.wait(lambda: True, "late")

    async def test_held_binary_and_peer_loss(self):
        hello = b'{"t":"client","app":"Unity 1","bridge":"1.2.6"}\n'
        payload = b'{"t":"mesh","bin":4}\n\x00\xff\nA{"t":"sync_end"}\n{"t":"delete","id":12}\n'
        incoming = asyncio.Queue()
        server = await asyncio.start_server(lambda r, w: incoming.put_nowait((r, w)), "127.0.0.1", 0)
        self.addCleanup(server.close)
        peer = room.Peer("unity", server.sockets[0].getsockname()[1], self.t.log)
        await peer.start()
        self.addAsyncCleanup(peer.stop)
        peer.allowed = 1
        peer.gate.clear()
        async with asyncio.timeout(5):
            reader, client = await asyncio.open_connection("127.0.0.1", peer.port)
            self.addCleanup(client.close)
            client.write(hello)
            upstream, wire = await incoming.get()
            self.addCleanup(wire.close)
            self.assertEqual(await upstream.readline(), hello)
            wire.write(payload)
            await peer.blocked.wait()
            self.assertFalse(peer.synced)
            self.assertEqual(peer.deleted, [])
            peer.gate.set()
            self.assertEqual(await reader.readexactly(len(payload)), payload)
            peer.barrier(True)
            client.close()
            await asyncio.gather(*peer.tasks)
            with self.assertRaises(ValueError):
                peer.check()

    async def test_candidate_peer_rejects_other_bridge_versions_before_forwarding(self):
        for version in ("1.2.5", "9.9.9"):
            with self.subTest(version=version):
                peer = room.Peer("unity", 0, self.t.log)
                peer.allowed = 1
                reader = asyncio.StreamReader()
                hello = {"t": "client", "app": "Unity 1", "bridge": version}
                reader.feed_data(json.dumps(hello).encode() + b"\n")
                writer = Mock()
                with patch("asyncio.open_connection") as connect:
                    await peer.handle(reader, writer)
                connect.assert_not_called()
                writer.close.assert_called_once()
                with self.assertRaisesRegex(ValueError, "unexpected candidate bridge version"):
                    peer.check()

    def test_wrong_or_duplicate_deletion(self):
        peer = room.Peer("unity", 0, self.t.log)
        peer.active = peer.synced = True
        peer.allowed = peer.connected = 2
        for peer.deleted in ([], [23], [12, 12], [12, 23]):
            with self.assertRaises(ValueError):
                peer.barrier(True)

    async def simulate(self, reject=False, alter=False):
        # Replace native observations only. Keep phase order, barriers, receipts and logs real.
        t = self.t
        room.prepare(self.root)
        t.port = 1
        exe = self.root / "fake"
        for name in room.LANES:
            t.engines[name] = exe
            adapter = t.adapters[name] = Mock()
            adapter.launch.side_effect = lambda folder, *_: ([exe], folder, {})
            adapter.verify.return_value = not (reject and name == "unreal")

        pids = iter(range(100, 114))

        def spawn(name, mode, *_):
            job = t.jobs[name] = Mock(pid=next(pids))
            t.log('start', name, mode, job.pid)
            job.poll.return_value = None
            if name == "sender":
                job.poll.side_effect = lambda: 0 if (self.root / "done").exists() else None
                return
            room.publish(t.folders[name] / f"{mode}.ready", dict(run=t.token, pid=job.pid))

        async def sender(*_):
            spawn("sender", "live")
            marker = self.root / "sender/room.scene.ll125/identity"
            marker.parent.mkdir()
            marker.write_bytes(b"a" * 32)

        async def edit(action, phase):
            for peer in t.peers.values():
                if action == "delete":
                    peer.deleted.append(12)
                elif not peer.gate.is_set():
                    peer.blocked.set()

        request = t.request

        def respond(name, phase):
            path = t.folders[name] / f"{phase}.request.json"
            data = room.read(path)
            if phase == "reopened":
                self.assertEqual((data["port"], data["sender"]), (0, 0))
            else:
                peer = t.peers[name]
                if phase in ("initial", "reconnect", "clean"):
                    peer.connected += 1
                    if name == "unreal":
                        peer.scenes.append((peer.connected, room.identity_digest(self.root)))
                    peer.active = peer.synced = True
            room.publish(path.with_name(f"{phase}.result.json"), data | dict(pid=t.jobs[name].pid))
            if phase in ("saved", "reopened", "clean"):
                t.jobs[name].poll.return_value = 0

        def dispatch(phase, names):
            request(phase, names)
            for name in names:
                if phase != "changed" or name != room.SLOW:
                    respond(name, phase)

        log = t.log

        def record(*args):
            log(*args)
            if alter and args[0] == 'verified':
                (self.root / args[1] / 'saved.result.json').write_bytes(b'{}')
            if args[0] == 'release':
                respond(args[1], "changed")

        t.spawn, t.sender, t.edit, t.request, t.log = spawn, sender, edit, dispatch, record
        self.addAsyncCleanup(t.abort)
        await t.run(None, None)

    async def test_barriers_and_cold_reopen(self):
        await self.simulate()
        rows = [json.loads(s) for s in (self.root / "timeline.jsonl").read_text().splitlines()]
        self.assertEqual({r[1] for r in rows}, {self.t.token})
        events = [r[2:5] for r in rows]
        release = events.index(["release", room.SLOW])
        self.assertEqual([e[1] for e in events if e[::2] == ["request", "reconnect"]], list(room.LANES))
        for name in room.LANES:
            self.assertEqual(events.index(["result", name, "changed"]) > release, name == room.SLOW)
            self.assertLess(next(i for i, e in enumerate(events) if e[:2] == ["exit", name]),
                            events.index(["start", name, "offline"]))
            self.t.adapters[name].verify.assert_called_once_with(
                self.root / name, self.root / (name + "-clean"), self.t.token)

    async def test_clean_verification_required(self):
        with self.assertRaisesRegex(ValueError, "unreal missing verification"):
            await self.simulate(reject=True)

    async def test_mutated_receipts(self):
        with self.assertRaisesRegex(ValueError, "result changed"):
            await self.simulate(alter=True)

    async def test_scheduled_reconnect_and_abort_with_open_peer(self):
        incoming = asyncio.Queue()
        server = await asyncio.start_server(lambda r, w: incoming.put_nowait((r, w)), "127.0.0.1", 0)
        self.addCleanup(server.close)
        peer = self.t.peers["unity"] = room.Peer("unity", server.sockets[0].getsockname()[1], self.t.log)
        await peer.start()
        self.addAsyncCleanup(peer.stop)

        async def connect():
            client, writer = await asyncio.open_connection("127.0.0.1", peer.port)
            self.addCleanup(writer.close)
            writer.write(b'{"t":"client","app":"Unity 2022","bridge":"1.2.6"}\n')
            await writer.drain()
            return client, writer

        async def sync(client):
            reader, writer = await incoming.get()
            self.addCleanup(writer.close)
            await reader.readline()
            writer.write(b'{"t":"sync_end"}\n')
            await writer.drain()
            self.assertTrue(await client.readline())
            peer.barrier()

        async with asyncio.timeout(6):
            peer.allowed = 1
            old, writer = await connect()
            await sync(old)
            peer.allowed = 2
            new, _ = await connect()
            while len(peer.tasks) < 2:
                peer.check()
                await asyncio.sleep(.01)
            self.assertEqual(peer.connected, 1)
            writer.close()
            await sync(new)
            job = self.t.jobs["unity"] = Mock()
            job.poll.return_value = None
            await self.t.abort()
            job.terminate.assert_called_once()
            self.assertFalse(peer.active)
            self.assertEqual(await new.read(), b"")
            peer.check()
