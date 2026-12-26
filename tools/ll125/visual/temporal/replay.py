# SPDX-License-Identifier: GPL-2.0-or-later
"""Replay separate clock swatches from a trusted instrumented pilot."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import look_proof
from visual import require
import clock_stage

ROW = struct.Struct("<25f")
ROLES = ("sender", "receiver")


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def decode(raw, role, capture_id, tick):
    require(role in ROLES and type(tick) is int and tick in (0, 66)
            and isinstance(capture_id, str) and re.fullmatch("[0-9a-f]{32}", capture_id),
            "invalid clock identity")
    header = f"T1409/1 {role} {capture_id}\n".encode("ascii")
    require(len(raw) == len(header) + 4*ROW.size and raw.startswith(header), "wrong clock swatch")
    rows = list(ROW.iter_unpack(raw[len(header):]))
    for row, seconds in zip(rows, (tick/60, (66-tick)/60, .375, tick/60)):
        require(all(map(math.isfinite, row)) and row[0] == f32(seconds), "wrong applied clock")
        for i in range(8):
            red, green, tag = row[1+i*3:4+i*3]
            code = int(capture_id[i*4:i*4+4], 16)
            if role == "receiver":
                code ^= 65535
            expected = .125 + .5*seconds + i/64
            require(tag == code/65536 and abs(red-expected) <= 2e-6 and abs(green-(1-expected)) <= 2e-6,
                    "wrong shader response")
    require(rows[0] == rows[3] and len({row[1:] for row in rows}) == 3, "clock did not restore")
    return rows


def observations(root, base):
    """The caller must supply a freshly recomputed 1397 identity."""
    ids = look_proof.collect.verify.read(root / "pilot.json")["capture_ids"]
    require(len(ids) == 2 and ids[0] != ids[1], "duplicate clock IDs")
    hashes, frames = {}, []
    for tick, capture_id in zip((0, 66), ids):
        decoded = []
        for role in ROLES:
            folder = root / "run" / str(tick)
            receipt = folder / (role + ".json")
            expected = base["identity"]["originals"][f"{tick}/{role}.json"]
            require(look_proof.frozen.digest(receipt) == expected, "stale clock receipt")
            record = look_proof.collect.verify.read(receipt)
            require(record["capture_id"] == capture_id and record["tick"] == tick
                    and record["shader_time_us"] == tick*1_000_000//60, "unbound clock receipt")
            key = f"{tick}/{role}-clock.bin"
            path = root / "run" / key
            require(path.stat().st_size < 512, "oversized clock swatch")
            hashes[key] = look_proof.frozen.digest(path)
            raw = path.read_bytes()
            require(hashlib.sha256(raw).hexdigest() == hashes[key], "changed swatch")
            decoded.append(decode(raw, role, capture_id, tick))
        for x, y in zip(*decoded):
            require(all(abs(a-b) <= 2e-6 for i, (a, b) in enumerate(zip(x, y))
                        if not i or i % 3), "renderer clock disagreement")
        frames.append(dict(tick=tick, capture_id=capture_id, seconds=[row[0] for row in decoded[0]],
                           first_lane_red={role: [row[1] for row in rows] for role, rows in zip(ROLES, decoded)}))
    return frames, hashes


def replay(root, gallery, revision, editor, unity):
    base = look_proof.replay(root, gallery, revision, editor, unity)
    stamp = clock_stage.verify(root, revision)
    frames, hashes = observations(root, base)
    identity = base["identity"]
    require(all(look_proof.frozen.digest(root / key) == value for key, value in identity["files"].items())
            and look_proof.frozen.receipts(root / "run") == identity["originals"]
            and all(look_proof.frozen.digest(root / "run" / key) == value for key, value in hashes.items())
            and stamp == clock_stage.verify(root, revision), "clock evidence changed")
    for folder in (root / "run", root / "run/0", root / "run/66"):
        require(not any(folder.glob("*.abort")), "aborted clock pilot")
    look_proof.frozen.validate_run(root / "run")
    return dict(version=1, status="blocked", scope="disposable clock swatches only",
                challenge=base["challenge"], joined=revision, editor=editor, unity=unity,
                instrumentation=stamp, files=hashes, frames=frames, blockers=base["blockers"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("gallery", type=Path)
    for key in ("revision", "editor", "unity"):
        parser.add_argument("--" + key, required=True)
    print(look_proof.canonical(replay(**vars(parser.parse_args()))))
