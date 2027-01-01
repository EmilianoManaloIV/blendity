# SPDX-License-Identifier: GPL-2.0-or-later
"""Run only with a native slot, against the joined Godot adapter."""
from pathlib import Path
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
SUITE = {
    "managed_preview": r"1501 preview [1-9]\d* checks, 0 failures",
    "managed_terminal_replay": r"1501 terminal replay [1-9]\d* checks, 0 failures",
    "smoke": r"SMOKE OK: [1-9]\d* messages",
    "ac123": "AC2 failures 0",
    "volume_editor": "VG editor failures 0",
    **{name: rf"{number} [1-9]\d* checks, 0 failures" for name, number in (
        ("scene126", 1208), ("material_slot1296", 1296), ("lighting126", 1209),
        ("project_sync", 1290), ("project_catalog", 1317), ("managed_geometry", 1501))},
}


def validate(code, output, marker):
    # lighting126 deliberately decodes corrupt.png. Godot 4.7 logs these
    # three diagnostics even when the previous texture survives intact.
    if marker == SUITE["lighting126"]:
        match = re.search(r"^PASS unsafe, absent or corrupt fallback preserves the working image: "
                          r"(res://lighting126-\d+-\d+/corrupt\.png)$", output, re.M)
        if match:
            expected = ['ERROR: Condition "!success" is true. Returning: ERR_FILE_CORRUPT',
                        f"ERROR: Error loading image: '{match[1]}'.",
                        "ERROR: Failed to load image. Error 16"]
            diagnostics = [line for line in output[:match.start()].splitlines() if line.startswith("ERROR:")]
            if diagnostics == expected:
                for line in expected:
                    output = output.replace(line + "\n", "", 1)
    if code or re.search(r"(?im)^\s*(?:SCRIPT ERROR:|ERROR:|FAIL(?:ED)?\b)", output):
        raise RuntimeError("Godot reported a failure")
    if marker and not re.search(rf"(?m)^{marker}\s*$", output):
        raise RuntimeError("Missing completion evidence " + marker)


def stage(root):
    project = root / "bridges/godot"
    project.mkdir(parents=True)
    shutil.copytree(HERE / "addons", project / "addons")
    for pattern in ("*_test.gd", "*.jsonl"):
        for source in HERE.glob(pattern):
            shutil.copyfile(source, project / source.name)
    shutil.copyfile(HERE.parents[1] / "tests/managed_terminal_replay.gd",
                    project / "managed_terminal_replay_test.gd")
    # Never start auto-discovery in the import editor.
    config = (HERE / "project.godot").read_text().split("[editor_plugins]")[0]
    config = config.replace("Blendity Live Link (tests)", "Blendity-" + root.name)
    (project / "project.godot").write_text(config)
    fixture = Path("tests/fixtures/livelink_stream.bin")
    (root / fixture).parent.mkdir(parents=True)
    shutil.copyfile(HERE.parents[1] / fixture, root / fixture)
    (project / "qualification.scratch").write_text(root.name)
    return project


def check_import(project):
    image = project / "qualification.png"
    config = (project / "qualification.png.import").read_text()
    match = re.search(r'^path="res://(\.godot/imported/qualification\.png-[a-f0-9]+\.ctex)"', config, re.M)
    if not match:
        raise RuntimeError("Missing imported texture route")
    texture = project / match[1]
    digest = hashlib.md5(image.read_bytes()).hexdigest()
    if f'source_md5="{digest}"' not in texture.with_suffix(".md5").read_text():
        raise RuntimeError("Stale Godot import")
    return hashlib.sha256(texture.read_bytes()).hexdigest()


def qualify(exe):
    root = Path(tempfile.mkdtemp(prefix="godot-qualification-"))
    print("Scratch evidence", root, flush=True)
    project = stage(root)
    env = os.environ.copy()
    for key in ("APPDATA", "LOCALAPPDATA", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"):
        directory = root / key
        directory.mkdir()
        env[key] = str(directory)

    def run(label, args, marker=""):
        result = subprocess.run([exe, "--headless", "--path", str(project), *args],
                                cwd=project, env=env, timeout=180, stdout=subprocess.PIPE,
                                creationflags=getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0),
                                stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
        (root / (label + ".log")).write_text(result.stdout, encoding="utf-8")
        validate(result.returncode, result.stdout, marker)
        print("PASS", label, flush=True)

    def phase(name):
        run(name, ["--script", "res://qualification_test.gd", "--", name],
            rf"1505 {name} [1-9]\d* checks, 0 failures")

    run("scan", ["--import"])
    for name, marker in SUITE.items():
        run(name, ["--script", f"res://{name}_test.gd"], marker)
    phase("save")
    run("import", ["--import"])
    before = check_import(project)
    phase("replace")
    run("reimport", ["--import"])
    if check_import(project) == before:
        raise RuntimeError("Reimport did not change the native texture")
    phase("restart")
    print("Godot scratch suite passed. Atlas preview only. Native bake unverified.")


if __name__ == "__main__":
    qualify(str(Path(sys.argv[1]).resolve(strict=True)))
