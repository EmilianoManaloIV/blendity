"""Build once and collect two offline observations from trusted scratch commands."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import struct
import uuid
import zlib

import native_check


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "duplicate JSON key")
    return result


def read(path):
    value = json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
    json.dumps(value, allow_nan=False)
    require(isinstance(value, dict), "expected object")
    return value


def digest(path):
    require(path.is_file() and path.stat().st_size, f"missing or empty {path}")
    with path.open("rb") as stream:
        return hash_stream(stream)


def hash_stream(stream):
    h = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1048576), b""):
        h.update(chunk)
    return h.hexdigest()


def inventory(folder):
    files = {}
    for path in folder.rglob("*"):
        require(not path.is_symlink(), f"linked package resource {path}")
        if path.is_file():
            with path.open("rb") as stream:
                files[path.relative_to(folder).as_posix()] = hash_stream(stream)
    return files


def label(value):
    return isinstance(value, str) and value.strip()


def validate(plan):
    target = plan["target"]
    require(target in ("unity", "unreal", "godot", "blender"), "target")
    require(label(plan["profile"]) and re.fullmatch("[0-9a-f]{40}", plan["revision"]), "profile/revision")
    timeout = plan.get("timeout", 1800)
    require(type(timeout) is int and timeout > 0, "timeout")
    for field in ("actions", "bindings"):
        require(isinstance(plan[field], list) and all(map(label, plan[field])), field)
    require(set(plan["actions"]) <= set(plan["bindings"]), "unbound action")
    if "native" in plan:
        native_check.validate_native(plan)
    else:
        state = plan["state"]
        require(isinstance(state, dict) and state, "empty expected state")
        for key, row in state.items():
            require(re.fullmatch(r"v1(/[A-Za-z0-9_-]{1,128}){4}", key), key)
            rev = row["revision"]
            require(re.fullmatch("[1-9][0-9]{0,19}", rev) and int(rev) < 2**64, "identity revision")
            require(label(row["geometry"]) and label(row["lighting"]), "geometry/lighting")
            for field in ("materials", "groups", "overrides"):
                require(isinstance(row[field], list) and all(map(label, row[field])), field)
            require(isinstance(row["lods"], list) and
                    all(type(n) is int and n >= 0 for n in row["lods"]), "lods")
    if target == "blender":
        require(not plan["bindings"] and Path(plan["fixture"]).suffix.lower() == ".blend", "metadata only")
        require("build" not in plan and "entry" not in plan, "reopen fixture directly")
    else:
        entry = Path(plan["entry"])
        require(entry.name and not entry.anchor and ".." not in entry.parts, "invalid entry")
    for step in (["guard", "launch"] if target == "blender" else ["guard", "build", "launch"]):
        argv = plan[step]
        require(isinstance(argv, list) and argv and all(map(label, argv)), step)
    require("{entry}" in plan["launch"], "launch must use entry")


def check_frame(path):
    """Accept non-interlaced 8-bit RGB(A) captures, including all scanlines."""
    data = path.read_bytes()
    require(data.startswith(bytes.fromhex("89504e470d0a1a0a")), "PNG signature")
    offset = 8
    payload = bytearray()
    stride = height = 0
    while True:
        size, kind = struct.unpack_from(">I4s", data, offset)
        end = offset + 8 + size
        crc, = struct.unpack_from(">I", data, end)
        require(zlib.crc32(data[offset + 4:end]) == crc, "PNG checksum")
        block = data[offset + 8:end]
        offset = end + 4
        if not stride:
            require(kind == b"IHDR", "PNG header")
            width, height, depth, color, compression, method, interlace = struct.unpack(">IIBBBBB", block)
            require(0 < width <= 8192 and 0 < height <= 8192, "PNG dimensions")
            require(depth == 8 and color in (2, 6) and not (compression or method or interlace),
                    "expected non-interlaced RGB8 or RGBA8")
            stride = 1 + width * (3 if color == 2 else 4)
        elif kind == b"IDAT":
            payload.extend(block)
        elif kind == b"IEND":
            require(size == 0 and offset == len(data), "PNG end")
            break
        else:
            require(kind == b"PLTE" or kind[0] & 32, "unexpected critical PNG chunk")
    decoder = zlib.decompressobj()
    pixels = decoder.decompress(payload, height * stride + 1)
    require(decoder.eof and not decoder.unused_data and len(pixels) == height * stride,
            "PNG scanline size")
    require(all(value <= 4 for value in pixels[::stride]), "PNG filter")



def check(plan, folder, nonce):
    observed = read(folder / "observation.json")
    if "native" in plan:
        native_check.compare(plan, observed, nonce)
        check_frame(folder / "frame.png")
        return {name: digest(folder / name) for name in ("frame.png", "observation.json")}
    require(observed["nonce"] == nonce and observed["connected"] is False, "stale or connected")
    require(observed["startup_actions"] == [], "startup callbacks")
    require(observed["actions"] == plan["actions"], "unexpected local callbacks")
    checks = ("preview", "metadata") if plan["target"] == "blender" else (
        "movement", "collision", "triggers", "effects")
    for name in checks:
        require(observed["checks"][name] is True, name)
    require(json.dumps(observed["state"], sort_keys=True) ==
            json.dumps(plan["state"], sort_keys=True), "saved state mismatch")
    check_frame(folder / "frame.png")
    require(observed["bindings"] == plan["bindings"], "local bindings changed")
    return {name: digest(folder / name) for name in ("frame.png", "trace.log", "observation.json")}


def execute(plan, root, report):
    validate(plan)
    package = root / "package"
    package.mkdir()
    blender = plan["target"] == "blender"
    fixture = Path(plan["fixture"]).resolve()
    entry = fixture if blender else package / plan["entry"]
    inputs = [fixture, Path(plan["bridge"]).resolve()]
    report["inputs"] = {str(p): digest(p) for p in inputs}
    env = dict(os.environ, BLENDITY_PACKAGE=str(package), BLENDITY_FIXTURE=str(fixture))
    if "native" in plan:
        require(digest(fixture) == plan["fixture_sha256"], "wrong saved fixture")
        env["BLENDITY_GROUP"] = next(iter(plan["bindings"]), "")

    def invoke(step, log):
        args = [s.replace("{package}", str(package)).replace("{entry}", str(entry)).replace("{run}", str(log.parent))
                for s in plan[step]]
        record = dict(command=args, log=str(log))
        report["commands"].append(record)
        with log.open("xb") as stream:
            with subprocess.Popen(args, env=env, stdout=stream, stderr=subprocess.STDOUT) as child:
                record["pid"] = child.pid
                try:
                    record["exit"] = child.wait(timeout=plan.get("timeout", 1800))
                except BaseException:
                    child.kill()
                    raise
                require(child.returncode == 0, f"{step} failed, see {log}")

    invoke("guard", root / "before.log")
    if not blender:
        invoke("build", root / "build.log")
        require(package.resolve() == package and package in entry.resolve().parents, "outside package")
    report["entry"] = digest(entry)
    report["files"] = inventory(package)
    for index in ("1", "2"):
        folder = root / index
        folder.mkdir()
        nonce = uuid.uuid4().hex
        env.update(BLENDITY_NONCE=nonce, BLENDITY_FRAME=str(folder / "frame.png"),
                   BLENDITY_TRACE=str(folder / "trace.log"),
                   BLENDITY_OBSERVATION=str(folder / "observation.json"))
        invoke("guard", folder / "before.log")
        invoke("launch", folder / "launch.log")
        invoke("guard", folder / "after.log")
        report[index] = check(plan, folder, nonce)
        require(report["files"] == inventory(package), "package changed")
        require(report["inputs"] == {str(p): digest(p) for p in inputs}, "input changed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    root = args.output.resolve()
    if root.exists():
        parser.error("use a fresh output directory")
    root.mkdir(parents=True)
    report = dict(status="failed", commands=[], cwd=os.getcwd())
    try:
        report["plan"] = read(args.plan)
        execute(report["plan"], root, report)
        report["status"] = "observations matched"
        return 0
    except (Exception, KeyboardInterrupt) as error:
        report["error"] = repr(error)
        print(repr(error), file=sys.stderr)
        return 1
    finally:
        (root / "report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
