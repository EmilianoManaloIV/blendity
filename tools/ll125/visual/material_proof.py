# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only, blocked material evidence for a trusted frozen Mansion pilot."""
import argparse
import hashlib
from pathlib import Path
import re

import frozen
import look_proof
import urp_evidence as urp
from visual import require

ROLES = (("reference", "sender", "sender-slots-v1", "default"),
         ("destination", "receiver", "unity-renderers-v1", "linked-lit"))
SHA = r"[0-9a-f]{64}"


def _rows(folder, frame, role, observer, assignment):
    receipt = frame["transaction"][role]
    path = folder / (role + "-materials.txt")
    require(path.absolute() == path.resolve(strict=True) and path.is_file()
            and path.stat().st_size <= 1024, "invalid material report")
    raw = path.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    require(digest == receipt["state_before"] == receipt["state_after"], "material fingerprint")
    lines = raw.decode("ascii").split("\n")
    require(len(lines) == 4 and not lines[-1], "material report framing")
    capture = receipt["capture_id"]
    require(re.fullmatch("[0-9a-f]{32}", capture) and
            re.fullmatch(observer + " " + capture + " " + SHA, lines[0]), "observer or capture")
    stamps = []
    keys = set()
    for line, (owner, triangles) in zip(lines[1:3], ((10, 120), (11, 108))):
        fields = line.split(" ")
        require(len(fields) == 6 and fields[:5] == [str(owner), "0", "1", str(triangles), assignment],
                "owner, slot, key, triangle count or override")
        keys.add(fields[2])
        stamp = fields[-1]
        if role == "sender":
            require(re.fullmatch(r"0|[1-9][0-9]{0,19}", stamp) and int(stamp) < 2**64, "export stamp")
        else:
            state = frame["applied"]
            urp.exact(state["materialKey"], int(fields[2]), "applied material key")
            require(re.fullmatch(SHA, stamp) and stamp == state["material"] and
                    state["state"] == digest and state["capture_id"] == capture, "unbound Unity material")
        stamps.append(stamp)
    require(stamps[0] == stamps[1], "different surfaces for one key")
    return dict(observer=observer, materials=sorted(keys), overrides=[]), stamps[0], lines[0].split(" ")[2]


def _read(folder, frame):
    inventory, stamps, bases = {}, {}, {}
    for side, role, observer, assignment in ROLES:
        inventory[side], stamps[side], bases[side] = _rows(folder, frame, role, observer, assignment)
    return inventory, stamps, bases


def observations(folder, frame):
    """Material fields only. Caller supplies a verified frozen.audit frame."""
    return _read(folder, frame)[0]


def replay(root, gallery, revision, editor, unity):
    run = root / "run"
    proof = look_proof.replay(root, gallery, revision, editor, unity)
    originals = proof["identity"]["originals"]
    require(frozen.receipts(run) == originals, "pilot changed before material validation")
    frames = []
    first = previous = None
    for tick, shot in zip(frozen.TICKS, frozen.validate_run(run)):
        folder = run / str(tick)
        state = frozen.collect.verify.read(folder / "receiver-state.json")
        inventory, stamps, bases = _read(folder, dict(transaction=shot, applied=state))
        # The nonce also changes the outer digest. Check the original frozen
        # state independently so it cannot be replayed under a fresh nonce.
        if previous is not None:
            require(all(bases[side] != previous[side] for side in bases), "stale underlying state")
        previous = bases
        if first is None:
            first = stamps
        require(stamps == first, "material changed across wall edit")
        files = {role + "-materials.txt": shot[role]["state_before"] for _, role, _, _ in ROLES}
        frames.append(dict(tick=tick, capture_id=shot["sender"]["capture_id"], files=files,
                           observations=inventory, stamps=stamps, bases=bases))
    require(len(frames) == 2 and frozen.receipts(run) == originals, "changed pilot evidence")
    frozen.validate_run(run)
    for frame in frames:
        for name, digest in frame["files"].items():
            require(frozen.digest(run / str(frame["tick"]) / name) == digest, "changed material report")
    return dict(version=1, status="blocked", scope="material assignments only",
                joined=revision, challenge=proof["challenge"], frames=frames)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("gallery", type=Path)
    for option in ("revision", "editor", "unity"):
        parser.add_argument("--" + option, required=True)
    print(look_proof.canonical(replay(**vars(parser.parse_args()))))
