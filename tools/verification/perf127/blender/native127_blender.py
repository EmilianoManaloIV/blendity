# SPDX-License-Identifier: GPL-2.0-or-later
"""Q4 windowed Blender receiver. Never import bpy in the measurement driver."""
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import subprocess
import time

SETTINGS = "Blender factory startup, 1280x900, orthographic front, wireframe X-ray, distance 14"
OWNERS = [10, 11, 12, 13, 14, 15, 20, 21, 22, 23]


def require(ok, message):
    if not ok:
        raise ValueError(message)


def bridge_digest(folder):
    """Hash the staged package, excluding Python bytecode and the external probe."""
    folder = Path(folder).resolve(strict=True)
    h = hashlib.sha256()
    for path in sorted(folder.rglob("*")):
        if "__pycache__" in path.parts or path.suffix == ".pyc":
            continue
        require(not path.is_symlink() and not getattr(path, "is_junction", lambda: False)(), "linked package")
        if path.is_file():
            h.update(path.relative_to(folder).as_posix().encode() + b"\0")
            h.update(hashlib.sha256(path.read_bytes()).digest())
    return h.hexdigest()


def write(path, data):
    tmp = path.with_suffix(".pending")
    with tmp.open("x", encoding="utf8") as f:
        json.dump(data, f, allow_nan=False)
    tmp.rename(path)


def validate(row, request, frame, revision):
    require(all(row[k] == v for k, v in request.items()), "foreign Blender evidence")
    require(type(row["frame"]) is int and row["frame"] > frame, "stale draw")
    require(type(row["revision"]) is int and row["revision"] > 0, "missing mesh revision")
    if request["stage"] in (0, 11):
        require(not revision or revision == row["revision"], "unrequested mesh change")
    else:
        require(row["revision"] > revision, "stale mesh revision")
    require(math.isclose(row["visible_x"], request["target"], abs_tol=1e-5), "wrong vertex")
    require(row["owners"] == OWNERS, "incomplete room")
    for key in ("meshes", "materials", "textures"):
        ids = row[key]
        require(isinstance(ids, list) and len(ids) >= (2 if key == "textures" else 10)
                and all(isinstance(i, str) and i.strip() for i in ids), "missing " + key)


class Receiver:
    def __init__(self, root, side, runtime, run_id, env):
        require(side in ("baseline", "candidate"), "unknown side")
        self.env, self.runtime, self.run = env, runtime, run_id
        self.deadline = int(env["BLENDITY_MEASURE_DEADLINE_NS"])
        self.source = Path(env["BLENDITY_MEASURE_BLENDER_" + side.upper()])
        require(self.source.is_absolute() and (self.source / "__init__.py").is_file(), "missing package")
        self.root = Path(root).resolve(strict=True)
        self.folder = self.root / "blender"
        self.package = self.folder / "blendity_livelink"
        self.child = self.pending = self.recovery = None
        self.stage = self.frame = self.revision = 0

    def __enter__(self):
        require(not self.folder.is_relative_to(self.source.resolve()), "recursive staging")
        self.folder.mkdir()
        self.hash = bridge_digest(self.source)
        shutil.copytree(self.source, self.package, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        require(bridge_digest(self.package) == self.hash, "bridge drift")
        return self

    def settings(self):
        return SETTINGS

    def _read(self, name, timeout):
        end = min(self.deadline, time.monotonic_ns() + int(timeout * 1e9))
        path = self.folder / name
        while time.monotonic_ns() < end:
            if (self.folder / "error.json").exists():
                raise RuntimeError((self.folder / "error.json").read_text(encoding="utf8"))
            require(self.child.poll() is None, "Blender exited, inspect blender/output.log")
            if path.is_file():
                received = time.monotonic_ns()
                row = json.loads(path.read_text(encoding="utf8"))
                require(row["run"] == self.run and row["pid"] == self.child.pid, "wrong receiver")
                return row, received
            time.sleep(.001)
        raise TimeoutError(name)

    def pair(self, port):
        pair = self.env["BLENDITY_MEASURE_PAIR"]
        require(re.fullmatch(r"[\w-]{1,128}/[\w-]{1,128}/[\w-]{1,128}", pair, re.ASCII), "invalid pair")
        require(type(port) is int and 0 < port < 65536 and self.child is None, "invalid port or duplicate launch")
        require(time.monotonic_ns() < self.deadline, "slot expired")
        # The old disk-only driver passes through the host application directories.
        # Require the per-trial profile supplied by the recovery-aware Q1 driver.
        for key, name in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
            expected = self.root / "profile" / "AppData" / name
            require(self.env.get(key) and Path(self.env[key]).resolve() == expected and expected.is_dir(),
                    "expected isolated driver " + key)
        config = dict(port=port, run=self.run, deadline=self.deadline, digest=self.hash)
        write(self.folder / "config.json", config)
        env = {k: v for k, v in self.env.items() if not k.upper().startswith(("BLENDER_", "PYTHON"))
               and k.upper() not in ("APPDATA", "LOCALAPPDATA", "HOME", "USERPROFILE")}
        profile = self.folder / "profile"
        profile.mkdir()
        env.update(HOME=str(profile), USERPROFILE=str(profile))
        for key, name in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
            directory = profile / "AppData" / name
            directory.mkdir(parents=True)
            env[key] = str(directory)
        env["BLENDITY_MEASURE_PAIR"] = pair
        for key in ("CONFIG", "SCRIPTS", "DATAFILES", "EXTENSIONS", "CACHE"):
            directory = self.folder / key.lower()
            directory.mkdir()
            env["BLENDER_USER_" + key] = str(directory)
        args = [self.runtime["path"], "--factory-startup", "--disable-autoexec", "--window-geometry",
                "20", "20", "1280", "900", "--python-exit-code", "1", "--python",
                str(Path(__file__).with_name("wall_frame.py").resolve()), "--", str(self.folder)]
        with (self.folder / "output.log").open("xb") as log:
            self.child = subprocess.Popen(args, cwd=self.folder, env=env, stdout=log, stderr=subprocess.STDOUT)
        row, _ = self._read("connected.json", 60)
        require(row["version"] == self.runtime["version"] and row["settings"] == SETTINGS
                and row["digest"] == self.hash, "receiver drift")

    def bridge_sha256(self):
        require(self.stage == 12 and bridge_digest(self.package) == self.hash, "incomplete or changed bridge")
        return self.hash

    def _arm(self, token, target):
        require(self.pending is None and self.child is not None and time.monotonic_ns() < self.deadline,
                "receiver not ready")
        require(self.recovery is None, "driver skipped Blender recovery observation")
        self.pending = dict(stage=self.stage, target=target, token=token, run=self.run, pid=self.child.pid,
                            previous=self.revision)
        write(self.folder / f"arm-{self.stage}.json", self.pending)

    def arm(self, token, owner, mesh, vertex, target):
        require(1 <= self.stage <= 10 and token == f"{self.run}-{self.stage}" and
                (owner, mesh, vertex, target) == (10, 0, 0, -1.49 if self.stage % 2 else -1.5), "wrong edit")
        self._arm(token, target)

    def wait_visible(self, token, timeout):
        require(self.pending and self.pending["token"] == token, "unarmed token")
        row, received = self._read(f"frame-{self.stage}.json", timeout)
        validate(row, self.pending, self.frame, self.revision)
        result = dict(row, verified=True, visible_ns=received)
        write(self.folder / f"receipt-{self.stage}.json", result)
        self.frame, self.revision = row["frame"], row["revision"]
        self.pending = None
        self.stage += 1
        return result

    def settled_assets(self):
        require(self.stage in (0, 11), "unexpected inventory")
        token = f"{self.run}-inventory-{self.stage}"
        self._arm(token, -1.5)
        row = self.wait_visible(token, 60)
        embedded = row["embedded"]
        require(type(embedded["index_utf8_bytes"]) is int and embedded["index_utf8_bytes"] > 0
                and type(embedded["recovery_meshes"]) is int and embedded["recovery_meshes"] >= 0,
                "missing Blender catalog evidence")
        self.recovery = dict(disk_cache_bytes=None, cache_root=str(self.root / "recovery"),
                             storage="embedded_blender_catalog", embedded=embedded,
                             run_id=row["run"], verified=row["verified"],
                             stage=row["stage"], revision=row["revision"])
        return {key: row[key] for key in ("meshes", "materials", "textures")}

    def recovery_observation(self):
        require(self.recovery is not None, "no settled Blender catalog observation")
        result, self.recovery = self.recovery, None
        return result

    def __exit__(self, *exc):
        if self.child is not None:
            (self.folder / "close").touch()
            require(self.child.wait(timeout=15) == 0 or exc[0] is not None, "Blender close failed")


def receiver(root, side, runtime, run_id, env):
    return Receiver(root, side, runtime, run_id, env)
