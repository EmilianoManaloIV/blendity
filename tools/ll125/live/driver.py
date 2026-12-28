# SPDX-License-Identifier: GPL-2.0-or-later
"""Preflight or collect a joined four-editor capture. Never grants full scene acceptance."""
import argparse
import asyncio
import hashlib
import json
import os
import platform
import uuid
from pathlib import Path
import shutil
import subprocess
import time

from relay import Relay, HOST, STEPS
from verify import APPS, SCENES, STAGES, digest, read, require, check_wire, driver_ids


def preflight(base, scratch, gallery):
    stage = read(base / "stage.json")
    for name, expected in stage["files"].items():
        path = base / name
        require(path.resolve().is_relative_to(base), "invalid stage path")
        with path.open("rb") as stream:
            require(hashlib.file_digest(stream, "sha256").hexdigest() == expected,
                    f"changed staged input {name}")
    for scene in SCENES:
        info = read(gallery / (scene + ".json"))
        require(info["id"] == scene, "wrong case")
        for ext in (".scene", ".json"):
            name = scene + ext
            require(digest(scratch / "gallery" / name) == digest(gallery / name), name)
        require(digest(scratch / "sender" / (scene + ".scene")) ==
                digest(gallery / (scene + ".scene")) == info["sha256"], scene)
    return stage["revision"]


def commands(base, folder, tools):
    return {
        "sender": [base / "sender.exe", folder],
        "unity": [tools["unity"], "-batchmode", "-nographics", "-projectPath", base / "Unity",
                  "-executeMethod", "JoinedProbe.Start", "-logFile", folder / "unity-editor.log"],
        "unreal": [tools["unreal"], base / "Live/Lobby.uproject", "/Engine/Maps/Entry",
                   "-unattended", "-nullrhi", "-nosound", "-nosplash", "-nop4", "-NoLiveCoding",
                   "-NoCrashDialog", "-NoAnalytics", "-stdout", f"-UserDir={base}/LiveUser",
                   "-DDC=(Local)", f"-LocalDataCachePath={base}/Cache",
                   f"-abslog={folder}/unreal-editor.log", f"-ExecutePythonScript={base}/ue.py"],
        "godot": [tools["godot"], "--headless", "--path", base / "bridges/godot",
                  "--script", "res://joined.gd"],
        "blender": [tools["blender"], "-b", "--factory-startup", "--disable-autoexec",
                    "-t", "1", "--python-exit-code", "1", "-P", base / "blender.py"],
    }


def launch(name, command, folder, port, dlls):
    env = dict(os.environ, LL_RUN=str(folder), LL_PORT=str(port))
    keys = ["BLENDITY_"+key for key in "PREFS_DIR PROJECT TEST_DIR TRASH CACHE_DIR AI_DIR".split()]
    if name in ("blender", "godot"):
        keys.extend("APPDATA LOCALAPPDATA HOME USERPROFILE BLENDER_USER_CONFIG BLENDER_USER_SCRIPTS BLENDER_USER_DATAFILES BLENDER_USER_EXTENSIONS".split())
    if name == "sender":
        env["PATH"] = str(dlls) + os.pathsep + env["PATH"]
    for key in keys + ["TEMP", "TMP"]:
        path = folder / "env" / name / key
        path.mkdir(parents=True)
        env[key] = str(path)
    (folder / (name+".command.json")).write_text(json.dumps(list(map(str, command))))
    with (folder / (name+".log")).open("xb") as log:
        return subprocess.Popen(command, env=env, cwd=folder, stdout=log, stderr=subprocess.STDOUT,
                                creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))


def inspect(row, index, connection):
    require(row["session"] == connection["session"], "stale session")
    require(type(row["x"]) in (int, float), "invalid applied transform")
    require(abs(row["x"] - min(index, 3)) < .001, "wrong applied transform")
    require(row["victim"] is (index != 5), "wrong applied deletion")


class Capture:
    def __init__(self, folder):
        self.folder = folder
        self.jobs = {}
        self.relay = None
        self.events = {app: [] for app in APPS}

    async def until(self, ready, what, timeout=420):
        deadline = time.monotonic() + timeout
        while True:
            for name, job in self.jobs.items():
                require(job.poll() is None, f"{name} exited during {what}")
            if self.relay:
                require(not self.relay.error, self.relay.error)
            if ready():
                return
            require(time.monotonic() < deadline, "timeout during " + what)
            await asyncio.sleep(.1)

    def marker(self, key):
        (self.folder / key).touch(exist_ok=False)

    async def observe(self, step):
        index = STAGES.index(step) + 1
        apps = APPS[:-1] if step == "isolated" else APPS
        await asyncio.sleep(2)
        self.marker(f"source-read{index}")
        path = self.folder / f"source{index}.json"
        await self.until(path.is_file, path.name)
        source = read(path)
        require(source["stage"] == step and self.relay.ms[step] <= source["ms"] <= time.time_ns() // 1000000,
                f"sender observation outside {step}")
        self.marker(f"read{index}")
        for app in apps:
            path = self.folder / f"{app}{index}.json"
            await self.until(lambda: path.exists() and path.stat().st_size, path.name)
            row = read(path)
            inspect(row, index, self.relay.history[app][-1])
            require(self.relay.ms[step] <= row["ms"] <= time.time_ns() // 1000000,
                    f"{app} observation outside {step}")
            self.events[app].append(dict(row, stage=step))

    async def phases(self):
        r = self.relay
        for step in STEPS:
            if step in ("initial", "rejoined"):
                await self.until(lambda: len(r.active) == 4 and all(
                    h and "session" in h[-1] and h[-1]["sync"] for h in r.history.values())
                    and len(r.history["blender"]) == (2 if step == "rejoined" else 1), step)
            if step == "down":
                self.marker("down")
            await asyncio.sleep(.05)
            await r.advance()
            print(step, r.ms[step], flush=True)
            if step == "down":
                await self.until(lambda: (self.folder / "lost").exists(), "disconnect")
            if step == "up":
                self.marker("up")
            edit = {"changed": 1, "isolated": 2, "deleted": 3}.get(step)
            if edit:
                self.marker(f"edit{edit}")
                await self.until(lambda: (self.folder / f"edited{edit}").exists(), "edit")
            if step in STAGES:
                await self.observe(step)

    async def finish(self):
        deadline = time.monotonic() + 45
        while any(p.poll() is None for p in self.jobs.values()) and time.monotonic() < deadline:
            await asyncio.sleep(.2)
        hung = []
        for name, process in self.jobs.items():
            if process.poll() is None:
                hung.append(name)
                process.terminate()
                await asyncio.to_thread(process.wait, 10)
        codes = {k: p.returncode for k, p in self.jobs.items()}
        (self.folder / "exit.json").write_text(json.dumps(codes))
        require(not hung and not any(codes.values()), f"editor shutdown failed {codes}")


def launch_metadata(base, revision, stamp):
    files = read(base / "stage.json")["files"]
    hashes = {"sender": stamp["binary"],
              "unreal": digest(base / "Live/Plugins/BlendityLiveLink/Binaries/Win64/UnrealEditor-BlendityLiveLink.dll")}
    for app, prefix in (("unity", "Unity/Packages/com.blendity.livelink/"),
                        ("godot", "bridges/godot/addons/blendity_livelink/"),
                        ("blender", "bridges/blender/blendity_livelink/")):
        bundle = {k: v for k, v in files.items() if k.startswith(prefix)}
        require(bundle, f"missing {app} bundle")
        hashes[app] = hashlib.sha256(json.dumps(bundle, sort_keys=True).encode()).hexdigest()
    return dict(revision=revision, binary=hashes, version=(base / "sender.version").read_text().strip(),
                hardware=platform.platform() + " / " + platform.processor(), sender=uuid.uuid4().hex)


async def run(args, revision):
    from normalize import export, write
    from readback.source import source_states  # Confirm joined readback availability before launching.
    base, scene = args.base, args.scene
    tools = read(args.executables)
    stamp = read(base / "link.json")
    require(stamp["revision"] == revision and stamp["binary"] == digest(base / "sender.exe"),
            "wrong sender build")
    require((base / "Live/Binaries/Win64/UnrealEditor-Lobby.dll").is_file(), "build LobbyEditor")
    require(all(Path(tools[k]).is_file() for k in APPS) and Path(tools["dlls"]).is_dir(),
            "missing executable or DLL directory")
    folder = args.scratch / "run" / scene
    wire = args.scratch / "wire" / scene
    require(not wire.exists(), "use fresh capture folders")
    folder.mkdir()
    write(folder / "launch.json", launch_metadata(base, revision, stamp))
    shutil.copyfile(args.scratch / "sender" / (scene + ".scene"), folder / "input.scene")
    capture = Capture(folder)
    cmds = commands(base, folder, tools)
    try:
        capture.jobs["sender"] = launch("sender", cmds["sender"], folder, 0, tools["dlls"])
        portfile = folder / "sender.port"
        await capture.until(lambda: portfile.exists() and portfile.stat().st_size, "sender")
        require((folder / "revision").read_text().strip() == revision, "sender revision")
        r = capture.relay = Relay(wire, int(portfile.read_text()), "blender")
        server = await asyncio.start_server(r.accept, HOST, 0, limit=512)
        try:
            port = server.sockets[0].getsockname()[1]
            for app in APPS:
                capture.jobs[app] = launch(app, cmds[app], folder, port, tools["dlls"])
            await capture.phases()
        finally:
            server.close()
    finally:
        (folder / "done").touch()
        if capture.relay:
            await capture.relay.close()
        await capture.finish()
    lost = int((folder / "lost").read_text())
    require(r.ms["down"] <= lost < r.ms["isolated"], "wrong disconnect time")
    _, victim = driver_ids(folder)
    for app in APPS:
        first = r.history[app][0]
        record = dict(app=app, events=capture.events[app], peer=first["peer"])
        check_wire(wire, dict(ms=r.ms, drop=r.drop, binding=first["scene"]), record, victim)
    (folder / "partial.json").write_text(json.dumps(dict(
        revision=revision, scene=scene, status="manual checks required",
        events=capture.events, ms=r.ms), indent=2))
    export(args.scratch, scene, revision, args.scratch / "normalized" / scene)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("base", "scratch", "gallery"):
        parser.add_argument(name, type=lambda s: Path(s).resolve())
    parser.add_argument("--scene", choices=SCENES)
    parser.add_argument("--executables", type=Path)
    parser.add_argument("--hub-slot", action="store_true")
    args = parser.parse_args()
    revision = preflight(args.base, args.scratch, args.gallery)
    print("Ten fixture pairs and staged sources verified", revision)
    if args.hub_slot:
        require(args.scene and args.executables, "specify --scene and --executables")
        asyncio.run(run(args, revision))
    else:
        print("Preflight only. No editor evidence.")
