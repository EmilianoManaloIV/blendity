# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only packaged lobby verification. See README.md for the adapter contract."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique(pairs):
    require(len(dict(pairs)) == len(pairs), "duplicate JSON key")
    return dict(pairs)


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)


def write(path, data):
    path.write_text(json.dumps(data, indent=2, allow_nan=False), encoding="utf-8")


def digest(path):
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1048576), b""):
            sha.update(block)
    return sha.hexdigest()


def sidecars(root):
    # Include Unity player data and Unreal staged binaries and cooked content.
    files = {}
    for path in root.rglob("*"):
        rel = path.relative_to(root)
        if rel.parts[0] in ("scratch", "lobby-project") or "Saved" in rel.parts:
            continue
        if (rel.parts[0] == "player_Data" or path.suffix.lower() in
                {".pak", ".utoc", ".ucas", ".dll", ".pck", ".exe"}) and path.is_file():
            files[rel.as_posix()] = digest(path)
    return files


def sample(scene):
    members = []
    for box in scene["boxes"]:
        low, high = box["bounds"][:3], box["bounds"][3:]
        center = [(a+b)/2 for a, b in zip(low, high)]
        members.append(dict(id=box["part"], owner=box["owner"], part="0", source="0",
                            enabled=True, shape="box", half=[(b-a)/2 for a, b in zip(low, high)],
                            local=[1,0,0,0, 0,1,0,0, 0,0,1,0, *center,1]))
    updates = []
    for seq in ("1", "2"):
        effects = [dict(id=i, label=key, purpose="trigger", key=key, version=1, fields={})
                   for i, key in (("42", "lobby.bound"),
                                  ("43", "lobby.old" if seq == "1" else "lobby.unbound"))]
        effects.append(dict(id="44", label="Audio", purpose="audio", key="lobby.audio",
                            version=1, fields={"gain": {"type": "number", "value": 0.5}}))
        updates.append(dict(t="vg1", op="set", group="100", seq=seq, index=0, count=1,
                            name="Lobby", enabled=True, priority=0, weight=1, distance=1,
                            transition=0, mask=4294967295, actors=True, cameras=True,
                            listeners=True, color=[1,0,0,1], profiles=["42","43","44"],
                            effects=effects, members=members))
    return dict(updates=updates, actors=scene["actors"])


def equal(a, b):
    if type(b) in (int, float):
        return type(a) in (int, float) and a == b
    if type(a) != type(b):
        return False
    if isinstance(b, dict):
        return a.keys() == b.keys() and all(equal(a[k], v) for k, v in b.items())
    if isinstance(b, list):
        return len(a) == len(b) and all(equal(x, y) for x, y in zip(a, b))
    return a == b


def check(result, phase, engine, update, expected):
    if engine == "blender":
        require(equal(result["groups"], [update]), "saved metadata changed")
        return
    profiles = [[p["id"], p["purpose"], p["version"], p["key"]] for p in update["effects"]]
    require(result["group"] == update["group"], "group ID changed")
    require(equal(result["profiles"], profiles), "stale or missing profiles")
    require(result["handlers"] == ["lobby.bound"], "handler binding changed")
    if phase == "bake":
        require(result["actions"] == [], "actions on sync")
        return
    require(equal(result["events"], expected["events"]), "event order/count")
    require(equal(result["actions"], [row + ["lobby.bound"] for row in expected["events"]]),
            "missing, extra or unbound action")
    (actor, group, samples), = result["weights"]
    (want_actor, want_group, want), = expected["weights"]
    require((actor, group) == (want_actor, want_group) and len(samples) == len(want),
            "weight identity or count")
    for tick, (value, target) in enumerate(zip(samples, want)):
        require(type(value) in (int, float) and math.isclose(value, target, abs_tol=1e-4),
                f"weight at tick {tick}: {value} expected {target}")


def pipeline(engine, config, root, data, expected, record):
    root.mkdir()
    blender = engine == "blender"
    artifact = root / ("scene.blend" if blender else "player.exe")
    source = root / "input.json"
    write(source, data)
    for phase in (["bake", "reopen"] if blender else ["bake", "offline", "restart"]):
        record["phase"] = phase
        result = root / (phase + ".json")
        require(not result.exists(), "stale result")
        argv = config["build" if phase == "bake" else "run"]
        require(isinstance(argv, list) and argv and all(isinstance(a, str) for a in argv),
                "expected argv array")
        argv = [a.replace("{artifact}", str(artifact)) for a in argv]
        if phase != "bake" and not blender:
            require(Path(argv[0]) == artifact, "must launch packaged executable directly")
        env = dict(os.environ, VG_PHASE=phase, VG_ARTIFACT=str(artifact), VG_RESULT=str(result))
        if phase == "bake":
            env["VG_INPUT"] = str(source)
            stream = root / "lobby.stream"
            owner = dict(t="object", id=10, name="Lobby", parent=0, kind="empty", active=True,
                         position=[0]*3, rotation=[0,0,0,1], scale=[1]*3, materials=[])
            stream.write_bytes(b"".join((json.dumps(msg, separators=(",", ":")) + "\n").encode()
                                        for msg in [owner, *data["updates"]]))
            env["VG_STREAM"] = str(stream)
        else:
            env.pop("VG_INPUT", None)
            env.pop("VG_STREAM", None)
        if blender:
            for key in ("APPDATA LOCALAPPDATA BLENDER_USER_CONFIG BLENDER_USER_SCRIPTS "
                        "BLENDER_USER_DATAFILES BLENDER_USER_EXTENSIONS BLENDITY_PREFS_DIR "
                        "TEMP TMP HOME USERPROFILE").split():
                folder = root / phase / key
                folder.mkdir(parents=True)
                env[key] = str(folder)
            env.update(PYTHONDONTWRITEBYTECODE="1", CUDA_VISIBLE_DEVICES="-1", OMP_NUM_THREADS="1")
        with (root / (phase + ".log")).open("wb") as log:
            subprocess.run(argv, env=env, cwd=root, stdout=log, stderr=subprocess.STDOUT,
                           check=True, timeout=3600)
        require(artifact.stat().st_size > 0, "empty artifact")
        sha = digest(artifact)
        require(record.setdefault("sha256", sha) == sha, "artifact changed")
        if not blender:
            files = sidecars(root)
            require(record.setdefault("files", files) == files, "packaged data changed")
        check(read(result), phase, engine, data["updates"][-1], expected)
        if phase == "bake":
            source.rename(root / "bake-input.json")
    record["status"] = "pass"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", required=True)
    for name in ("fixture", "config", "out"):
        parser.add_argument("--" + name, required=True, type=Path)
    args = parser.parse_args()
    require(re.fullmatch("[a-f0-9]{40}", args.revision), "full candidate SHA required")
    fixture = args.fixture
    sha = digest(fixture)
    require(fixture.name == "lobby.json" and
            sha == read(fixture.with_name("manifest.json"))["files"]["lobby.json"],
            "expected manifest-verified lobby")
    scene = read(fixture)
    data = sample(scene)
    config = read(args.config)
    require(isinstance(config, dict), "expected pipeline object")
    root = args.out.resolve()
    root.mkdir(parents=True)
    write(root / "candidate.json", dict(revision=args.revision, fixture=sha,
                                        config=digest(args.config)))
    report = {}
    for engine in ("unity", "unreal", "godot", "blender"):
        record = report[engine] = dict(status="unavailable", reason="no configuration")
        if engine in config:
            record.clear()
            record["status"] = "fail"
            try:
                pipeline(engine, config[engine], root / engine, data, scene["expected"], record)
            except (OSError, subprocess.SubprocessError, ValueError, KeyError, TypeError,
                    IndexError, OverflowError) as exc:
                record["reason"] = str(exc)
        print(engine, record["status"], record.get("reason", ""))
        write(root / "report.json", report)
    return int(any(r["status"] != "pass" for r in report.values()))


if __name__ == "__main__":
    sys.exit(main())
