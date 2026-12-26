# SPDX-License-Identifier: GPL-2.0-or-later
"""Disposable UE 5.8 lane for the four-editor room coordinator."""
import os
from pathlib import Path
import re
import shutil
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "room_unreal"))
import room126 as p4
from room126 import smoke, require

PLUGIN = Path("Live/Plugins/BlendityLiveLink")
PROBE = PLUGIN / "Source/BlendityLiveLink/Private/Room126.inl"
SOURCE = p4.REPO / "examples/artist126/room"
NEW = "Assets/room/changed/albedo.png"
PHASES = ("initial", "changed", "reconnect", "deleted", "saved")


def inverted():
    manifest = smoke.read(SOURCE / "room.json")
    image = manifest["images"][smoke.CEILING]
    image["pixels_rgb"] = [[[255-c for c in rgb] for rgb in row] for row in image["pixels_rgb"]]
    return manifest


def stage(root):
    p4.stage(root)
    probe = root / PROBE
    prefix, tick = probe.read_text(encoding="utf8").split("    void Tick(FBlendityLinkClient& Client)")
    require("Client.ConnectTo" in tick, "P4 ticker changed")
    probe.write_text(prefix + (HERE / "Tick.inl").read_text(encoding="utf8"), encoding="utf8")
    p4.replace(probe, "if (Stage > 0 && FirstSky.IsValid())",
               "if (Step == 1 && FirstSky.Get() != Environment) return false;\n"
               "        if (Stage > 0 && FirstSky.IsValid())")
    p4.replace(probe, "if (Stage == 2 && RestoredSky.Get() != Environment)",
               'if (Mode != TEXT("clean") && Stage == 2 && RestoredSky.Get() != Environment)')
    p4.replace(probe, 'return Write(Report, Root / FString::Printf(TEXT("%d.json"), Stage));',
               'Report->SetNumberField(TEXT("connections"), Connections);\n        return Publish(Report);')
    p4.replace(probe, 'return Write(Report, Root / (Offline ?',
               'DurableReport = Report;\n        return Write(Report, Root / (Offline ?')
    ref = root / "expected"
    ref.mkdir()
    shutil.copyfile(root / "source/room.scene", ref / "room.scene")
    # P4 resolves images by role. Keep the canonical role key for the new pixel oracle.
    smoke.publish(ref / "room.json", inverted())
    smoke.publish(root / "four.json", dict(files=smoke.hashes(root), ticker=smoke.digest(HERE / "Tick.inl")))


def check_stage(root):
    info = smoke.read(root / "four.json")
    require(info["ticker"] == smoke.digest(HERE / "Tick.inl") and PROBE.as_posix() in info["files"],
            "wrong stage")
    for name, digest in info["files"].items():
        require(smoke.digest(root / name) == digest, f"stage drift {name}")
    require(smoke.read(root / "expected/room.json") == inverted() and
            smoke.digest(root / "expected/room.scene") == smoke.digest(SOURCE / "room.scene"), "wrong reference")


def packages(root):
    final = smoke.read(root / "deleted.result.json")
    baked = smoke.read(root / "baked.json")
    paths = p4.durable(root / "expected", final, baked)
    files = smoke.hashes(root / "Live/Content")
    for name in [p4.LEVEL, *paths.values()]:
        require(name.removeprefix("Live/Content/") in files and (root / name).stat().st_size, f"missing {name}")
    return dict(content=files, captures={name: smoke.digest(root / name) for name in
                ["live.ready", "saved.txt", "baked.json", *(p + ".result.json" for p in PHASES)]})


def launch(root, mode, exe, prefs, run):
    require(mode in ("live", "offline", "clean") and re.fullmatch("[0-9a-fA-F]+", run), "invalid launch")
    require(root.resolve() == root.absolute() and root.is_absolute(), "linked lane")
    for folder in root.parents:
        require(not any((folder / name).exists() for name in (".git", "Assets", "project.godot"))
                and not any(folder.glob("*.uproject")), "scratch only")
    version = smoke.read(exe.parents[2] / "Build/Build.version")
    require(exe.name == "UnrealEditor.exe" and exe.is_file() and
            (version["MajorVersion"], version["MinorVersion"]) == (5, 8), "UE 5.8 required")
    offline = mode == "offline"
    if not offline:
        require(not any(root.iterdir()), "stale lane")
        template = Path(os.environ["BLENDITY_UE1378_STAGE"]).resolve()
        require(not root.is_relative_to(template) and not template.is_relative_to(root), "nested lane")
        check_stage(template)
        require(not any((template / "Live/Content").iterdir()), "used template")
        for folder in ("Live", "expected", "source"):
            shutil.copytree(template / folder, root / folder,
                            ignore=shutil.ignore_patterns("Intermediate", "Saved", "DerivedDataCache", "*.pdb"))
        for name in ("stage.json", "four.json"):
            shutil.copyfile(template / name, root / name)
        binaries = {}
        for base in (Path("Live"), PLUGIN):
            folder = base / "Binaries/Win64"
            files = smoke.hashes(root / folder)
            require("UnrealEditor.modules" in files and any(k.endswith(".dll") for k in files), "build LobbyEditor")
            binaries[folder.as_posix()] = files
        smoke.publish(root / "build.json", dict(run=run, editor=smoke.digest(exe), binaries=binaries))
    check_stage(root)
    build = smoke.read(root / "build.json")
    require(build["run"] == run and build["editor"] == smoke.digest(exe) and
            all(smoke.hashes(root / k) == v for k, v in build["binaries"].items()), "build drift")
    if offline:
        require((root / "saved.txt").read_text() == run and not (root / "offline.json").exists(),
                "wrong saved run")
        prefs = root / "offline-prefs"
        prefs.mkdir()
        smoke.publish(root / "before.json", packages(root))
    args = [exe, root / "Live/Lobby.uproject", p4.MAP if offline else "/Engine/Maps/Entry",
            "-unattended", "-nosplash", "-NoSound", "-NoSourceControl", "-NoLiveCoding",
            "-NoAssetRegistryCache", "-FourMode=" + mode, "-FourRun=" + run, "-Log=Room-" + mode + ".log",
            "-RoomOffline=" + run if offline else "-RoomSave"]
    return list(map(str, args)), root, {"BLENDITY_PREFS_DIR": str(prefs)}


def observations(root, mode, phases, run):
    ready = smoke.read(root / (mode + ".ready"))
    pid = ready["pid"]
    require(type(pid) is int and pid > 0 and ready["run"] == run and not (root / "abort").exists(), "startup")
    endpoint = None
    reports = []
    for phase in phases:
        request = smoke.read(root / (phase + ".request.json"))
        result = smoke.read(root / (phase + ".result.json"))
        require(result["pid"] == pid and request == result["request"] and
                request["run"] == result["run"] == run and request["phase"] == result["phase"] == phase,
                f"stale {phase}")
        sender, port = request["sender"], request["port"]
        require(type(sender) is int and type(port) is int and
                ((sender, port) == (0, 0) if mode == "offline" else
                 sender > 0 and sender != pid and 0 < port <= 65535), "bad endpoint")
        endpoint = endpoint or (sender, port)
        require(endpoint == (sender, port), "endpoint changed")
        reports.append(result)
    return reports


def native(report, source, actors, stage, connections, deletes, previous):
    require(report["connections"] == connections and report["stage"] == stage and report["sync"] == 1 and
            report["messages"] > previous and report["deletes"] == deletes and report["extras"] == [],
            "sync, delivery or unexpected actor")
    labels, meshes, images = p4.reference(source)
    if stage == 2:
        del labels[12]
        del meshes[10][4]
    rows = {item["id"]: item for item in report["items"]}
    require(len(rows) == len(report["items"]) and rows.keys() == labels.keys(), "owners")
    for owner, item in rows.items():
        guid = item["actor"]
        require((item["parent"], item["label"]) == labels[owner] and actors.setdefault(owner, guid) == guid,
                "replaced owner or attachment")
    cameras = report["cameras"]
    require(len(cameras) == 2 and {c["parent"] for c in cameras} == {40, 41}, "camera helpers")
    guids = [*actors.values(), report["environment"], *(c["actor"] for c in cameras)]
    require(all(re.fullmatch("[0-9A-Fa-f]{32}", g) and int(g, 16) for g in guids) and
            len(set(int(g, 16) for g in guids)) == len(guids), "invalid actor identity")
    require(len({rows[k]["asset"] for k in meshes}) == 3, "shared mesh")
    for owner, expected in meshes.items():
        p4.geometry(rows[owner], expected, images, 1)
    return {owner: sorted((p["slot"], p["name"], p["pixels"], p.get("normal"), p.get("orm"),
                           sorted(map(tuple, p["corners"]))) for p in rows[owner]["sections"]) for owner in meshes}


def verify(live_root, clean_root, run):
    for root in (live_root, clean_root):
        check_stage(root)
    build = smoke.read(live_root / "build.json")
    require(build["run"] == run and build == smoke.read(clean_root / "build.json"), "different builds")
    for root in (live_root, clean_root):
        require(all(smoke.hashes(root / k) == v for k, v in build["binaries"].items()), "binary drift")
    updated = smoke.read(live_root.parent / "changed.json")
    require(updated["materials"]["2"]["maps"]["Base_Map"] == NEW and
            smoke.CEILING not in updated["images"], "wrong ceiling path")
    require(smoke.read(live_root.parent / "source/room.json") == smoke.read(SOURCE / "room.json") and
            updated["images"][NEW] == inverted()["images"][smoke.CEILING], "unexpected sender fixture")
    first, changed, again, final, baked = observations(live_root, "live", PHASES, run)
    cold, = observations(live_root, "offline", ["reopened"], run)
    clean, = observations(clean_root, "clean", ["clean"], run)
    require(clean["request"]["sender"] == first["request"]["sender"], "different sender")
    require(len({first["pid"], cold["pid"], clean["pid"]}) == 3, "editor reuse")
    actors = {}
    ref = live_root / "expected"
    native(first, SOURCE, actors, 0, 1, 0, 0)
    native(changed, ref, actors, 0, 1, 0, first["messages"])
    require(changed["environment"] == first["environment"], "early environment replacement")
    native(again, ref, actors, 1, 2, 0, 0)
    deleted = native(final, ref, actors, 2, 2, 1, again["messages"])
    p4.check_environment([changed, again, final], actors.values())
    require(native(clean, ref, {}, 2, 1, 0, 0) == deleted, "clean mesh mismatch")
    require(smoke.read(live_root / "before.json") == packages(live_root) and
            (live_root / "saved.txt").read_text() == run, "changed Content or save")
    for name, result in (("baked", baked), ("offline", cold)):
        raw = smoke.read(live_root / (name + ".json"))
        require(raw == {k: v for k, v in result.items() if k not in ("phase", "request")}, "durable capture")
    receipt = dict(run=run, pid=first["pid"], connections=[first["request"], again["request"]])
    p4.check_offline(ref, receipt, final, smoke.read(live_root / "offline.ready"), cold, baked)
    return True


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("adapter.py NEW_ABSOLUTE_SCRATCH_TEMPLATE")
    stage(Path(sys.argv[1]).resolve())
