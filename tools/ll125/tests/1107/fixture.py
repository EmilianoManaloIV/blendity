# SPDX-License-Identifier: GPL-2.0-or-later
"""Check sender fixture compatibility with 1107 limits without an editor."""
import hashlib
import json
from pathlib import Path

data = (Path(__file__).resolve().parents[4] / "tests/fixtures/livelink_stream.bin").read_bytes()


def replay(raw):
    position = messages = commits = 0
    expected = None
    ids = set()
    while position < len(raw):
        end = raw.index(b"\n", position)
        assert end - position <= 4 << 20
        header = json.loads(raw[position:end])
        count = header.get("bin", 0)
        assert type(count) is int and 0 <= count <= 64 << 20
        position = end + count + 1
        assert position <= len(raw)
        messages += 1
        if header["t"] == "sync":
            ids.clear()
            expected = header["objects"]
            assert 0 <= expected <= 100000
        elif header["t"] == "object" and expected is not None:
            assert 0 < header["id"] < 2**53 and header["id"] not in ids
            ids.add(header["id"])
        elif header["t"] == "sync_end":
            assert len(ids) == expected
            commits += 1
            expected = None
    return messages, commits


print(hashlib.sha256(data).hexdigest(), replay(data))
assert replay(data)[1] > 0
assert replay(data[:data.index(b'{"t":"sync_end"')])[1] == 0
