# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with a Hub slot, UnrealEditor-Cmd and a built, joined BlendityLiveLink plugin."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import sys

PREFIX = "Blendity.LiveLink."
SUITE = ("Replay", "SceneBridge", "SharedPreview", "ManagedSnapshot", "ProjectSync126", "ReferenceInventory",
         "Bulk", "Lighting.Conversion", "SavedPair1423", "JoinedReceiver")
STAGE = "Stage1207"
REOPEN = "Reopen1207"


def verify(report, cases):
    tests = report["tests"]
    for case in cases:
        matches = [row for row in tests if row["fullTestPath"] == PREFIX + case]
        if len(matches) != 1 or matches[0]["state"] != "Success" or matches[0]["errors"] != 0:
            raise ValueError(f"Missing, repeated or unsuccessful case {case}")
        messages = [entry["event"]["message"] for entry in matches[0]["entries"]]
        if any("skipped" in message.lower() for message in messages):
            raise ValueError(f"Skipped case {case}")
        if case == "JoinedReceiver" and not any("/Game/BlendityStage/Bake_" in m for m in messages):
            raise ValueError("Missing disconnected bake evidence")


def prepare(root, plugin):
    # No caller-provided project or shared pairing files.
    target = root / "Plugins" / "BlendityLiveLink"
    target.mkdir(parents=True)
    shutil.copy2(plugin / "BlendityLiveLink.uplugin", target)
    shutil.copytree(plugin / "Binaries", target / "Binaries")
    repo = Path(__file__).resolve().parents[2]
    (target / "Resources").mkdir()
    stream = plugin / "Resources/livelink_stream.bin"
    if not stream.is_file():
        stream = repo / "tests/fixtures/livelink_stream.bin"
    shutil.copyfile(stream, target / "Resources/livelink_stream.bin")
    subprocess.run([sys.executable, "-B", repo / "tools/ll125/tests/1099/bulk.py", root],
                   check=True, timeout=60)
    project = root / "Qualification.uproject"
    project.write_text(json.dumps({"FileVersion": 3, "Plugins": [
        {"Name": "BlendityLiveLink", "Enabled": True}]}), encoding="utf-8")
    (root / "Probe1207.scratch").touch()
    (root / "Content").mkdir()
    (root / "Config").mkdir()
    (root / "Config/DefaultEditorPerProjectUserSettings.ini").write_text(
        "[BlendityLiveLink]\nAutoConnect=False\n", encoding="utf-8")
    return project


def run(editor, project, phase, cases, *options):
    report = project.parent / phase
    selection = "+".join(PREFIX + case for case in cases)
    subprocess.run([editor, project, *options, "-unattended", "-nullrhi", "-NoSound",
                    "-NoSplash", "-NoP4", "-NoSourceControl", "-NoLiveCoding", "-corelimit=2",
                    "-NoAnalytics", "-NoCrashDialog", "-DDC=InstalledNoZenLocalFallback",
                    "-BlendityDisposableMaps",
                    f"-ExecCmds=Automation RunTests {selection}; Quit",
                    "-TestExit=Automation Test Queue Empty", f"-ReportExportPath={report}",
                    f"-abslog={project.parent / (phase + '.log')}"],
                   cwd=project.parent, check=True, timeout=1800,
                   creationflags=getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0))
    verify(json.loads((report / "index.json").read_text(encoding="utf-8-sig")), cases)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("editor", type=Path)
    parser.add_argument("built_plugin", type=Path)
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix="BlendityUnreal-")).resolve()
    print(f"Disposable project and evidence in {root}", flush=True)
    project = prepare(root, args.built_plugin.resolve(strict=True))
    editor = args.editor.resolve(strict=True)
    run(editor, project, "workflow", SUITE)
    run(editor, project, "stage", (STAGE,), "-BlendityStage1207")
    room = root / "Content/BlendityStage/Room1207.umap"
    if not room.is_file() or not room.stat().st_size:
        raise ValueError("The staged UV fixture was not saved")
    run(editor, project, "reopen", (REOPEN,), "/Game/BlendityStage/Room1207", "-BlendityVerifySavedMap1207")
    print("Unreal transient lighting, disconnected bake and saved UV fixture passed")


if __name__ == "__main__":
    main()
