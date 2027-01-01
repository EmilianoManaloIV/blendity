# SPDX-License-Identifier: GPL-2.0-or-later
"""One disposable Live Link loopback connection. Count framed sender bytes without retaining payloads."""
import json
import select
import socket
import threading
import time


class Traffic:
    def __init__(self, pair):
        self.pair = pair
        self.buffer = bytearray()
        self.rows = []
        self.latest = 0
        self.pending = None

    def feed(self, data):
        self.buffer.extend(data)
        while self.buffer:
            if self.pending is None:
                end = self.buffer.find(b"\n")
                if end < 0:
                    if len(self.buffer) > 16 << 20:
                        raise ValueError("oversize Live Link header")
                    return
                header = json.loads(bytes(self.buffer[:end]))
                size = header.get("bin", 0)
                if type(size) is not int or not 0 <= size <= 512 << 20:
                    raise ValueError("invalid Live Link payload size")
                self.pending = header, size, end + 1 + size
            header, size, total = self.pending
            if len(self.buffer) < total:
                return
            self.pending = None
            del self.buffer[:total]
            kind = header["t"]
            stream = "bindings"
            if kind in ("mesh", "lodmesh", "deform"):
                stream = "geometry"
            elif kind.startswith("lightmap"):
                stream = "lightmap"
            elif kind in ("texture", "image"):
                stream = "image"
            row = dict(stream=stream, bytes=total, kind=kind, ns=time.monotonic_ns())
            stamp = header.get("revision126")
            if kind == "mesh" and header.get("id") == 10 and stamp and stamp["op"] == "final":
                scope = "/".join(stamp[k] for k in ("project", "branch", "scene"))
                if scope != self.pair or stamp["object"] != "10" or not size:
                    raise ValueError("mismatched Wall 1 revision")
                revision = int(stamp["revision"])
                if revision < self.latest or revision <= 0:
                    raise ValueError("stale Wall 1 revision")
                self.latest = row["revision"] = revision
            self.rows.append(row)

    def edit(self, offset, previous, event):
        rows = self.rows[offset:]
        revision = int(event["revision"])
        finals = [row for row in rows if row.get("revision") == revision]
        if (self.buffer or not finals or revision <= previous or revision != self.latest
                or not event["input_ns"] <= finals[0]["ns"] <= event["visible_ns"]):
            raise ValueError("no matching final Wall 1 transfer before display")
        return dict(event, wire_complete=True, chunks=rows)


class Relay:
    def __init__(self, port, pair, deadline):
        self.target = port
        self.deadline = deadline
        self.traffic = Traffic(pair)
        self.stop = threading.Event()
        self.lock = threading.Lock()
        self.failure = None
        self.last = time.monotonic()
        self.listener = socket.socket()
        self.listener.bind(("127.0.0.1", 0))
        self.listener.listen(1)
        self.port = self.listener.getsockname()[1]
        self.worker = threading.Thread(target=self.forward, daemon=True)
        self.worker.start()

    def forward(self):
        try:
            while not self.stop.is_set() and self.deadline > time.monotonic_ns():
                if select.select([self.listener], [], [], .05)[0]:
                    break
            else:
                return
            receiver, _ = self.listener.accept()
            with receiver, socket.create_connection(("127.0.0.1", self.target), timeout=3) as sender:
                for peer in (receiver, sender):
                    peer.settimeout(3)
                    peer.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                while not self.stop.is_set() and self.deadline > time.monotonic_ns():
                    for peer in select.select([sender, receiver], [], [], .05)[0]:
                        data = peer.recv(65536)
                        if not data:
                            raise ConnectionError("Live Link closed before completion")
                        if peer is sender:
                            with self.lock:
                                self.traffic.feed(data)
                                self.last = time.monotonic()
                            receiver.sendall(data)
                        else:
                            sender.sendall(data)
        except Exception as error:
            self.failure = error

    def settled(self, timeout):
        until = time.monotonic() + timeout
        while time.monotonic() < until:
            if self.failure:
                raise self.failure
            if not self.worker.is_alive() or time.monotonic_ns() >= self.deadline:
                raise TimeoutError("inactive Live Link slot")
            with self.lock:
                if self.traffic.latest and not self.traffic.buffer and time.monotonic() - self.last >= .25:
                    return len(self.traffic.rows), self.traffic.latest
            time.sleep(.01)
        raise TimeoutError("no quiet paired Wall 1 final")

    def close(self):
        self.stop.set()
        self.worker.join(4)
        self.listener.close()
        if self.worker.is_alive():
            raise TimeoutError("loopback relay did not stop")
