# SPDX-License-Identifier: GPL-2.0-or-later
"""No applications launched. Exercise only isolated, generated verification inputs."""
import json
from pathlib import Path
import socket
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import native127_adapter as adapter
from native127_wire import Relay, Traffic

PAIR = "/".join(ch * 32 for ch in "abc")


def packet(revision):
    stamp = dict(zip(("project", "branch", "scene"), PAIR.split("/")))
    stamp.update(object="10", revision=str(revision), op="final")
    header = dict(t="mesh", id=10, revision126=stamp, bin=4)
    return json.dumps(header).encode() + b"\n\x00\n{}"


class SenderTests(unittest.TestCase):
    def test_stock_room_preferences_and_pairing_are_trial_bound(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            prefs = root / "prefs_dir"
            prefs.mkdir()
            path = prefs / "prefs.txt"
            adapter.driver.sender_preferences(path)
            adapter.sender.preferences(root, adapter.driver.ACTIONS)
            self.assertIn("user.4=F4", path.read_text())
            self.assertNotIn("Alt+", path.read_text())
            self.assertIsNone(adapter.sender.pairing(root, 10))
            ledger = prefs / "ll126-revisions/1"
            ledger.mkdir(parents=True)
            project = root / "project"
            marker = project / "room.scene.ll125"
            marker.mkdir(parents=True)
            p, b, s = PAIR.split("/")
            (marker / "identity").write_text(s)
            (ledger / "Blendity.local.settings").write_text(
                f"revision126\n{project}\n{p}\n12\nstandalone {b}\nend 1\n")
            (prefs / "livelink.json").write_text(json.dumps(dict(
                app="Blendity", protocol="blendity-livelink/1", scene="room", pid=10, port=4321)))
            self.assertEqual(adapter.sender.pairing(root, 10), (4321, PAIR))
            with self.assertRaises(ValueError):
                adapter.sender.pairing(root, 11)

    def test_fragmented_retry_and_concurrent_textures_count_every_byte(self):
        traffic = Traffic(PAIR)
        payload = packet(2) * 2 + b'{"t":"texture","bin":3}\nabc{"t":"lightmap"}\n'
        for byte in payload:
            traffic.feed(bytes([byte]))
        event = dict(input_ns=0, visible_ns=time.monotonic_ns(), revision=2)
        chunks = traffic.edit(0, 1, event)["chunks"]
        self.assertEqual([r["stream"] for r in chunks], ["geometry", "geometry", "image", "lightmap"])
        self.assertEqual(sum(r["bytes"] for r in chunks), len(payload))
        for previous, revision in [(2, 2), (1, 3)]:
            with self.assertRaises(ValueError):
                traffic.edit(0, previous, dict(event, revision=revision))
        traffic.feed(packet(3)[:-1])
        with self.assertRaises(ValueError):
            traffic.edit(0, 1, event)
        with self.assertRaises(ValueError):
            Traffic("other").feed(packet(1))

    def test_loopback_preserves_both_directions_and_excludes_receiver_bytes(self):
        with socket.socket() as server:
            server.bind(("127.0.0.1", 0))
            server.listen()
            server.settimeout(3)
            relay = Relay(server.getsockname()[1], PAIR, time.monotonic_ns() + 5_000_000_000)
            try:
                with socket.create_connection(("127.0.0.1", relay.port), timeout=3) as receiver:
                    with server.accept()[0] as source:
                        source.settimeout(3)
                        receiver.sendall(b"hello\n")
                        self.assertEqual(source.makefile("rb").readline(), b"hello\n")
                        source.sendall(packet(4))
                        self.assertEqual(receiver.makefile("rb").read(len(packet(4))), packet(4))
                        self.assertEqual(relay.settled(2), (1, 4))
            finally:
                relay.close()

    def test_q1_ten_edits_require_a_matching_receiver_and_wire_revision(self):
        receiver, relay = Mock(), Mock()
        relay.traffic = Traffic(PAIR)
        relay.lock = threading.Lock()
        relay.traffic.feed(packet(1))
        relay.settled.side_effect = lambda _: (len(relay.traffic.rows), relay.traffic.latest)
        with patch.object(adapter.sender, "Window") as window:
            session = adapter.Session(None, {}, "unity", {}, receiver, time.monotonic_ns() + 120_000_000_000)
        session.relay = relay
        session.cursor = (1, 1)
        window.return_value.key.side_effect = lambda key: time.monotonic_ns()

        def observe(token, timeout):
            number = int(token.split("-")[1])
            relay.traffic.feed(packet(number + 1))
            return dict(token=token, verified=True, frame=number, visible_x=-1.49 if number % 2 else -1.50,
                        revision=number + 1, visible_ns=time.monotonic_ns())
        receiver.wait_visible.side_effect = observe
        rows = adapter.driver.edits(session, "run")
        self.assertEqual([row["streams"]["geometry"] for row in rows],
                         [len(packet(i)) for i in range(2, 12)])
        self.assertEqual(receiver.arm.call_count, 10)
        relay.traffic.feed(packet(12))
        with self.assertRaisesRegex(ValueError, "unattributed"):
            session.set_vertex("run-11", 10, 0, 0, -1.49)

    def test_expired_slot_never_authorizes_an_edit(self):
        with self.assertRaises(TimeoutError):
            adapter.remaining(time.monotonic_ns(), 10)


if __name__ == "__main__":
    unittest.main()
