# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic strict records and relay checkpoints for qualification tests."""
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "live"))
try:
    from test_live import REV, fixture, v, write
finally:
    sys.path.pop(0)


def connection(folder, app, index, types):
    data = b"".join(b'{"t":"delete","id":13}\n' if kind == "delete" else
                    b'{"t":"' + kind.encode() + b'"}\n' for kind in types)
    (folder / f"{app}-{index}.bin").write_bytes(data)
    return dict(peer=app, scene="b-" + folder.name, connected=1, session=app + str(index),
                sync=True, frames=len(types), transforms=types.count("transform"),
                deletes=types.count("delete"), sha256=hashlib.sha256(data).hexdigest())


def relay(folder, times):
    folder.mkdir(parents=True)
    peers = {app: [connection(folder, app, 0, ["sync"])] for app in v.APPS}
    for stage in ("isolated", "up", "deleted", "end"):
        if stage == "up":
            for app in peers:
                if app != "unity":
                    peers[app][0] = connection(folder, app, 0, ["sync", "transform"])
        if stage == "deleted":
            peers["unity"].append(connection(folder, "unity", 1, ["sync"]))
        if stage == "end":
            for app in peers:
                types = ["sync", "delete"] if app == "unity" else ["sync", "transform", "delete"]
                peers[app][-1] = connection(folder, app, int(app == "unity"), types)
        ms = {k: t for k, t in times.items() if t <= times[stage]}
        write(folder / (stage + ".json"), dict(ms=ms, connections=peers, drop="unity"))


def plans():
    # Private original gallery scenes are unavailable in synthetic tests.
    return {scene: hashlib.sha256(json.dumps(plan(scene)).encode()).hexdigest()
            for scene in v.SCENES}


def plan(scene):
    raw = json.dumps({"id": scene}).encode()
    return dict(id=scene, sha256=hashlib.sha256(raw).hexdigest())


def capture(base):
    strict, gallery, wire = base / "strict", base / "gallery", base / "wire"
    strict.mkdir(parents=True)
    gallery.mkdir()
    for scene in v.SCENES:
        fixture(strict, scene)
        for ext in ("scene", "json"):
            path = strict / f"{scene}.{ext}"
            path.rename(gallery / path.name)
        path = gallery / f"{scene}.json"
        write(path, plan(scene))
        source = strict / scene / "source.json"
        record = v.read(source)
        record["inputs"]["json"] = v.digest(path)
        write(source, record)
        relay(wire / scene, record["ms"])
    return v.verify(strict, gallery, REV, wire)


if __name__ == "__main__":
    import qualify
    qualify.LIVE_PLANS = plans()
    sys.exit(qualify.main())
