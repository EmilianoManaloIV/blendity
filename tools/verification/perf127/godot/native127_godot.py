# SPDX-License-Identifier: GPL-2.0-or-later
"""Q1/Q4 windowed receiver, isolated from the installed Godot project."""
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import time

HERE = Path(__file__).resolve().parent
SETTINGS = "Godot gl_compatibility windowed 960x540 camera(1.5,1.5,0) +Z 75deg paired C5"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def manifest(source):
    entries = {}
    for path in sorted(source.rglob("*")):
        require(not path.is_symlink() and not getattr(path, "is_junction", lambda: False)(), "linked bridge entry")
        if path.is_file():
            entries[path.relative_to(source).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    require({"link_client.gd", "project_sync.gd", "link_glb.gd"} <= entries.keys(), "incomplete bridge")
    return entries


def digest(entries):
    return hashlib.sha256(json.dumps(entries, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def bridge_digest(path):
    return digest(manifest(Path(path)))


def validate(row, run, step, frame, revision, x):
    require(row["run"] == run and row["step"] == step, "foreign observation")
    require(type(row["frame"]) is int and row["frame"] > frame, "stale frame")
    value = row["x"]
    require(type(value) in (int, float) and math.isclose(value, x, abs_tol=1e-5), "unexpected displayed X")
    require(re.fullmatch(r"0|[1-9][0-9]{0,19}", row["revision"]), "invalid revision")
    current = int(row["revision"])
    require(current < 2**64 and (current > revision if step.startswith("edit") else current >= revision),
            "stale revision")
    for key, minimum in (("meshes", 10), ("materials", 10), ("textures", 2)):
        ids = row[key]
        require(isinstance(ids, list) and len(ids) >= minimum and
                all(isinstance(i, str) and i.strip() for i in ids), "missing " + key)
    return current


def isolation(root, env):
    # Repeat the shared guard before staging, while the sender is still closed.
    import native127_adapter as host
    require(host.preflight() is not False, "unverified Windows reservation")
    host.check_profile(root, env)
    profile = env.get("BLENDITY_MEASURE_WINDOWS_PROFILE")
    require(profile and profile == os.environ.get("BLENDITY_MEASURE_WINDOWS_PROFILE")
            and env["BLENDITY_MEASURE_DEADLINE_NS"] == os.environ.get("BLENDITY_MEASURE_DEADLINE_NS"),
            "unverified Windows reservation")
    return profile


def catalog_inventory(cache, user, evidence):
    require(cache.resolve(strict=True) == cache and user.resolve(strict=True) == user
            and cache in user.parents and user.is_dir(), "unexpected Godot user directory")
    scope = evidence["scope"]
    rows = evidence["files"]
    require(re.fullmatch("[a-f0-9]{32}", scope) and isinstance(rows, dict) and rows,
            "empty or invalid Godot catalog")
    catalog = user / "Blendity126" / scope
    observed = {}
    pending = [cache]
    while pending:
        path = pending.pop()
        info = path.lstat()
        require(not stat.S_ISLNK(info.st_mode) and not
                (getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT),
                "linked recovery path")
        if stat.S_ISDIR(info.st_mode):
            pending.extend(path.iterdir())
            continue
        require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1, "unexpected recovery file")
        if path == user / ".gdignore":
            continue
        require(catalog in path.parents, "foreign recovery file")
        key = path.relative_to(catalog).as_posix()
        require(re.fullmatch(r"(Recovery/)?(Meshes|Textures/(Color|Normal|Masks))/[0-9a-f]{64}-[1-9][0-9]{0,19}\.bin",
                             key) and 0 < info.st_size <= 16777216, "invalid catalog payload")
        observed[key] = {"size": info.st_size, "digest": hashlib.sha256(path.read_bytes()).hexdigest()}
    require(observed == rows, "catalog content mismatch")
    return dict(cache_root=str(cache), catalog_files=len(observed),
                disk_cache_bytes=sum(item["size"] for item in observed.values()))


class Receiver:
    def __init__(self, root, side, runtime, run_id, env):
        self.root, self.side, self.runtime = Path(root), side, runtime
        self.run, self.env = run_id, env
        self.deadline = int(env["BLENDITY_MEASURE_DEADLINE_NS"])
        self.project = self.root / "godot"
        self.events = self.root / "godot-events"
        self.cache = self.root / "recovery"
        self.process = self.pending = self.loaded = None
        self.index, self.frame, self.revision = 0, -1, 0
        self.x = -1.5
        self.tokens = set()
        self.started = False
        self.catalog = self.profile = None

    def __enter__(self):
        require(self.side in ("baseline", "candidate") and self.root.is_absolute()
                and self.root.resolve() == self.root and self.cache.resolve() == self.cache
                and self.cache.is_dir() and not any(self.cache.iterdir()), "fresh trial required")
        self.profile = isolation(self.root, self.env)
        source = Path(self.env["BLENDITY_MEASURE_GODOT_" + self.side.upper()])
        require(source.is_absolute() and source.resolve() == source and self.root not in source.parents
                and source not in self.root.parents and source != self.root, "isolated bridge required")
        self.entries = manifest(source)
        self.project.mkdir()
        self.events.mkdir()
        bridge = self.project / "addons/blendity_livelink"
        shutil.copytree(source, bridge)
        require(self.entries == manifest(bridge), "bridge copy mismatch")
        for name in ("room.tscn", "project.godot", "observe.gd"):
            shutil.copyfile(HERE / name, self.project / name)
        self._write("manifest", self.entries)
        return self

    def settings(self):
        return SETTINGS

    def bridge_sha256(self):
        require(self.loaded == self.entries, "bridge has not attested")
        return digest(self.loaded)

    def _write(self, name, data):
        temp = self.events / (name + ".part")
        with temp.open("x", encoding="utf-8") as out:
            json.dump(data, out)
        temp.rename(temp.with_suffix(".json"))

    def _read(self, name, timeout):
        limit = min(self.deadline, time.monotonic_ns() + int(timeout * 1e9))
        path = self.events / (name + ".json")
        while time.monotonic_ns() < limit:
            require(self.process.poll() is None, "receiver exited, see godot.log")
            if path.is_file():
                data = json.loads(path.read_text(encoding="utf-8"))
                stamp = time.monotonic_ns()
                require(stamp < limit, "late observation")
                return data, stamp
            time.sleep(.001)
        raise TimeoutError(name)

    def pair(self, port):
        require(self.process is None and type(port) is int and 0 < port <= 65535, "invalid relay")
        pair = self.env["BLENDITY_MEASURE_PAIR"]
        require(re.fullmatch(r"[a-zA-Z0-9_-]{1,128}(/[a-zA-Z0-9_-]{1,128}){2}", pair), "invalid scope")
        remaining = (self.deadline - time.monotonic_ns()) // 1_000_000
        require(remaining > 5000, "insufficient slot")
        require(self.profile and self.env.get("BLENDITY_MEASURE_WINDOWS_PROFILE") == self.profile
                and self.cache.resolve(strict=True) == self.cache and not any(self.cache.iterdir()),
                "receiver isolation changed")
        env = dict(self.env)
        for key in ("USERPROFILE", "HOME"):
            env[key] = str(self.root / "godot-home")
        (self.root / "godot-home").mkdir()
        for key in ("TEMP", "TMP", "TMPDIR"):
            env[key] = str(self.root / "godot-temp")
        (self.root / "godot-temp").mkdir()
        for key in ("APPDATA", "XDG_DATA_HOME"):
            env[key] = str(self.cache)
        for key in ("LOCALAPPDATA", "XDG_CACHE_HOME", "XDG_CONFIG_HOME"):
            folder = self.root / ("godot-" + key)
            folder.mkdir()
            env[key] = str(folder)
        env.update(PROBE_RUN=self.run, PROBE_DIR=self.events.as_posix(), PROBE_PORT=str(port),
                   PROBE_PAIR=pair, PROBE_CACHE=self.cache.as_posix(), PROBE_MS=str(remaining - 3000))
        with (self.root / "godot.log").open("xb") as log:
            self.process = subprocess.Popen([self.runtime["path"], "--path", str(self.project),
                                             "--rendering-method", "gl_compatibility", "--windowed"],
                                            cwd=self.project, env=env, stdout=log, stderr=subprocess.STDOUT)
        info, _ = self._read("paired", 45)
        require(info["run"] == self.run and info["pid"] == self.process.pid
                and info["scope_digest"] == hashlib.sha256(pair.encode()).hexdigest()
                and info["version"] == self.runtime["version"] and info["files"] == self.entries,
                "loaded receiver mismatch")
        self.user = Path(info["user_dir"])
        require(self.cache in self.user.parents and self.user.resolve(strict=True) == self.user,
                "Godot user data escaped recovery")
        self.loaded = info["files"]

    def _observe(self, step, x, timeout):
        row, stamp = self._read(step, timeout)
        revision = validate(row, self.run, step, self.frame, self.revision, x)
        self.frame, self.revision = row["frame"], revision
        self._write("receipt-" + step, dict(visible_ns=stamp, observation=row))
        return row, stamp

    def settled_assets(self):
        require(self.loaded and not self.pending and (not self.started or self.index == 10), "unexpected settle")
        step = "after" if self.started else "before"
        self._write("request-" + step, {"step": step})
        row, _ = self._observe(step, self.x, 45)
        self.catalog = row["catalog"]
        self._write("recovery-" + step, self.recovery_observation())
        self.started = True
        return {k: row[k] for k in ("meshes", "materials", "textures")}

    def recovery_observation(self):
        require(self.loaded and self.catalog and not self.pending and self.process.poll() is None,
                "missing live recovery observation")
        return catalog_inventory(self.cache, self.user, self.catalog)

    def arm(self, token, owner, mesh, vertex, target):
        require(self.started and not self.pending and self.index < 10 and token and token not in self.tokens
                and (owner, mesh, vertex) == (10, 0, 0) and target == (-1.49 if self.index % 2 == 0 else -1.5),
                "unexpected edit")
        step = f"edit{self.index + 1}"
        self.catalog = None
        self._write("request-" + step, dict(step=step, token=token))
        ack, _ = self._read("armed-" + step, 10)
        require(ack == dict(token=token, run=self.run, revision=str(self.revision)), "pre-edit drift")
        self.tokens.add(token)
        self.pending = token, target, step

    def wait_visible(self, token, timeout):
        require(self.pending and token == self.pending[0], "unarmed edit")
        _, target, step = self.pending
        row, stamp = self._observe(step, target, timeout)
        require(row["token"] == token, "wrong token")
        self.index += 1
        self.pending, self.x = None, target
        return dict(token=token, verified=True, visible_x=row["x"], visible_ns=stamp,
                    frame=self.frame, revision=self.revision)

    def __exit__(self, *exc):
        if self.process is None:
            return
        failures = []
        if self.process.poll() is None:
            try:
                self._write("stop", {"run": self.run})
            except Exception as error:
                failures.append(error)
        else:
            failures.append(RuntimeError("receiver closed before teardown"))
        try:
            require(self.process.wait(timeout=10) == 0, "receiver failed during close")
        except Exception as error:
            failures.append(error)
        if failures:
            primary = exc[1] or failures.pop(0)
            primary.add_note(f"Godot PID {self.process.pid}, exit status {self.process.poll()}")
            for error in failures:
                primary.add_note(f"Godot cleanup: {error!r}")
            if exc[1] is None:
                raise primary


def receiver(root, side, runtime, run_id, env):
    return Receiver(root, side, runtime, run_id, env)
