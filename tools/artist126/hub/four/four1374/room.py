# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only, disposable native four-editor trial."""
import argparse
from contextlib import suppress
import asyncio
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import time

from peer import Peer, require

HERE = Path(__file__).resolve().parent
FIXTURE = HERE.parents[2] / "room/a126_room_fixture.py"
LANES = dict(unity="unity1375", godot="godot1376", blender="blender1377", unreal="unreal1378")
SLOW = "blender"
CHANGED = "Assets/room/changed/albedo.png"


def module(path):
    spec = importlib.util.spec_from_file_location(path.parent.name + "_probe", path)
    result = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = result
    spec.loader.exec_module(result)
    return result


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def publish(path, obj):
    tmp = path.with_suffix(".tmp")
    with tmp.open("x", encoding="utf8") as stream:
        json.dump(obj, stream)
    tmp.rename(path)


def fresh(path):
    path = path.resolve()
    require(re.fullmatch(r"[A-Za-z0-9:/_.-]+", path.as_posix()), "short space-free scratch required")
    for parent in path.parents:
        require(not any((parent / marker).exists() for marker in
                        ("Assets", ".git", "project.godot", "ProjectSettings", ".blendity"))
                and not any(parent.glob("*.uproject")), f"project ancestor {parent}")
    path.mkdir()
    return path


def prepare(root):
    fixture = module(FIXTURE)
    source = root / "source"
    fixture.prepare(source)
    fixture.verify(source)
    shutil.copytree(source, root / "sender")
    data = read(source / fixture.MANIFEST)
    image = data["images"].pop(fixture.CEILING_MAP)
    pixels = [[[255 - c for c in pixel] for pixel in row] for row in image["pixels_rgb"]]
    target = root / "sender" / CHANGED
    target.parent.mkdir()
    target.write_bytes(fixture.encode_png(pixels))
    fixture.verify_png(target, pixels)
    data["images"][CHANGED] = dict(image, pixels_rgb=pixels)
    data["materials"]["2"]["maps"]["Base_Map"] = CHANGED
    for sample in data["camera_comparison"]["samples"]:
        x, y = sample["image_xy"]
        sample["rgb"] = pixels[y][x]
    publish(root / "changed.json", data)


def identity_digest(root):
    marker = root / "sender/room.scene.ll125/identity"
    require(marker.is_file() and marker.resolve() == marker.absolute() and marker.stat().st_nlink == 1
            and marker.stat().st_size == 32, "missing or linked sender identity")
    value = marker.read_bytes()
    require(re.fullmatch(rb"[0-9a-f]{32}", value), "invalid sender identity")
    return hashlib.sha256(value).hexdigest()


def receipt(path, run, pid, phase=None):
    obj = read(path)
    require(obj["run"] == run and type(obj["pid"]) is int and obj["pid"] == pid,
            f"wrong process or run {path}")
    if phase:
        require(obj["phase"] == phase, f"wrong phase {path}")


class Trial:
    def __init__(self, root, engines, adapters, timeout):
        self.root, self.engines, self.adapters = root, engines, adapters
        self.token = secrets.token_hex(16)
        self.deadline = time.monotonic() + timeout
        self.jobs, self.peers, self.folders = {}, {}, {}
        self.exiting = set()
        self.evidence = {}
        self.prefs = root / "prefs"

    def log(self, *args):
        with (self.root / "timeline.jsonl").open("a", encoding="utf8") as out:
            print(json.dumps([time.monotonic_ns(), self.token, *args]), file=out)

    def health(self):
        if time.monotonic() >= self.deadline:
            raise TimeoutError("slot deadline")
        require(not (self.root / "abort").exists(), "aborted")
        for name, job in self.jobs.items():
            status = job.poll()
            require(status is None or (name in self.exiting and status == 0),
                    f"unexpected exit {name} {status}")
        for peer in self.peers.values():
            peer.check()

    async def wait(self, predicate, label, seconds=180):
        end = time.monotonic() + seconds
        while True:
            self.health()
            if time.monotonic() >= end:
                raise TimeoutError(label)
            if predicate():
                return
            await asyncio.sleep(.05)

    def spawn(self, name, mode, argv, cwd, env):
        self.health()
        with (self.root / f"{name}-{mode}.log").open("xb") as out:
            job = subprocess.Popen(argv, cwd=cwd, env={**os.environ, **env},
                                   stdout=out, stderr=subprocess.STDOUT)
        self.jobs[name] = job
        self.log("start", name, mode, job.pid)

    async def sender(self, exe, dlls):
        env = {"BLENDITY_" + key: str(self.root / folder) for key, folder in
               dict(PROJECT="sender", TRASH="trash", PREFS_DIR="prefs", CACHE_DIR="cache",
                    AI_DIR="ai", TEST_DIR="tests").items()}
        env["PATH"] = str(dlls) + os.pathsep + os.environ["PATH"]
        self.spawn("sender", "live", [exe, self.root], self.root / "sender", env)
        discovery = self.prefs / "livelink.json"

        def ready():
            try:
                info = read(discovery)
                port = int((self.root / "port").read_text())
                return (info["pid"] == self.jobs["sender"].pid and
                        info["port"] == port and 0 < port <= 65535)
            except (OSError, ValueError, KeyError):
                return False

        await self.wait(ready, "sender discovery", 60)
        self.port = int((self.root / "port").read_text())
        require(ready(), "sender discovery changed")
        self.log("sender", self.port)

    async def start(self, mode):
        self.exiting.clear()
        for name in LANES:
            folder = self.root / (name + "-clean" if mode == "clean" else name)
            if mode != "offline":
                folder.mkdir()
            self.folders[name] = folder
            if mode != "offline":
                peer = self.peers[name] = Peer(name, self.port, self.log)
                peer.clean = mode == 'clean'
                await peer.start()
            prefs = self.root / "offline-prefs" if mode == "offline" else self.prefs
            exe = self.engines[name]
            argv, cwd, env = self.adapters[name].launch(folder, mode, exe, prefs, self.token)
            require(Path(argv[0]).resolve() == exe and Path(cwd).resolve().is_relative_to(folder),
                    f"unexpected launch {name}")
            if mode != "offline":
                files = {f.relative_to(folder).as_posix(): digest(f)
                         for f in folder.rglob("*") if f.is_file()}
                publish(self.root / f"{name}-{mode}.files.json", files)
            self.spawn(name, mode, argv, cwd, env)
        await self.wait(lambda: all((f / f"{mode}.ready").exists() for f in self.folders.values()),
                        mode + " ready", 420)
        for name, folder in self.folders.items():
            receipt(folder / f"{mode}.ready", self.token, self.jobs[name].pid)
        self.log("ready", mode)

    def request(self, phase, names):
        for name in names:
            folder = self.folders[name]
            require(not (folder / f"{phase}.result.json").exists(), "premature result")
            peer = self.peers.get(name)
            if phase in ("initial", "reconnect", "clean"):
                peer.allowed += 1
            if phase in ("saved", "reopened", "clean"):
                self.exiting.add(name)
            if phase == "saved":
                peer.closing = True
            self.log("request", name, phase)
            publish(folder / f"{phase}.request.json",
                    dict(run=self.token, phase=phase, port=peer.port if peer else 0,
                         sender=self.jobs["sender"].pid if peer else 0))

    async def results(self, phase, names):
        pending = set(names)

        def complete():
            for name in tuple(pending):
                path = self.folders[name] / f"{phase}.result.json"
                if path.exists():
                    receipt(path, self.token, self.jobs[name].pid, phase)
                    self.evidence[path] = digest(path)
                    self.log("result", name, phase, self.evidence[path])
                    pending.remove(name)
                else:
                    require(self.jobs[name].poll() is None, f"{name} missing {phase}")
            return not pending

        await self.wait(complete, phase)
        if phase in ("initial", "reconnect", "deleted", "saved", "clean") and "unreal" in names:
            count = 1 if phase in ("initial", "clean") else 2
            peer = self.peers["unreal"]
            require(peer.scenes == [(i, self.identity) for i in range(1, count + 1)],
                    f"wrong Unreal scene identity at {phase}")
            self.log("unreal-identity", phase, count, self.identity)
        if phase not in ("saved", "reopened", "clean"):
            for peer in self.peers.values():
                peer.barrier(phase == "deleted")

    async def phase(self, phase, names=LANES):
        self.request(phase, names)
        await self.results(phase, names)

    async def edit(self, action, phase):
        self.log("edit", action)
        (self.root / action).touch(exist_ok=False)
        await self.wait(lambda: (self.root / (phase + ".ok")).exists(), action, 30)

    async def finish(self):
        await self.wait(lambda: all(self.jobs[n].poll() == 0 for n in LANES), "editor exits")
        for name in LANES:
            self.log("exit", name, self.jobs.pop(name).pid, 0)
        for peer in self.peers.values():
            await peer.stop()
            peer.check()
            if peer.clean:
                require(peer.synced and peer.connected == 1 and not peer.deleted, "invalid clean sync")
            else:
                require(peer.deleted == [12], f"{peer.name} final deletes {peer.deleted}")
        self.peers.clear()

    async def run(self, exe, dlls):
        directory = self.root / "sender/room.scene.ll125"
        require(not os.path.lexists(directory), "stale sender identity")
        await self.sender(exe, dlls)
        self.identity = identity_digest(self.root)
        self.log("identity", self.identity)
        await self.start("live")
        await self.phase("initial")
        slow = self.peers[SLOW]
        slow.gate.clear()
        await self.edit("change", "changed")
        self.request("changed", LANES)
        await self.results("changed", set(LANES) - {SLOW})
        await self.wait(slow.blocked.is_set, "slow peer traffic", 15)
        require(not (self.folders[SLOW] / "changed.result.json").exists(), "premature slow result")
        self.log("release", SLOW)
        slow.gate.set()
        await self.results("changed", [SLOW])
        for name in LANES:
            await self.phase("reconnect", [name])
        await self.edit("delete", "deleted")
        await self.phase("deleted")
        await self.phase("saved")
        await self.finish()
        await self.edit("offline", "quiet")
        await self.start("offline")
        await self.phase("reopened")
        await self.finish()
        (self.root / "clean").touch(exist_ok=False)
        await self.start("clean")
        await self.phase("clean")
        await self.finish()
        self.exiting.add("sender")
        (self.root / "done").touch()
        await self.wait(lambda: self.jobs["sender"].poll() == 0, "sender exit", 30)
        for name in LANES:
            require(self.adapters[name].verify(self.root / name, self.folders[name], self.token) is True,
                    f"{name} missing verification")
            self.health()
            self.log("verified", name)
        require(identity_digest(self.root) == self.identity, "sender identity changed")
        for path, expected in self.evidence.items():
            require(digest(path) == expected, f"result changed after barrier {path}")
        module(FIXTURE).verify(self.root / "source")
        self.health()

    async def abort(self):
        for folder in [self.root, *self.folders.values()]:
            with suppress(OSError):
                (folder / "abort").touch()
        try:
            await asyncio.gather(*(peer.stop() for peer in self.peers.values()
                                   if hasattr(peer, "server")), return_exceptions=True)
        finally:
            for job in self.jobs.values():
                with suppress(OSError):
                    if job.poll() is None:
                        job.terminate()
            for job in self.jobs.values():
                with suppress(OSError, subprocess.TimeoutExpired):
                    try:
                        job.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        job.kill()
                        job.wait(timeout=3)


def joined_sources(revision):
    repo = HERE.parents[4]

    def git(*args):
        return subprocess.check_output(["git", *args], cwd=repo, text=True, timeout=30).strip()

    paths = ["tools/artist126/hub/four", "tools/artist126/room", "tools/artist126/hub/room*",
             *(f"bridges/{name}" for name in LANES)]
    require(git("rev-parse", "HEAD") == revision and
            not git("status", "--porcelain", "--", *paths), "unmatched or dirty trial sources")
    return {name: digest(repo / name) for name in git("ls-files", "--", *paths).splitlines()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--stage", metavar="REVISION")
    parser.add_argument("--hub-slot", type=Path, metavar="CONFIG")
    args = parser.parse_args()
    require(not (args.stage and args.hub_slot), "choose one operation")
    if args.stage:
        require(re.fullmatch("[0-9a-f]{40}", args.stage), "joined SHA required")
        stage = fresh(args.root)
        shutil.copyfile(HERE / "sender.cpp", stage / "sender.cpp")
        publish(stage / "stage.json", dict(revision=args.stage,
                                          files={"sender.cpp": digest(stage / "sender.cpp")}))
        return
    if not args.hub_slot:
        prepare(fresh(args.root))
        print("Fixture only. No native evidence.")
        return
    config = read(args.hub_slot)
    stage = Path(config["stage"]).resolve()
    link = read(stage / "link.json")
    exe = stage / "sender.exe"
    revision = config["revision"]
    require(re.fullmatch("[0-9a-f]{40}", revision) and revision == link["revision"] ==
            read(stage / "stage.json")["revision"], "revision mismatch")
    require(digest(HERE / "sender.cpp") == digest(stage / "sender.cpp") ==
            read(stage / "stage.json")["files"]["sender.cpp"] and
            digest(exe) == link["binary"], "sender mismatch")
    sources = joined_sources(revision)
    engines = {name: Path(config[name]).resolve(strict=True) for name in LANES}
    adapters = {n: module(HERE.parent / lane / "adapter.py") for n, lane in LANES.items()}
    dlls = Path(config["dlls"]).resolve(strict=True)
    seconds = config["seconds"]
    require(type(seconds) is int and 0 < seconds <= 2700 and dlls.is_dir(), "slot or DLL path")
    root = fresh(args.root)
    trial = Trial(root, engines, adapters, seconds)
    prepare(root)
    publish(root / "launch.json", dict(run=trial.token, config=config, sender=link, sources=sources,
            fixture=digest(FIXTURE), engines={n: digest(path) for n, path in engines.items()},
            adapters={n: digest(Path(m.__file__)) for n, m in adapters.items()}))

    async def execute():
        try:
            await trial.run(exe, dlls)
        except BaseException as exc:
            trial.log("failure", repr(exc))
            await trial.abort()
            raise

    asyncio.run(execute())
    publish(root / "observations.json", dict(run=trial.token, revision=revision,
            verified=list(LANES), scope="room observations only, manual review required"))


if __name__ == "__main__":
    main()
