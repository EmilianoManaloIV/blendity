# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the joined client and production Blender adapter against a CPU sender double."""
from concurrent.futures import ThreadPoolExecutor
import json
import selectors
import socket
import threading
from types import SimpleNamespace
import unittest

import joined


def line(message):
    return json.dumps(message).encode() + b"\n"


class Sender:
    def __init__(self, fault):
        self.fault = fault
        self.x = 0
        self.revision = 7
        self.next = {}
        self.sessions = 0
        self.events = []
        self.done = threading.Event()

    def hello(self, sock, msg):
        peer = msg["ll125"].split("|")[1]
        self.sessions += 1
        session = "s1" if self.fault == "reuse" else f"s{self.sessions}"
        binding = dict(peer=peer, session=session, scene="scratch", v=1)
        seq = self.next.setdefault(peer, 9)
        if self.fault == "lost" and self.x == 3:
            seq = 9
        # Exercise binary bytes containing LF between two JSON records.
        sock.sendall(line(dict(t="mesh", bin=3)) + b"\n{}" +
                     line(dict(t="object", id=42, position=[-self.x, 0, 0],
                               rotation=[0, 0, 0, 1], scale=[1, 1, 1])) +
                     line(dict(binding, t="ll125", ready=True)) +
                     line(dict(binding, t="ll125_edit_base", feature="edits", id="42", version=1,
                               project="scratch", origin=peer, bases={"transform": str(self.revision)},
                               value=json.dumps([self.x, 0, 0, 0, 0, 0, 1, 1, 1, 1]),
                               field="transform", base=str(self.revision), sequence=str(seq),
                               target="v1/scratch/object/42/root")))
        return binding

    def propose(self, sock, binding, msg):
        peer = binding["peer"]
        if msg["session"] != binding["session"]:
            self.events.append("wrong")
            if self.fault != "wrong":
                return
        change = msg["changes"][0]
        if int(msg["sequence"]) < self.next[peer]:
            self.events.append("duplicate")
            if self.fault == "silent":
                return
            if self.fault == "double":
                self.revision += 1
            status = "applied"  # cached receipt
        elif int(change["base"]) != self.revision:
            self.events.append("conflict")
            if self.fault == "overwrite":
                self.x = 2
            status = "conflict"
        else:
            self.x = json.loads(change["value"])[0]
            self.events.append(self.x)
            self.revision += 1
            self.next[peer] += 1
            status = "applied"
        ack = dict(binding, t="ll125_ack", feature="edits", kind="ack", version=1,
                   origin=peer, project="scratch", sequence=msg["sequence"],
                   revision=str(self.revision), status=status)
        if self.fault == "bad_duplicate" and self.events[-1] == "duplicate":
            ack["kind"] = "proposal"
        if self.fault == "bad_ack":
            ack["session"] = "different"
        sock.sendall(line(ack))

    def serve(self, listener):
        with selectors.DefaultSelector() as poll:
            poll.register(listener, selectors.EVENT_READ)
            try:
                while not self.done.is_set():
                    for key, _ in poll.select(.02):
                        sock = key.fileobj
                        if sock is listener:
                            client, _ = sock.accept()
                            poll.register(client, selectors.EVENT_READ, SimpleNamespace(buf=b"", binding=None))
                            continue
                        state = key.data
                        data = sock.recv(8192)
                        if not data:
                            if state.buf:
                                self.events.append("abort")
                                if self.fault == "abort":
                                    self.x = 9
                            poll.unregister(sock)
                            sock.close()
                            continue
                        state.buf += data
                        while b"\n" in state.buf:
                            record, state.buf = state.buf.split(b"\n", 1)
                            msg = json.loads(record)
                            if state.binding is None:
                                state.binding = self.hello(sock, msg)
                            else:
                                self.propose(sock, state.binding, msg)
            except ConnectionError:
                # A failed check closes the probe with unread receipts on Windows.
                if not self.done.wait(.5):
                    raise
            finally:
                for key in poll.get_map().values():
                    if key.fileobj is not listener:
                        key.fileobj.close()


class Joined(unittest.TestCase):
    def exercise(self, fault):
        sender = Sender(fault)
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            args = SimpleNamespace(port=listener.getsockname()[1], scene="scratch", id=42, timeout=3)
            with ThreadPoolExecutor(max_workers=1) as pool:
                worker = pool.submit(sender.serve, listener)
                try:
                    joined.run(args, lambda *event: None)
                finally:
                    sender.done.set()
                    if worker.exception():
                        raise AssertionError("sender double failed") from worker.exception()
        return sender

    def test_cached_and_silent_retry(self):
        for fault in ("cached", "silent"):
            with self.subTest(fault=fault):
                sender = self.exercise(fault)
                self.assertEqual(sender.events, ["abort", "wrong", "wrong", 1, "conflict", "duplicate", 3])
                self.assertEqual((sender.x, sender.revision), (3, 9))

    def test_detect_sender_failures(self):
        for fault in ("reuse", "wrong", "bad_ack", "abort", "overwrite", "double", "lost", "bad_duplicate"):
            with self.subTest(fault=fault), self.assertRaises(ValueError):
                self.exercise(fault)
