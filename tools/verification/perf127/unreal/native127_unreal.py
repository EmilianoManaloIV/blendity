# SPDX-License-Identifier: GPL-2.0-or-later
"""Q4 receiver for an isolated prebuilt Unreal measurement project."""
import hashlib
import json
import math
import os
from pathlib import Path
import re
import secrets
import stat
import shutil
import subprocess
import time

DLL = Path("Plugins/BlendityLiveLink/Binaries/Win64/UnrealEditor-BlendityLiveLink.dll")
ASSETS = ("meshes", "materials", "textures")


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def validate(row, nonce, pid, dll, stage, frame, revision):
    require(row["nonce"] == nonce and row["pid"] == pid and Path(row["dll"]).resolve() == dll,
            "foreign observation")
    require(type(row["frame"]) is int and row["frame"] > frame, "stale presentation")
    require(isinstance(row["revision"], str) and re.fullmatch(r"0|[1-9][0-9]{0,19}", row["revision"]),
            "missing receiver revision")
    rev = int(row["revision"])
    require(rev < 2**64 and (stage < 0 or (rev > revision if 1 <= stage <= 10 else rev == revision)),
            "stale edit or unsettled inventory")
    target = -1.49 if 1 <= stage <= 10 and stage % 2 else -1.50
    require(type(row["x"]) in (int, float) and math.isclose(row["x"], target, abs_tol=1e-5),
            "wrong rendered corner")
    for key in ASSETS:
        items = row[key]
        require(isinstance(items, list) and all(isinstance(i, str) and i.strip() for i in items)
                and (7 <= len(items) <= 10 if key == "textures" else len(items) == 10),
                "incomplete active room " + key)
    return rev


def physical_directory(path):
    info = path.lstat()
    return stat.S_ISDIR(info.st_mode) and path.resolve() == path and not (
        getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)


def cold_profile(root, env):
    for key, name in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
        expected = root / "profile/AppData" / name
        require(Path(env.get(key, "")) == expected and physical_directory(expected)
                and not any(expected.iterdir()), "missing or warm trial " + key)
    cache = root / "recovery"
    require(physical_directory(cache) and not any(cache.iterdir()), "cold recovery root required")


def backing_store(root, pair, row):
    cache = root / "recovery"
    require(Path(row["cache_root"]) == cache and Path(row["saved"]) == root / "Unreal/User/Saved"
            and row["graph"] == "BlendityMeasure"
            and Path(row["roaming"]) == root / "Unreal/Profile/AppData/Roaming"
            and Path(row["local"]) == root / "Unreal/Profile/AppData/Local", "unexpected native cache or profile")
    require(re.fullmatch(r"[0-9a-f]{32}(/[0-9a-f]{32}){2}", pair), "invalid pair")
    folder = cache
    for part in ["Blendity126", *pair.split("/")]:
        require(physical_directory(folder) and {f.name for f in folder.iterdir()} == {part},
                "missing or foreign cache directory")
        folder /= part
    files = {"live.txt": "state_bytes", "catalog126.bin": "catalog_bytes"}
    require(physical_directory(folder) and {f.name for f in folder.iterdir()} == set(files),
            "incomplete or unsettled recovery store")
    observation = dict(cache_root=str(cache), disk_cache_bytes=0, graph=row["graph"])
    for name, key in files.items():
        info = (folder / name).lstat()
        require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1
                and not getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
                and type(row[key]) is int and info.st_size == row[key] > 0,
                "unverified recovery file " + name)
        observation[key] = info.st_size
        observation["disk_cache_bytes"] += info.st_size
    return observation


class Receiver:
    def __init__(self, root, side, runtime, run_id, env):
        require(side in ("baseline", "candidate"), "unknown bridge")
        self.env, self.run_id = env, run_id
        self.root = Path(root).resolve(strict=True)
        self.live, self.raw = self.root / "Unreal", self.root / "presentations"
        self.runtime = Path(runtime["path"])
        self.side = side.upper()
        self.process = self.pending = None
        self.frame = self.revision = 0
        self.stage = -1
        self.inventory_row = None

    def __enter__(self):
        cold_profile(self.root, self.env)
        source = Path(self.env["BLENDITY_MEASURE_UNREAL_" + self.side])
        require(source.is_absolute() and self.runtime.is_absolute()
                and self.runtime.name == "UnrealEditor.exe" and self.runtime.is_file(),
                "windowed UnrealEditor and absolute scratch build required")
        require(not self.root.is_relative_to(source.resolve()) and not self.live.exists()
                and not self.raw.exists() and (self.root / "recovery").is_dir()
                and (self.root / "recovery").resolve() == self.root / "recovery", "invalid trial layout")
        require(json.loads((source / "FrameProbe.json").read_text())["schema"] == 2
                and (source / "Lobby.uproject").is_file() and (source / DLL).is_file(), "missing probe build")
        self.raw.mkdir()
        shutil.copytree(source, self.live, ignore=shutil.ignore_patterns(
            "Saved", "User", "Profile", "Intermediate", "DerivedDataCache", ".vs", ".git"))
        self.dll = (self.live / DLL).resolve(strict=True)
        self.sha = digest(self.dll)
        return self

    def settings(self):
        return "UE5.8 D3D12 windowed 1280x720 realtime perspective cm(0,-150,150) rot(0,0,0) C5 private filesystem DDC"

    def remaining(self):
        left = (int(self.env["BLENDITY_MEASURE_DEADLINE_NS"]) - time.monotonic_ns()) / 1e9
        if left <= 0:
            raise TimeoutError("Unreal measurement slot expired")
        return left

    def pair(self, port):
        pair = self.env["BLENDITY_MEASURE_PAIR"]
        require(self.process is None and type(port) is int and 0 < port < 65536
                and re.fullmatch(r"[0-9a-f]{32}(/[0-9a-f]{32}){2}", pair), "invalid pair or port")
        self.remaining()
        account = Path(os.environ.get("BLENDITY_MEASURE_WINDOWS_PROFILE", ""))
        require(account.is_absolute() and physical_directory(account), "verified disposable account required")
        cache = self.root / "recovery"
        require(physical_directory(cache) and not any(cache.iterdir()), "receiver cache warmed before pairing")
        self.pair_code = pair
        saved = self.live / "User/Saved"
        saved.mkdir(parents=True)
        (saved / "BlendityPair126.txt").write_text(pair + "\n", encoding="ascii")
        env = dict(self.env, BLENDITY_UE_EVIDENCE=str(self.raw), BLENDITY_UE_PORT=str(port),
                   BLENDITY_UE_RECOVERY=str(self.root / "recovery"))
        env.pop("BLENDITY_MEASURE_PAIR", None)
        env["BLENDITY_UE_ACCOUNT"] = str(account)
        profile = self.live / "Profile"
        profile.mkdir()
        for key, subdir in (("APPDATA", "AppData/Roaming"), ("LOCALAPPDATA", "AppData/Local")):
            path = profile / subdir
            path.mkdir(parents=True)
            env[key] = str(path)
        env.update(HOME=str(profile), USERPROFILE=str(profile))
        args = [str(self.runtime), str(self.live / "Lobby.uproject"), "-windowed", "-ResX=1280",
                "-ResY=720", "-d3d12", "-nosplash", "-NoSound", "-unattended", "-NoLiveCoding",
                "-NoAutoSave", "-NoSourceControl", "-DDC=BlendityMeasure", "-DDC-NoDefaultGraph",
                "-LocalDataCachePath=" + str(self.live / "DerivedDataCache"), "-UserDir=" + str(self.live / "User"),
                "-abslog=" + str(self.root / "Unreal.log")]
        env["UE-LocalDataCachePath"] = str(self.live / "DerivedDataCache")
        self.process = subprocess.Popen(args, env=env, cwd=self.live)
        self.request("paired")
        self.read(180)

    def request(self, token):
        self.remaining()
        require(self.process is not None and self.process.poll() is None and self.pending is None,
                "receiver unavailable or observation pending")
        nonce = secrets.token_hex(16)
        self.pending = (token, nonce)
        temp = self.raw / f"{self.stage}.request"
        temp.write_text(nonce, encoding="ascii")
        temp.rename(temp.with_suffix(".arm"))

    def read(self, timeout):
        require(self.pending and math.isfinite(timeout) and timeout > 0, "invalid wait")
        end = time.monotonic_ns() + int(min(timeout, self.remaining()) * 1e9)
        path = self.raw / f"{self.stage}.json"
        while not path.exists():
            if time.monotonic_ns() >= end or self.process.poll() is not None:
                raise TimeoutError(f"missing Unreal presentation {self.stage}")
            time.sleep(.002)
        row = json.loads(path.read_text(encoding="utf8"))
        token, nonce = self.pending
        revision = validate(row, nonce, self.process.pid, self.dll, self.stage, self.frame, self.revision)
        now = time.monotonic_ns()
        require(now <= end and self.process.poll() is None, "late presentation")
        event = dict(token=token, verified=True, frame=row["frame"], visible_x=row["x"],
                     visible_ns=now, revision=revision)
        with (self.raw / f"{self.stage}.receipt").open("x", encoding="utf8") as out:
            json.dump(dict(event, run_id=self.run_id), out)
        self.inventory_row = row if self.stage in (0, 11) else None
        self.frame, self.revision = row["frame"], revision
        self.pending = None
        self.stage += 1
        return event, {key: row[key] for key in ASSETS}

    def settled_assets(self):
        require(self.stage in (0, 11), "unexpected inventory request")
        self.request("inventory")
        assets = self.read(30)[1]
        self.recovery_observation()
        return assets

    def recovery_observation(self):
        require(self.inventory_row is not None and self.pending is None and self.stage in (1, 12)
                and self.process.poll() is None, "no current settled recovery receipt")
        return backing_store(self.root, self.pair_code, self.inventory_row)

    def arm(self, token, owner, mesh, vertex, target):
        require(1 <= self.stage <= 10 and token == f"{self.run_id}-{self.stage}"
                and (owner, mesh, vertex) == (10, 0, 0)
                and target == (-1.49 if self.stage % 2 else -1.50), "wrong edit")
        self.request(token)

    def wait_visible(self, token, timeout):
        require(self.pending and self.pending[0] == token and 1 <= self.stage <= 10, "wrong arm")
        return self.read(timeout)[0]

    def bridge_sha256(self):
        require(self.process is not None and self.stage >= 0 and digest(self.dll) == self.sha, "unverified or changed plugin")
        return self.sha

    def __exit__(self, exc_type, error, traceback):
        if self.process is None:
            return
        try:
            require(self.process.poll() is None, "unexpected receiver exit")
            try:
                (self.raw / "close").touch(exist_ok=True)
            finally:
                # The measurement deadline cannot cancel cleanup of our own receiver.
                require(self.process.wait(timeout=30) == 0, "receiver shutdown failed")
        except Exception as failure:
            if self.process.poll() is None:
                failure.add_note(f"Unreal scratch PID {self.process.pid} still running")
            if error is None:
                raise
            error.add_note(f"Unreal scratch PID {self.process.pid} cleanup failed: {failure!r}")
            for note in getattr(failure, "__notes__", ()):
                error.add_note(note)


def receiver(root, side, runtime, run_id, env):
    return Receiver(root, side, runtime, run_id, env)
