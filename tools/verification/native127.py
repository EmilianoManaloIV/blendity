# SPDX-License-Identifier: GPL-2.0-or-later
"""Run one Hub-reserved native regression at a time. Default to offline planning."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ROOMS = {"unity": "room/smoke.py", "unreal": "room_unreal/room126.py",
         "godot": "room_godot/godot_room.py", "blender": "room_blender/run.py"}
# C6 link127::report, measured after pairing. Never infer support from an executable.
FEATURES = ("geometry126 collision126 recovery126 managed127 texture126 jpeg hdr126 exrzip "
            "alpha126 edge4096 edge8192 lights lighting126 volumes126 atlas bake127 auto127 enforce127").split()


def discover():
    shell = shutil.which("pwsh") or "powershell.exe"
    output = subprocess.check_output([shell, "-NoProfile", "-NonInteractive", "-File",
                                      str(HERE / "native127_runtimes.ps1")])
    return json.loads(output.decode("utf-8-sig"))


def inventory(found):
    return {name: {"available": found[name], "runtime": "found" if found[name] else "missing",
                   "room": "unverified", "references": "unverified",
                   "capabilities": capabilities({})} for name in ROOMS}


def capabilities(observed):
    if not isinstance(observed, dict) or observed.keys() - set(FEATURES):
        raise ValueError("unknown capability")
    if any(type(value) is not bool for value in observed.values()):
        raise ValueError("expected C6 booleans")
    return {key: "unverified" if key not in observed else
            "supported" if observed[key] else "unsupported" for key in FEATURES}


def select(found, engine, version):
    matches = [row for row in found[engine] if version and row["version"] == version]
    if len(matches) != 1 or not Path(matches[0]["path"]).is_file():
        raise ValueError(f"{engine} {version}: missing or ambiguous runtime")
    return matches[0]


def compare(engine, runtime, plan, runs, observed):
    from budgets127 import report
    if plan["context"]["engine"] != f"{engine} {runtime['version']}":
        raise ValueError("Q1 runtime differs from selected installation")
    result = report(plan, runs)
    result.update(runtime=runtime, capabilities=capabilities(observed))
    return result


def script(path, *args):
    return [sys.executable, "-B", str(path), *map(str, args)]


def room_commands(engine, editor, scratch, sender):
    probe = ROOT / "tools/artist126/hub" / ROOMS[engine]
    trial = scratch / "room"
    args = [sender, editor]
    steps = []
    frames = {"unity": 30000, "unreal": 18000, "godot": 3000}
    if engine == "unreal":
        build = editor.parents[2] / "Build/BatchFiles/Build.bat"
        steps = [script(probe, "stage", trial),
                 [str(build), "LobbyEditor", "Win64", "Development",
                  f"-Project={trial / 'Live/Lobby.uproject'}", "-WaitMutex", "-NoHotReload"]]
        args = ["--sender", sender, "--editor", editor]
    extra = ["--frames", frames[engine]] if engine in frames else []
    return steps + [script(probe, "run", trial, *args, *extra, "--persist"),
                    script(probe, "verify", trial, *args, "--persist")]


def qualification(args, editor, scratch):
    bridges = ROOT / "bridges"
    if args.engine == "unity":
        if not args.house or not args.house.is_dir() or scratch.is_relative_to(args.house.resolve()):
            raise ValueError("supply a separate disposable --house source copy for A5")
        return [script(bridges / "unity/qualify_unity.py", editor, args.house.resolve(), scratch / "unity")]
    if args.engine == "godot":
        console = editor.with_name(editor.stem + "_console.exe")
        return [script(bridges / "godot/qualify_godot.py", console)]
    if args.engine == "blender":
        return [[str(editor), "--background", "--factory-startup", "--python-exit-code", "1",
                 "--python", str(bridges / "blender/qualification_test.py")]]
    project = scratch / "Live/Lobby.uproject"
    build = editor.parents[2] / "Build/BatchFiles/Build.bat"
    return [[str(build), "LobbyEditor", "Win64", "Development", f"-Project={project}",
             "-WaitMutex", "-NoHotReload"],
            script(bridges / "unreal/qualify_unreal.py", editor.with_name("UnrealEditor-Cmd.exe"),
                   project.parent / "Plugins/BlendityLiveLink")]


def stage_unreal(root):
    sys.path.insert(0, str(ROOT / "tools/ll125/volumes"))
    try:
        from sandbox import project
        project(root / "Live")
        resources = root / "Live/Plugins/BlendityLiveLink/Resources"
        resources.mkdir(exist_ok=True)
        shutil.copyfile(ROOT / "tests/fixtures/livelink_stream.bin", resources / "livelink_stream.bin")
    finally:
        sys.path.pop(0)


def verify_unreal(root):
    # A6 creates one disposable project in the trial's private TEMP.
    projects = list((root / "temp").glob("BlendityUnreal-*"))
    if len(projects) != 1:
        raise ValueError("missing Unreal qualification project or ambiguous evidence")
    project = projects[0]
    sys.path.insert(0, str(ROOT / "bridges/unreal"))
    try:
        import qualify_unreal as a6
    finally:
        sys.path.pop(0)
    for phase, cases in (("workflow", a6.SUITE), ("stage", (a6.STAGE,)), ("reopen", (a6.REOPEN,))):
        path = project / phase / "index.json"
        if not path.is_file():
            raise ValueError(f"missing Unreal {phase} report")
        report = json.loads(path.read_text(encoding="utf-8-sig"))
        a6.verify(report, cases)
        if any(row["state"] != "Success" for row in report["tests"]):
            raise ValueError(f"Unreal {phase} failed or skipped")
    room = project / "Content/BlendityStage/Room1207.umap"
    if not room.is_file() or not room.stat().st_size:
        raise ValueError("missing Unreal saved UV fixture")


def commands(args, editor, scratch):
    if args.case == "qualify":
        return qualification(args, editor, scratch)
    if args.case == "room":
        return room_commands(args.engine, editor, scratch, args.sender)
    if args.case == "connected" and args.engine == "unity":
        return [script(HERE / "connected_room127.py", scratch / "connected",
                       args.tests, args.sender, editor)]
    raise ValueError(f"{args.engine} has no {args.case} driver")


def new_root(path):
    path = path.resolve()
    if path.is_relative_to(ROOT) or not path.parent.is_dir():
        raise ValueError("choose a fresh directory under an existing external scratch root")
    for parent in path.parents:
        if any((parent / marker).exists() for marker in
               ("Assets", "ProjectSettings", "project.godot", ".git")) or any(parent.glob("*.uproject")):
            raise ValueError(f"scratch overlaps a project at {parent}")
    path.mkdir()
    return path


def run(args, runtime):
    root = args.scratch.resolve()
    if args.case == "qualify" and args.engine in ("godot", "unreal") and not runtime.get("console"):
        raise ValueError(f"{args.engine}: missing console executable matching {runtime['version']}")
    steps = commands(args, Path(runtime["path"]), root)
    receipt = dict(engine=args.engine, runtime=runtime, case=args.case, steps=steps, status="planned")
    if not args.execute:
        return receipt
    for step in steps:
        for item in step:
            if item.endswith((".py", ".exe", ".bat")) and not Path(item).is_file():
                raise FileNotFoundError(f"missing joined input: {item}")
    from room127 import prepare
    new_root(root)
    prepare(root / "fixture")
    unreal = args.case == "qualify" and args.engine == "unreal"
    if unreal:
        stage_unreal(root)
    temp = root / "temp"
    temp.mkdir()
    env = dict(os.environ, BLENDITY_PROJECT=str(root / "fixture"), BLENDITY_TRASH=str(root / "trash"),
               TMP=str(temp), TEMP=str(temp), TMPDIR=str(temp), PYTHONDONTWRITEBYTECODE="1")
    with (root / "commands.json").open("x", encoding="utf8") as output:
        json.dump(receipt, output, indent=2)
    for index, step in enumerate(steps):
        with (root / f"{index}.log").open("xb") as log:
            subprocess.run(step, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    if unreal:
        verify_unreal(root)
    if args.case == "qualify" and args.engine == "blender":
        marker = b"PASS Blender reload, evaluated references, shared archive, float preview and local exclusion"
        if marker not in (root / "0.log").read_bytes().splitlines():
            raise ValueError("missing Blender qualification result")
    receipt["status"] = "commands completed"
    with (root / "completed.json").open("x", encoding="utf8") as output:
        json.dump(receipt, output, indent=2)
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    tasks = parser.add_subparsers(dest="action", required=True)
    tasks.add_parser("inventory")
    trial = tasks.add_parser("trial")
    metrics = tasks.add_parser("compare")
    for command in (trial, metrics):
        command.add_argument("engine", choices=ROOMS)
        command.add_argument("version")
    trial.add_argument("case", choices=["room", "connected", "qualify"])
    trial.add_argument("scratch", type=Path)
    trial.add_argument("--sender", type=Path)
    trial.add_argument("--house", type=Path)
    trial.add_argument("--tests", type=Path)
    trial.add_argument("--execute", action="store_true", help="requires reserved Hub slot")
    for name in ("plan", "runs", "capabilities"):
        metrics.add_argument(name, type=Path)
    args = parser.parse_args()
    found = discover()
    if args.action == "inventory":
        result = inventory(found)
    else:
        runtime = select(found, args.engine, args.version)
        if args.action == "compare":
            from budgets127 import read
            result = compare(args.engine, runtime, read(args.plan), read(args.runs), read(args.capabilities))
        else:
            if args.case == "connected" and not args.tests:
                parser.error("connected requires --tests")
            if args.case != "qualify":
                if not args.sender or not args.sender.is_file():
                    parser.error("room and connected require --sender")
                args.sender = args.sender.resolve()
            if args.tests:
                args.tests = args.tests.resolve(strict=True)
            result = run(args, runtime)
    print(json.dumps(result, indent=2, allow_nan=False))
    return int(bool(result.get("violations")) or
               (args.action == "inventory" and not all(found.values())))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, TypeError, AttributeError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
