# SPDX-License-Identifier: GPL-2.0-or-later
"""Check fixture consistency without an engine or compiler. Run from repository root."""
import collections
import hashlib
import json
import re
from pathlib import Path

stream = Path("tests/fixtures/livelink_stream.bin").read_bytes()
print(hashlib.sha256(stream).hexdigest())
counts = collections.Counter()
while stream:
    line, lf, stream = stream.partition(b"\n")
    assert lf
    message = json.loads(line)
    counts[message["t"]] += 1
    assert not {"session", "peer", "feature"}.intersection(message)
    size = message.get("bin", 0)
    assert 0 <= size <= len(stream)
    stream = stream[size:]
assert counts["sync"] == counts["sync_end"] > 0
print(sum(counts.values()), "legacy frames")

fixture = Path(__file__).with_name("receiver.cpp").read_text()
pattern = r'const std::string (?:ready|data) = R"\((.*?)\)"'
ready, data = [json.loads(x) for x in re.findall(pattern, fixture)]
keys = ("peer", "scene", "session")
assert all(ready[k] == data[k] for k in keys) and ready["ready"]
for key in keys:
    bad = dict(data)
    bad[key] += "2"
    assert not all(ready[k] == bad[k] for k in keys)
ready["session"] = "s2"
assert ready["session"] != data["session"]
data["session"] = "s2"
assert all(ready[k] == data[k] for k in keys)
print("Fixture positive, mismatch and rollover vectors consistent")
