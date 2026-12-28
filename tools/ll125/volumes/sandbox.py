# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage fresh joined projects, run four peers or audit archived VG124 observations."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import supplement
import secrets
import shutil
import subprocess
import time
from contextlib import ExitStack

from check import ROOT, FIXTURES, baseline as vg, check_walks, exact, read, require

PROBES = Path(__file__).resolve().parent / "probes"
STAIRS = "b06d8bcbd0efce7b271e8937be92f4eb6deec716ca47de3871981fe1427792d6"


def sha(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf8") as file:
        file.write(value if isinstance(value, str) else json.dumps(value, indent=2, allow_nan=False))


def project(root):
    write(root/"Lobby.uproject", dict(FileVersion=3, EngineAssociation="5.8",
          Modules=[dict(Name="Lobby", Type="Runtime", LoadingPhase="Default")],
          Plugins=[dict(Name=x, Enabled=True) for x in ("BlendityLiveLink", "PythonScriptPlugin")]))
    for name, kind in (("Lobby", "Game"), ("LobbyEditor", "Editor")):
        write(root/f"Source/{name}.Target.cs", f"""using UnrealBuildTool;
public class {name}Target : TargetRules {{
 public {name}Target(TargetInfo target) : base(target) {{
  Type = TargetType.{kind};
  DefaultBuildSettings = BuildSettingsVersion.V7;
  IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
  ExtraModuleNames.Add("Lobby");
 }}
}}
""")
    write(root/"Source/Lobby/Lobby.Build.cs", """using UnrealBuildTool;
public class Lobby : ModuleRules {
 public Lobby(ReadOnlyTargetRules target) : base(target) {
  PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
  PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine"});
 }
}
""")
    write(root/"Source/Lobby/Lobby.cpp", '#include "CoreMinimal.h"\n'
          'IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Lobby, "Lobby");\n')
    write(root/"Config/DefaultEditorPerProjectUserSettings.ini", "[BlendityLiveLink]\nAutoConnect=False\n")
    (root/"Content").mkdir()
    plugin = root/"Plugins/BlendityLiveLink"
    shutil.copytree(ROOT/"bridges/unreal/BlendityLiveLink", plugin)
    shutil.copyfile(PROBES/"HubObserve.cpp", plugin/"Source/BlendityLiveLink/Private/HubObserve.cpp")


def stage(base, revision, inputs, stairs, supplemental=False):
    exact(sha(stairs), STAIRS, "Northlight UE routes")
    base.mkdir()
    write(base/"probe_revision.h", f'#define PROBE_REVISION "{revision}"\n')
    shutil.copyfile(stairs, base/"stairs.txt")
    sources = base/"sources"
    sources.mkdir()
    for i, name in enumerate(vg.SCENES.values()):
        shutil.copyfile(inputs/f"case{i}-auto.scene", sources/name)
    vg.references(sources, FIXTURES)
    project(base/"Live")
    plugin = base/"Live/Plugins/BlendityLiveLink"
    private = plugin/"Source/BlendityLiveLink/Private"
    package = "com.blendity.livelink"
    unity = base/"Unity"
    write(unity/".blendity-smoke-project", revision)
    modules = "ai animation assetbundle audio imageconversion imgui jsonserialize particlesystem physics terrain terrainphysics ui uielements unitywebrequest video xr"
    write(unity/"Packages/manifest.json", dict(dependencies={
        **{"com.unity.modules."+x: "1.0.0" for x in modules.split()},
        "com.unity.test-framework": "1.1.33"}))
    write(unity/"ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 2022.3.22f1\n")
    shutil.copytree(ROOT/"bridges/unity"/package, unity/"Packages"/package)
    (unity/"Assets/Editor").mkdir(parents=True)
    shutil.copyfile(PROBES/"VGProbe.cs", unity/"Packages"/package/"Editor/VGProbe.cs")
    for engine in ("blender", "godot"):
        shutil.copytree(ROOT/"bridges"/engine, base/"bridges"/engine)
    shutil.copyfile(PROBES/"glive.gd", base/"bridges/godot/glive.gd")
    for name in ("live.py", "blive.py", "sender.cpp"):
        shutil.copyfile(PROBES/name, base/name)
    for name, dest in (("HubVolumeHandler.h", private), ("ue_volume.py", base),
                       ("godot_volume.gd", base/"bridges/godot")):
        if supplemental or (PROBES/name).is_file():
            shutil.copyfile(PROBES/name, dest/name)
    if supplemental:
        runpy.run_path(str(PROBES/"ue_volume.py"))["stage_client"](plugin)
    (base/"tools/vg124/live").mkdir(parents=True)
    shutil.copyfile(ROOT/"tools/vg124/live/blender_probe.py", base/"tools/vg124/live/blender_probe.py")
    shutil.copyfile(FIXTURES/"mansion.json", base/"mansion.json")
    for path in (base/"bridges/godot/addons/blendity_livelink/plugin.cfg",
                 base/"bridges/blender/blendity_livelink/blender_manifest.toml"):
        require(re.search(r'^version\s*=\s*"1\.2\.5"', path.read_text(), re.M), str(path))
    exact(read(unity/"Packages"/package/"package.json")["version"], "1.2.5", "Unity")
    exact(read(base/"Live/Plugins/BlendityLiveLink/BlendityLiveLink.uplugin")["VersionName"],
          "1.2.5", "Unreal")
    write(base/"stage.json", dict(revision=revision, supplemental=supplemental, files={
        str(p.relative_to(base)): sha(p) for p in base.rglob("*") if p.is_file()}))


def collect(folder, engine, case):
    require((folder/"done.txt").is_file(), "incomplete sender")
    if engine in ("blender", "godot"):
        require((folder/f"{engine}.wire").stat().st_size > 0, "empty wire")
    if engine == "unreal":
        require((folder/"unreal.finished").exists() and not (folder/"unreal.failure").exists(),
                "Unreal incomplete")
    if engine == "unity":
        trace = (folder/"unity-trace.txt").read_text(encoding="utf-8-sig")
        require(trace.rstrip().endswith(" done"), "Unity incomplete")
        exact(len(re.findall(" connected$", trace, re.M)), 2 if case == "mansion" else 1, "connections")
    states = []
    for tick in range(1, 7 if case == "mixed" else 3 if case in vg.SCENES else 2):
        tag = f"{engine}-{tick}"
        require((folder/(tag+".ok")).is_file(), tag)
        state = read(folder/(tag+".json"))
        if engine == "unity":
            exact(trace.count(tag+" messages "), 1, tag)
            state["tick"] = tick
        exact(state["tick"], tick, "tick")
        for key in ("members", "parts", "meshes", "groups"):
            state[key].sort()
        for key in ("syncEvents", "actions"):
            exact(state[key], [], tag+" "+key)
        if engine == "godot":
            exact(state["worldEvents"], [], tag+" worldEvents")
        if engine == "blender":
            require(not state.keys() & {"support", "rays", "events", "weights", "doorClear",
                                        "wallBlocked", "winners", "walks"}, tag+" physics")
        states.append(state)
    if case == "mixed":
        return dict(start=1, end=6, states=states, syncEvents=[], actions=[])
    if len(states) == 2:
        states[0]["edited"] = states[1]
    return states[0]


def normalize(run, sources, revision, binary, live=False):
    refs = vg.references(sources, FIXTURES)
    mansion = read(FIXTURES/"mansion.json")
    digest = sha(FIXTURES/"mansion.json")
    exact(digest, read(FIXTURES/"manifest.json")["files"]["mansion.json"], "manifest")
    errors = {}
    for case in vg.CASES:
        folder = run/case
        for engine in vg.ENGINES:
            key = f"{engine}.{case}"
            try:
                row = collect(folder, engine, case)
                source = refs[vg.SCENES[case]]["sha256"] if case in vg.SCENES else digest
                row.update(engine=engine, case=case, revision=revision, binary=binary,
                           mode="live" if live else "replay", bridge="1.2.5" if live else "1.2.4",
                           session=folder.resolve().as_posix(), source="receiver", sha256=source)
                if live:
                    write(run/(key+".json"), row)
                vg.check(dict(row, bridge="1.2.4"), engine, case, revision, refs, mansion, digest)
            except (OSError, ValueError, KeyError, TypeError) as exc:
                errors[key] = str(exc)
    return errors


def commands(args, folder):
    base = args.base
    return {
        "sender": [args.sender, folder.name, folder.as_posix(), *vg.ENGINES],
        "unity": [args.unity, "-batchmode", "-nographics", "-projectPath", base/"Unity",
                  "-executeMethod", "VGProbe.Start", "-logFile", folder/"unity-editor.log"],
        "blender": [args.blender, "-b", "--factory-startup", "--disable-autoexec", "-t", "1",
                    "--python-exit-code", "1", "-P", base/"blive.py"],
        "godot": [args.godot, "--headless", "--path", base/"bridges/godot", "--script", "res://glive.gd"],
        "unreal": [args.unreal, base/"Live/Lobby.uproject", "/Engine/Maps/Entry", "-unattended",
                   "-nullrhi", "-nosound", "-nosplash", "-nop4", "-NoLiveCoding", "-NoCrashDialog",
                   "-NoAnalytics", "-stdout", "-FullStdOutLogOutput", f"-UserDir={base}/LiveUser",
                   "-DDC=(Local)", f"-LocalDataCachePath={base}/Cache", f"-abslog={folder}/unreal-editor.log",
                   f"-ExecutePythonScript={base}/live.py"],
    }


def prepare_case(base, folder):
    root = base.resolve(strict=True)
    relative = folder.absolute().relative_to(base.absolute())
    require(relative.parts and ".." not in relative.parts and
            folder.resolve() == root/relative, "expected isolated scratch case")
    folder.mkdir(exist_ok=True)
    source = folder/"input.scene"
    require(all(p.name == "input.scene" and not p.is_symlink() and p.is_file()
                and p.stat().st_nlink == 1 for p in folder.iterdir()), "expected fresh scratch case")

    # Workspace discovers opt-in markers beside the copied and saved scenes.
    scenes = ["source.scene"]
    if source.exists():
        scenes.append(source.name)
    for scene in scenes:
        marker = folder/(scene+".ll125")
        marker.mkdir()
        write(marker/"identity", secrets.token_hex(16))


def launch(args, folder, *, binary=None, offline=False):
    enabled = getattr(args, "supplement", False)
    require(not (binary or offline) or enabled, "supplement opt-in")
    if offline:
        require(folder == args.base/"run/supplement/wall" and folder.resolve() == folder,
                "offline wall only")
        exact(read(folder/"exit.json"), dict.fromkeys(("sender", *vg.ENGINES), 0), "wall exit")
        require((folder/"fixtures.json").is_file(), "wall barriers")
    else:
        prepare_case(args.base, folder)
    plan = supplement.create_plan(folder, args.revision, binary, write) if binary else None
    logs = folder/"offline" if offline else folder
    if offline:
        logs.mkdir()
    commands_by_name = commands(args, logs)
    if offline:
        del commands_by_name["sender"]
    jobs = {}
    deadline = time.monotonic() + 900
    with ExitStack() as files:
        try:
            for name, cmd in commands_by_name.items():
                env = dict(os.environ, VG_ROOT=str(args.base), VG_RUN=str(folder), VG_FOLDER=str(folder),
                           VG_MANSION=str(args.base/"mansion.json"), VG_CASE="offline" if offline else folder.name,
                           PYTHONDONTWRITEBYTECODE="1")
                env.pop("VG_SUPPLEMENT", None)
                env.pop("VG_OFFLINE", None)
                if enabled:
                    env["VG_SUPPLEMENT"] = "1"
                if offline:
                    env["VG_OFFLINE"] = "1"
                keys = ["BLENDITY_" + k for k in ("PREFS_DIR", "PROJECT", "TEST_DIR", "TRASH", "CACHE_DIR", "AI_DIR")]
                if name == "sender":
                    keys.remove("BLENDITY_PROJECT")
                    env["BLENDITY_PROJECT"] = str(folder.resolve())
                    env["PATH"] = str(args.dlls) + os.pathsep + os.environ["PATH"]
                if name in ("blender", "godot"):
                    keys.extend("APPDATA LOCALAPPDATA HOME USERPROFILE BLENDER_USER_CONFIG BLENDER_USER_SCRIPTS BLENDER_USER_DATAFILES BLENDER_USER_EXTENSIONS".split())
                for key in keys + ["TEMP", "TMP"]:
                    path = logs/"env"/name/key
                    path.mkdir(parents=True)
                    env[key] = str(path)
                write(logs/(name+".command.json"), list(map(str, cmd)))
                jobs[name] = subprocess.Popen(cmd, env=env, cwd=folder,
                    stdout=files.enter_context((logs/(name+".log")).open("xb")),
                    stderr=subprocess.STDOUT, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                if name == "sender":
                    while not (folder/"port.txt").is_file():
                        require(jobs[name].poll() is None and time.monotonic() < deadline, "sender startup")
                        time.sleep(.2)
                    exact((folder/"probe-revision.txt").read_text().strip(), args.revision, "linked sender")
            if enabled:
                write(logs/"pids.json", {name: job.pid for name, job in jobs.items()})
            while any(job.poll() is None for job in jobs.values()):
                require(time.monotonic() < deadline, "case timeout")
                for name, job in jobs.items():
                    if plan and job.poll() == 0:
                        require((folder/"done.txt").is_file(), f"{name} exited before done")
                    require(job.poll() in (None, 0), f"{name} failed in {folder}")
                time.sleep(.25)
        finally:
            for job in jobs.values():
                if job.poll() is None:
                    job.kill()
                job.wait()
            write(logs/"exit.json", {name: job.returncode for name, job in jobs.items()})
    require(all(job.returncode == 0 for job in jobs.values()), "nonzero process exit")
    if plan:
        supplement.verify_sender(folder, plan, sha, write)


def run(args):
    stage_info = read(args.base/"stage.json")
    exact(stage_info.get("supplemental", False), args.supplement, "stage mode")
    exact(stage_info["revision"], args.revision, "staged revision")
    require((args.base/"Live/Binaries/Win64/UnrealEditor-Lobby.dll").is_file(), "build LobbyEditor")
    for path, digest in stage_info["files"].items():
        exact(sha(args.base/path), digest, path)
    for name in ("sender", *vg.ENGINES):
        require(getattr(args, name).is_file(), name)
    binary = sha(args.sender)
    link = read(args.base/"link.json")
    exact(link["revision"], args.revision, "link revision")
    exact(link["binary"], binary, "linked binary")
    build = Path(link["build"])
    exact((build/"revision.txt").read_text().strip(), args.revision, "runtime revision")
    args.dlls = build/"dist/windows"
    require(args.dlls.is_dir(), "matching release runtime missing")
    target = args.base/"run"
    target.mkdir()
    sources = args.base/"sources"
    vg.references(sources, FIXTURES)
    for case in ("mansion", "mixed", *vg.SCENES):
        folder = target/case
        folder.mkdir()
        if case in vg.SCENES:
            shutil.copyfile(sources/vg.SCENES[case], folder/"input.scene")
        exact(sha(args.sender), binary, "changed sender")
        launch(args, folder)
    errors = normalize(target, sources, args.revision, binary, True)
    for engine in vg.ENGINES:
        if engine == "blender":
            continue
        try:
            trace = target/"northlight"/(engine+"-walks.json")
            walks = json.loads(trace.read_bytes(), object_pairs_hook=vg.unique)
            write(target/(engine+".walks.json"), walks)
            check_walks(walks, True)
        except (OSError, ValueError, TypeError, KeyError) as exc:
            errors[engine+".walks"] = str(exc)
    write(target/"baseline.json", dict(errors=errors, revision=args.revision, binary=binary,
          scope="five scenes and controller walks only", supplements="pending"))
    if args.supplement and not errors:
        supplement.schedule(args, target, binary, launch, sha)
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    prepare = actions.add_parser("stage")
    execute = actions.add_parser("run")
    audit = actions.add_parser("audit")
    for sub in (prepare, execute, audit):
        sub.add_argument("base", type=Path)
        sub.add_argument("revision")
    for sub in (prepare, execute):
        sub.add_argument("--supplement", action="store_true")
    prepare.add_argument("--inputs", required=True, type=Path)
    prepare.add_argument("--stairs", required=True, type=Path)
    audit.add_argument("--archive", required=True, type=Path)
    for name in ("sender", *vg.ENGINES):
        execute.add_argument("--"+name, required=True, type=lambda x: Path(x).resolve())
    args = parser.parse_args()
    args.base = args.base.resolve()
    require(re.fullmatch("[a-f0-9]{40}", args.revision), "full SHA")
    if args.action == "audit":
        errors = normalize(args.archive, args.base/"sources", args.revision, "0"*64)
    else:
        head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        exact(head, args.revision, "joined checkout")
        require(" " not in str(args.base), "use a short scratch path without spaces")
        if args.action == "stage":
            stage(args.base, args.revision, args.inputs, args.stairs, args.supplement)
            print("Staged", args.base)
            return 0
        errors = run(args)
    print(json.dumps(dict(action=args.action, errors=errors), indent=2))
    return int(bool(errors))


if __name__ == "__main__":
    raise SystemExit(main())
