# SPDX-License-Identifier: GPL-2.0-or-later
"""blendity-livelink/1 framing (docs/LIVELINK.md): one JSON object a line, then the "bin" bytes it announces.
Pure Python, so it reads a socket and a recorded stream file alike."""
import json
import re
import zlib

_BOUNDED = re.compile(rb'[ \t\r]*\{[ \t\r]*"t"[ \t\r]*:[ \t\r]*"(?:colliderSet|vg1)"')


def _unique(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ValueError("duplicate Live Link field")
    return obj


class _VolumeMessage(dict):
    """Keep actual UTF-8 byte count for the aggregate chunk limit."""


class Stream:
    """Bytes in (feed), whole messages out (next_message): (dict, attachment bytes)."""

    def __init__(self):
        self._buf = bytearray()
        self._pos = 0

    def feed(self, data):
        if self._pos > (1 << 20) and self._pos * 2 > len(self._buf):
            del self._buf[:self._pos]
            self._pos = 0
        self._buf += data

    def next_message(self):
        """The next complete message, or None until more bytes arrive."""
        nl = self._buf.find(b"\n", self._pos)
        size = (len(self._buf) if nl < 0 else nl) - self._pos
        bounded = _BOUNDED.match(self._buf, self._pos) is not None
        if bounded and size > (1 << 20):
            raise ValueError("oversized Live Link record")
        if nl < 0:
            return None
        text = self._buf[self._pos:nl].decode("utf-8")
        msg = json.loads(text, object_pairs_hook=_unique if bounded else None)
        if isinstance(msg, dict) and msg.get("t") in ("colliderSet", "vg1"):
            if size > (1 << 20) or "bin" in msg:
                raise ValueError("invalid Live Link framing")
            # Older streams contain repeated keys in unrelated messages.
            if not bounded:
                msg = json.loads(text, object_pairs_hook=_unique)
            if msg["t"] == "vg1":
                msg = _VolumeMessage(msg)
                msg.wire_bytes = size
        if not isinstance(msg, dict) or not isinstance(msg.get("t"), str):
            raise ValueError("invalid Live Link message")
        if msg["t"].startswith("ll125") or "session" in msg:
            msg = json.loads(text, object_pairs_hook=_unique)
        need = msg.get("bin", 0)
        if type(need) is not int or need < 0 or (msg["t"] == "ll125_chunk" and need > 65536):
            raise ValueError("invalid attachment size")
        end = nl + 1 + need
        if len(self._buf) < end:
            return None
        att = bytes(self._buf[nl + 1:end])
        self._pos = end
        return msg, att

    def messages(self):
        while True:
            m = self.next_message()
            if m is None:
                return
            yield m

    def pending_bytes(self):
        return len(self._buf) - self._pos


def _token(value, pattern):
    return isinstance(value, str) and re.fullmatch(pattern, value)


class Session:
    """One socket's offer and unfinished transfers. Legacy records pass separately."""

    LIMIT = 64 << 20

    def __init__(self, peer, handlers):
        self.peer = peer
        self.handlers = handlers
        self.binding = {}
        self.jobs = {}

    def dispatch(self, target, msg, att, reset=None):
        kind = msg["t"]
        if kind == "ll125":
            if (msg.get("peer") != self.peer or type(msg.get("v")) is not int or msg["v"] != 1
                    or not _token(msg.get("scene"), r"[A-Za-z0-9_-]{1,128}")
                    or not _token(msg.get("session"), r"[A-Za-z0-9_.:-]{1,64}")
                    or type(msg.get("ready")) is not bool or att):
                raise ValueError("Invalid Live Link session")
            if self.binding and reset:
                reset(target)
            self.jobs.clear()
            self.binding = {k: msg[k] for k in ("peer", "scene", "session")} if msg["ready"] else {}
            target.binding = self.binding.copy()
            target.status125 = "Ready" if self.binding else "Sender busy"
            return
        if kind not in self.handlers and not kind.startswith("ll125") and "session" not in msg:
            target.apply(msg, att)
            return
        self._check(msg)
        if kind == "ll125_chunk":
            record = self._chunk(msg, att)
            if record is None:
                return
            msg, att = record
            self._check(msg)
        feature = msg.get("feature", msg.get("t"))
        if not isinstance(feature, str) or msg.get("t") not in (feature, "ll125_" + feature):
            raise ValueError("Mismatched feature")
        entry = self.handlers.get(feature)
        if not entry or type(msg.get("v")) is not int or msg["v"] != entry[0]:
            raise ValueError("Unsupported Live Link feature or version")
        return entry[1](target, msg, att)

    def _check(self, msg):
        if not self.binding or any(msg.get(k) != v for k, v in self.binding.items()):
            raise ValueError("Stale Live Link session")

    def _chunk(self, msg, att):
        key, rev = msg.get("key"), msg.get("rev")
        offset, total, raw, crc = (msg.get(k) for k in ("offset", "total", "raw", "crc"))
        if (not _token(key, r"[A-Za-z0-9_.:/-]{1,640}") or not _token(rev, r"[1-9][0-9]{0,19}") or int(rev) >= 2**64
                or any(type(n) is not int for n in (offset, total, raw, crc))
                or not 0 < raw <= 65536 or not 0 <= offset < offset + raw <= total <= self.LIMIT
                or not 0 <= crc <= 0xffffffff or msg.get("bin") != len(att)):
            raise ValueError("Invalid transfer header")
        if msg.get("codec") == "rle":
            if len(att) >= raw or len(att) % 2 or 0 in att[::2] or sum(att[::2]) != raw:
                raise ValueError("Invalid run lengths")
            att = b"".join(bytes([value]) * count for count, value in zip(att[::2], att[1::2]))
        elif msg.get("codec") != "raw" or len(att) != raw:
            raise ValueError("Invalid raw chunk")
        rev = int(rev)
        job = self.jobs.get(key)
        if job and (rev < job[0] or (rev == job[0] and job[1:3] != (total, crc))):
            raise ValueError("Stale or inconsistent transfer revision")
        if offset == 0:
            reserved = sum(item[1] for k, item in self.jobs.items() if k != key)
            if (not job and len(self.jobs) >= 64) or total + reserved > self.LIMIT:
                raise ValueError("Transfer budget exhausted")
            data, running = bytearray(), 0
        elif not job or job[0] != rev or len(job[3]) != offset:
            raise ValueError("Out of order transfer")
        else:
            data, running = job[3:]
        running = zlib.crc32(att, running)
        if offset + raw == total and running != crc:
            raise ValueError("Transfer checksum mismatch")
        data.extend(att)
        if len(data) != total:
            self.jobs[key] = (rev, total, crc, data, running)
            return None
        self.jobs.pop(key, None)
        nl = data.find(b"\n", 0, (1 << 20) + 1)
        if nl < 0:
            raise ValueError("Missing transfer header")
        inner = json.loads(data[:nl].decode(), object_pairs_hook=_unique)
        if not isinstance(inner, dict) or "bin" in inner:
            raise ValueError("Invalid inner message")
        return inner, bytes(memoryview(data)[nl + 1:])
