# SPDX-License-Identifier: GPL-2.0-or-later
"""Q4 receiver. Operates only on a new Q1 trial directory and an isolated package copy."""
import hashlib
import json
import math
import os
import stat
from pathlib import Path
import re
import shutil
import subprocess
import time

SETTINGS = "Unity built-in SceneView orthographic Wall 1 D3D11"
ASSETS = ("meshes", "materials", "textures")


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def manifest(path):
    files = {}
    for item in sorted(Path(path).rglob("*")):
        require(not item.is_symlink() and not getattr(item, "is_junction", lambda: False)(), "linked package")
        if item.is_file():
            files[item.relative_to(path).as_posix()] = hashlib.sha256(item.read_bytes()).hexdigest()
    require("package.json" in files and "Editor/LiveLinkClient.cs" in files, "not a Unity bridge")
    return files


def bridge_digest(path):
    return hashlib.sha256(json.dumps(manifest(path), sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def stage(source, project, version):
    source = Path(source).resolve(strict=True)
    require(not project.resolve().is_relative_to(source), "nested scratch")
    require(json.loads((source / "package.json").read_text(encoding="utf-8-sig"))["name"]
            == "com.blendity.livelink", "unexpected package")
    original = bridge_digest(source)
    project.mkdir()
    (project / "Assets").mkdir()
    settings = project / "ProjectSettings"
    settings.mkdir()
    (settings / "ProjectVersion.txt").write_text("m_EditorVersion: " + version + "\n", encoding="ascii")
    packages = project / "Packages"
    packages.mkdir()
    (packages / "manifest.json").write_text('{"dependencies":{}}', encoding="ascii")
    package = packages / "com.blendity.livelink"
    shutil.copytree(source, package)
    require(bridge_digest(package) == original, "source changed during copy")
    hook = package / "Editor/MeasureRoom.cs"
    require(not hook.exists(), "already instrumented")
    for name, old, new in (
        ("LiveLinkRecovery", "Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)",
         'Environment.GetEnvironmentVariable("BLENDITY_UNITY_RECOVERY")'),
        ("LiveLinkClient", "static LiveLinkClient()\n        {",
         "static LiveLinkClient()\n        {\n            Held = true;")):
        path = package / f"Editor/{name}.cs"
        code = path.read_text(encoding="utf-8-sig")
        require(code.count(old) == 1, "unexpected bridge layout: " + name)
        path.write_text(code.replace(old, new), encoding="utf8")
    # Instrument only the copied editor assembly. Use native EditorPrefs with a
    # fresh namespace and a write ledger. Never persist the pairing secret.
    for path in hook.parent.rglob("*.cs"):
        code = path.read_text(encoding="utf-8-sig")
        if "EditorPrefs." in code:
            code = code.replace("UnityEditor.EditorPrefs.", "EditorPrefs.")
            path.write_text(code.replace("EditorPrefs.", "TrialPrefs."), encoding="utf8")
    shutil.copyfile(Path(__file__).with_name("MeasureRoom.cs"), hook)
    return package, original


def validate(row, run, pid, stage_number, previous, revision, token):
    require(row["run"] == run and row["pid"] == pid and row["token"] == token
            and type(row["stage"]) is int and row["stage"] == stage_number, "foreign observation")
    require(type(row["frame"]) is int and row["frame"] > previous, "stale frame")
    require(row["rendered"] is True and row["synthetic"] is False, "unverified render")
    target = -1.49 if stage_number < 11 and stage_number % 2 else -1.5
    require(math.isclose(row["visible_x"], target, abs_tol=1e-5), "wrong Wall 1 corner")
    rev = row["revision"]
    require(type(rev) is int and 0 <= rev < 2**64 and
            (stage_number == 0 or (rev == revision if stage_number == 11 else rev > revision)),
            "wrong accepted revision")
    if stage_number in (0, 11):
        require(row["settled"] is True and len(row["meshes"]) == 10 and len(row["materials"]) >= 10,
                "incomplete settled inventory")
        for key in ASSETS:
            ids = row[key]
            require(isinstance(ids, list) and ids and all(isinstance(i, str) and i.strip() for i in ids),
                    "missing " + key)


def isolated_environment(root, env):
    # Q4 validates the Windows account/session before the sender starts.
    # A private descendant avoids sharing the sender's newly populated caches.
    profile = root / "unity-profile"
    profile.mkdir()
    data = profile / "AppData"
    data.mkdir()
    result = dict(env, HOME=str(profile), USERPROFILE=str(profile))
    for key, name in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
        folder = data / name
        folder.mkdir()
        result[key] = str(folder)
    return result


def check_profile(row, env):
    for key in ("APPDATA", "LOCALAPPDATA", "USERPROFILE"):
        expected = Path(env[key])
        require(expected.is_absolute() and expected.resolve(strict=True) == expected
                and Path(row[key]).resolve(strict=True) == expected, "Unity profile drift: " + key)
    pinned = Path(env["BLENDITY_MEASURE_WINDOWS_PROFILE"])
    require(pinned.is_absolute() and Path(row["windowsProfile"]).resolve(strict=True) ==
            pinned.resolve(strict=True), "different Windows account profile")


def recovery(root, row):
    # Only files backed by the live receiver catalog qualify. A zero requires
    # observed, valid bundle destinations and no committed package on disk.
    cache = root / "recovery"
    require(cache.resolve(strict=True) == cache and cache.is_dir(), "misdirected recovery root")
    paths, sizes = row["bundlePaths"], row["bundleSizes"]
    require(isinstance(paths, list) and paths and isinstance(sizes, list) and len(paths) == len(sizes),
            "missing Unity recovery inventory")
    expected = {}
    for name, size in zip(paths, sizes):
        path = Path(name)
        require(type(size) is int and size >= -1 and path.is_absolute() and path.resolve() == path and
                path.parent.parent == cache / "Blendity/UnityRecovery" and
                re.fullmatch("[0-9a-f]{32}", path.parent.name) and
                re.fullmatch(r"[0-9a-f]{32}\.recovery", path.name) and path not in expected,
                "invalid bundle destination")
        expected[path] = size
    require(len({p.parent for p in expected}) == 1, "mixed Unity recovery scopes")
    observed = {}
    for path in cache.rglob("*"):
        info = path.lstat()
        require(not stat.S_ISLNK(info.st_mode) and
                not getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT,
                "linked recovery entry")
        if stat.S_ISDIR(info.st_mode):
            continue
        require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1, "invalid recovery entry")
        observed[path] = info.st_size
    require(observed == {p: n for p, n in expected.items() if n >= 0}, "receiver/disk mismatch")
    return dict(cache_root=str(cache), disk_cache_bytes=sum(observed.values()), stage=row["stage"],
                bundle_paths=paths, bundles=len(observed))


class receiver:
    def __init__(self, root, side, runtime, run_id, env):
        require(side in ("baseline", "candidate") and re.fullmatch("[a-zA-Z0-9_-]{1,128}", run_id), "trial")
        self.env, self.run, self.runtime = env, run_id, runtime
        self.root = Path(root).resolve(strict=True)
        self.project = self.root / "unity-project"
        self.io = self.root / "unity-evidence"
        self.deadline = int(env["BLENDITY_MEASURE_DEADLINE_NS"])
        self.source = Path(env["BLENDITY_MEASURE_UNITY_" + side.upper()])
        self.version = runtime["version"].split("_")[0]
        self.proc = self.pending = self.session = None
        self.stage, self.frame, self.revision = 0, -1, 0
        self.snapshot = None

    def remaining(self):
        seconds = (self.deadline - time.monotonic_ns()) / 1e9
        if seconds <= 0:
            raise TimeoutError("Unity slot expired")
        return seconds

    def __enter__(self):
        self.remaining()
        cache = self.root / "recovery"
        require(cache.resolve(strict=True) == cache and not any(cache.iterdir()), "expected cold local recovery")
        require(self.source.is_absolute(), "absolute bridge path required")
        self.io.mkdir()
        self.package, self.digest = stage(self.source, self.project, self.version)
        self.files = manifest(self.package)
        (self.io / "staged.json").write_text(json.dumps(dict(source=self.digest, files=self.files)), encoding="utf8")
        return self

    def settings(self):
        return SETTINGS

    def read(self, name, timeout):
        path = self.io / (name + ".json")
        until = time.monotonic_ns() + int(min(timeout, self.remaining()) * 1e9)
        while not path.is_file():
            if self.proc.poll() is not None:
                raise RuntimeError("Unity exited, see unity.log")
            if time.monotonic_ns() >= until:
                raise TimeoutError(str(path))
            time.sleep(.001)
        stamp = time.monotonic_ns()
        if stamp > until:
            raise TimeoutError(str(path))
        row = json.loads(path.read_text(encoding="utf-8-sig"))
        require(row["pid"] == self.proc.pid and row["run"] == self.run, "foreign Unity process")
        return row, stamp

    def pair(self, port, *, sender_pin=None):
        require(self.proc is None and type(port) is int and 1 <= port <= 65535, "invalid relay")
        pair = self.env.pop("BLENDITY_MEASURE_PAIR")
        require(re.fullmatch(r"[a-zA-Z0-9_-]{1,128}(/[a-zA-Z0-9_-]{1,128}){2}", pair), "invalid pairing")
        from native127_adapter import preflight
        preflight(sender_pin)
        require(sender_pin is not None, "Unity needs the live Q1 sender")
        env = isolated_environment(self.root, self.env)
        env.update(BLENDITY_MEASURE_PAIR=pair,
                   BLENDITY_MEASURE_WINDOWS_PROFILE=os.environ["BLENDITY_MEASURE_WINDOWS_PROFILE"],
                   BLENDITY_UNITY_IO=str(self.io), BLENDITY_UNITY_RUN=self.run,
                   BLENDITY_UNITY_PORT=str(port), BLENDITY_UNITY_RECOVERY=str(self.root / "recovery"))
        require(self.remaining() > 30, "slot too short")
        self.proc = subprocess.Popen([self.runtime["path"], "-projectPath", self.project, "-force-d3d11",
            "-executeMethod", "Blendity.LiveLink.MeasureRoom.Start", "-logFile", self.root / "unity.log"],
            env=env, cwd=self.project)
        env.pop("BLENDITY_MEASURE_PAIR")
        row, _ = self.read("paired", 180)
        require(row["version"] == self.version and row["session"]
                and row["device"] == "Direct3D11" and row["builtin"] is True
                and Path(row["package"]).resolve(strict=True) == self.package, "Unity runtime or package drift")
        check_profile(row, env)
        self.session = row["session"]
        self.bridge_sha256()

    def bridge_sha256(self):
        require(self.session and self.proc.poll() is None, "receiver not live")
        current = manifest(self.package)
        require(all(current.get(k) == v for k, v in self.files.items()) and
                all(k in self.files or k.endswith(".meta") for k in current), "loaded bridge drift")
        return self.digest

    def _arm(self, token):
        self.remaining()
        require(self.session and self.pending is None and self.proc.poll() is None, "receiver not ready")
        require(not (self.io / f"frame-{self.stage}.json").exists(), "premature render")
        (self.io / f"arm-{self.stage}").touch(exist_ok=False)
        self.snapshot = None
        self.pending = token

    def arm(self, token, owner, mesh, vertex, target):
        require(1 <= self.stage <= 10 and token == f"{self.run}-{self.stage}" and
                (owner, mesh, vertex, target) == (10, 0, 0, -1.49 if self.stage % 2 else -1.50), "wrong C5 edit")
        self._arm(token)

    def wait_visible(self, token, timeout):
        require(token and token == self.pending, "wrong armed edit")
        row, stamp = self.read(f"frame-{self.stage}", timeout)
        require(row["session"] == self.session, "reconnected Unity")
        validate(row, self.run, self.proc.pid, self.stage, self.frame, self.revision, token)
        self.frame, self.revision = row["frame"], row["revision"]
        event = dict(row, verified=True, visible_ns=stamp)
        with (self.io / f"receipt-{self.stage}.json").open("x", encoding="utf8") as output:
            json.dump(event, output, allow_nan=False)
        self.stage += 1
        self.pending = None
        return event

    def settled_assets(self):
        require(self.stage in (0, 11), "wrong inventory stage")
        token = f"{self.run}-{self.stage}"
        self._arm(token)
        row = self.wait_visible(token, 60)
        self.snapshot = recovery(self.root, row)
        return {key: row[key] for key in ASSETS}

    def recovery_observation(self):
        require(self.snapshot is not None and self.stage in (1, 12), "no settled recovery observation")
        return self.snapshot

    def __exit__(self, exc_type, exc, tb):
        self.env.pop("BLENDITY_MEASURE_PAIR", None)
        if self.proc is not None:
            try:
                try:
                    (self.io / "close").touch(exist_ok=False)
                finally:
                    require(self.proc.wait(timeout=30) == 0, "Unity did not exit cleanly")
                row = json.loads((self.io / "closed.json").read_text(encoding="utf-8-sig"))
                require(row["pid"] == self.proc.pid and row["run"] == self.run and
                        row["clean"] is True, "unverified Unity preference cleanup")
            except Exception as error:
                note = f"Unity scratch PID {self.proc.pid}, exit={self.proc.poll()}: {error}"
                if exc is None:
                    raise RuntimeError(note) from error
                exc.add_note(note)
