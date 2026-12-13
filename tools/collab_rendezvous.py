# SPDX-License-Identifier: GPL-2.0-or-later
"""An in-memory SDP mailbox. Bind behind a TLS reverse proxy on the same host."""
import argparse
import hmac
import re
import secrets
import threading
import time
from dataclasses import dataclass, field
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

SDP_LIMIT = 32 * 1024
ROOM_LIMIT = 64
REQUEST_LIMIT = 8
ROOM_IDLE = 300
REQUEST_LIFE = 90
ID = r"[0-9a-f]{32}"
ROUTE = re.compile(rf"/v1/rooms(?:/({ID})(?:/(requests|next)(?:/({ID})(?:/(offer|answer))?)?)?)?")


def description(data):
    return (0 < len(data) <= SDP_LIMIT and data.split(b"\n", 1)[0].rstrip(b"\r") == b"v=0"
            and any(line.startswith(b"m=application ") for line in data.split(b"\n"))
            and all(c >= 32 or c in (9, 10, 13) for c in data))


@dataclass
class Request:
    control: str
    expiry: float
    offer: bytes = b""
    answer: bytes = b""


@dataclass
class Room:
    control: str
    expiry: float
    requests: dict = field(default_factory=dict)


class Mailbox:
    def __init__(self, clock=time.monotonic):
        self.rooms = {}
        self.lock = threading.Lock()
        self.clock = clock

    def _expire(self, now):
        for rid, room in list(self.rooms.items()):
            if room.expiry <= now:
                del self.rooms[rid]
                continue
            for key in [key for key, req in room.requests.items() if req.expiry <= now]:
                del room.requests[key]

    def expire(self):
        with self.lock:
            self._expire(self.clock())

    def dispatch(self, method, path, bearer, data):
        match = ROUTE.fullmatch(path)
        if not match:
            return 404, b""
        rid, collection, qid, side = match.groups()
        if data and not (side and method == "PUT"):
            return 400, b""
        if side and method == "PUT" and not description(data):
            return 400, b""
        with self.lock:
            now = self.clock()
            self._expire(now)
            if not rid and method == "POST":
                return self._create(self.rooms, ROOM_LIMIT, Room, now + ROOM_IDLE)
            room = self.rooms.get(rid)
            if not room:
                return 404, b""
            host = hmac.compare_digest(bearer, room.control.encode())
            if not collection and method == "DELETE" and host:
                del self.rooms[rid]
                return 200, b""
            if collection == "requests" and not qid and method == "POST":
                return self._create(room.requests, REQUEST_LIMIT, Request, now + REQUEST_LIFE)
            if collection == "next" and not qid and method == "GET" and host:
                room.expiry = now + ROOM_IDLE
                for key, req in room.requests.items():
                    if not req.offer:
                        return 200, key.encode()
                return 204, b""
            if collection != "requests" or not qid:
                return 403, b""
            req = room.requests.get(qid)
            if not req:
                return 404, b""
            if not side and method == "DELETE":
                if not host:
                    return 403, b""
                del room.requests[qid]
                return 200, b""
            guest = hmac.compare_digest(bearer, req.control.encode())
            if not side or method not in ("GET", "PUT"):
                return 400, b""
            host_op = (side == "offer") == (method == "PUT")
            if not (host if host_op else guest):
                return 403, b""
            value = getattr(req, side)
            if method == "GET":
                return (200, value) if value else (204, b"")
            if (value and value != data) or (side == "answer" and not req.offer):
                return 409, b""
            setattr(req, side, data)
            return 200, b""

    @staticmethod
    def _create(entries, limit, kind, expiry):
        if len(entries) >= limit:
            return 429, b""
        key = secrets.token_hex(16)
        while key in entries:
            key = secrets.token_hex(16)
        control = secrets.token_hex(32)
        entries[key] = kind(control, expiry)
        return 201, (key + "\n" + control).encode()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass  # Even the public room locator is unnecessary in access logs.

    def handle_method(self):
        sizes = self.headers.get_all("Content-Length", [])
        if (self.headers.get("Transfer-Encoding") is not None or len(sizes) > 1
                or (sizes and not re.fullmatch(r"[0-9]{1,9}", sizes[0]))):
            return self.reply(400)
        size = int(sizes[0]) if sizes else 0
        if size > SDP_LIMIT:
            return self.reply(413)
        body = self.rfile.read(size)
        if len(body) != size:
            return self.reply(400)
        auth = self.headers.get("Authorization", "")
        bearer = auth[7:].encode("latin-1") if auth.startswith("Bearer ") else b""
        self.reply(*self.server.mailbox.dispatch(self.command, self.path, bearer, body))

    def reply(self, code, data=b""):
        self.send_response(code)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Cache-Control", "no-store")
        if code != 204:
            self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_GET = do_POST = do_PUT = do_DELETE = handle_method


class Server(ThreadingHTTPServer):
    def __init__(self, port, mailbox=None):
        self.mailbox = mailbox or Mailbox()
        self.slots = threading.BoundedSemaphore(16)
        super().__init__(("127.0.0.1", port), Handler)

    def service_actions(self):
        self.mailbox.expire()

    def process_request(self, request, address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        request.settimeout(5)
        try:
            super().process_request(request, address)
        except Exception:
            self.slots.release()
            raise

    def process_request_thread(self, request, address):
        try:
            super().process_request_thread(request, address)
        finally:
            self.slots.release()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8076)
    with Server(parser.parse_args().port) as server:
        server.serve_forever()
