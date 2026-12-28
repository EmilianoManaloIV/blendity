# SPDX-License-Identifier: GPL-2.0-or-later
"""Native capture entry points. Only run in disposable Hub-scheduled copies."""
import argparse
import json
import os
import secrets
from pathlib import Path
import subprocess

import gallery_camera

from collect import check_reference, receipts, schedule, verify, visual, require


def launch(args, cwd, log, nonce=None):
    env = dict(os.environ, BLENDITY_PROJECT=str(cwd), BLENDITY_PREFS_DIR=str(log.parent / "prefs"))
    if nonce:
        env["BLENDITY_REFERENCE_ID"] = nonce
    with log.open("xb") as stream:
        subprocess.run(args, cwd=cwd, env=env, stdout=stream, stderr=subprocess.STDOUT,
                       timeout=3600, check=True)


def reference(exe, staged, folder, linear, nonce=None, exposure=0):
    # The staged copy already carries the active gallery camera and evaluated edit.
    commands = ["open " + str(staged), "blockout wait", "activecamera", "set Render.ResolutionX 1920", "set Render.ResolutionY 1080",
                "set Render.RenderEngine " + ("Path" if linear else "Rasterized")]
    if nonce:
        require(visual.number(exposure), "gallery exposure")
        commands.extend(["device cpu", "set Render.ViewTransform Standard", f"set Render.Exposure {exposure}"])
    commands.extend(["set Render.Denoise false", "render wait", "saverender " + str(folder / "reference.png")])
    if linear:
        commands.append("saverender " + str(folder / "reference.exr"))
    args = [exe, "--headless-screenshot", folder / "editor.png",
            "--size", "1280x720", "--frames", "2"]
    for command in commands:
        args.extend(["--cmd", command])
    launch(args, staged.parent, folder / "reference.log", nonce)


def unreal(profile, m, settings):
    values = [m["lens"], m["sensor_mm"], m["exposure_ev"], settings["fog"],
              settings["bloom"], settings["vignette"]]
    require(all(visual.number(v) for v in values), "invalid UE request")
    return "Blendity.Capture " + profile + " 1920 1080 0 0 1920 1080 " + " ".join(
        format(v, ".10f").rstrip("0").rstrip(".") for v in values)


def receive(exe, staged, folder, sheet):
    profile = sheet["profile"]
    if profile.startswith("Blender"):
        script = Path(__file__).with_name("blender_shot.py").resolve()
        launch([exe, "--background", "--factory-startup", "--disable-autoexec", staged,
                "--python-exit-code", "1", "--python", script, "--", folder],
               staged.parent, folder / "blender.log")
        return
    m = sheet["destination"]["Display"]
    require(sheet["eye"] == "Mono", "mono-only bridge")
    if profile.startswith("Unreal"):
        command = unreal(profile, m, sheet["unreal"])
        with (folder / "command.txt").open("x", encoding="utf8") as stream:
            stream.write(command)
        print(command)
        return
    if profile.startswith("Unity"):
        launch([exe, "-batchmode", "-projectPath", staged, "-executeMethod", "VisualShot.Run",
                "-visualFolder", folder, "-logFile", folder / "editor.log", "-quit"],
               staged, folder / "unity.log")
    else:
        launch([exe, "--path", staged, "--resolution", "1920x1080",
                "--script", "res://visual_shot.gd", "--", folder], staged, folder / "godot.log")


def seal(folder, sheet):
    """Pin original outputs once, before comparison. Never refresh an old receipt."""
    check_reference(folder, sheet)
    sheet["files"] = receipts(folder, sheet["profile"], "Linear" in sheet["destination"])
    with (folder / "observations.json").open("x", encoding="utf8") as output:
        json.dump(sheet, output, allow_nan=False, indent=2)


def template(scene, profile, eye, revision, inputs, shot):
    sheet = dict(scene=scene, profile=profile, eye=eye, inputs=inputs, shot=shot,
                 joined=revision, locked=False, calibrated=False, stage=None, route=None,
                 exceptions=[], probes={key: [] for key in visual.GROUPS})
    for side in ("reference", "destination"):
        entry = dict(materials=[], landmarks={})
        outputs = ["Display"]
        if profile == "UnityUrp" or (profile.startswith("Blender") and side == "reference"):
            outputs.append("Linear")
        if profile.startswith("Blender") and side == "destination":
            outputs.clear()
        for output in outputs:
            entry[output] = dict(scene=scene, profile="Blendity" if side == "reference" else profile,
                                 version=1, width=1920, height=1080, crop=[0, 0, 1920, 1080],
                                 output=output, eye=eye, time_us=round(shot["tick"] * 1000000 / 60),
                                 color_space="sRGB" if output == "Display" else "Rec709")
        if profile == "UnityUrp":
            for output in outputs:
                del entry[output]["time_us"]  # Gallery ticks are requests only.
        sheet[side] = entry
    return sheet


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("action", choices=["prepare", "reference", "receiver", "seal"])
    p.add_argument("gallery", type=Path)
    p.add_argument("raw", type=Path)
    p.add_argument("scene", choices=visual.SCENES)
    p.add_argument("profile", choices=visual.PROFILES)
    p.add_argument("tick", type=int)
    p.add_argument("eye", choices=["Mono", "Left", "Right"])
    p.add_argument("--revision")
    p.add_argument("--unreal-png", type=Path)
    p.add_argument("--exe", type=Path)
    p.add_argument("--staged", type=Path)
    a = p.parse_args()
    inputs, ticks = schedule(a.gallery, a.scene)
    folder = a.raw.resolve() / a.scene / a.profile / str(a.tick) / a.eye
    if a.action == "prepare":
        require(a.revision and len(a.revision) == 40, "supply joined SHA")
        shot = ticks[a.tick][a.eye]
        sheet = template(a.scene, a.profile, a.eye, a.revision, inputs, shot)
        if a.profile == "UnityUrp":
            defaults = verify.read(a.gallery / (a.scene + ".json"))["camera"]
            sheet.update(reference_camera=f"Gallery_{a.scene}_{a.tick}_{a.eye}",
                         requested_camera=gallery_camera.camera(shot, defaults))
        folder.mkdir(parents=True)
        (folder / "sheet.json").write_text(json.dumps(sheet, indent=2), encoding="utf8")
        return
    sheet = verify.read(folder / "sheet.json")
    require(sheet["scene"] == a.scene and sheet["profile"] == a.profile and sheet["eye"] == a.eye
            and sheet["inputs"] == inputs and sheet["shot"] == ticks[a.tick][a.eye], "wrong sheet")
    require(not (folder / "observations.json").exists(), "sealed run")
    if a.action == "seal":
        if a.unreal_png:
            require(a.profile.startswith("Unreal") and a.unreal_png.suffix == ".png", "UE PNG")
            for ext in (".png", ".txt"):
                with (folder / ("image" + ext)).open("xb") as stream:
                    stream.write(a.unreal_png.with_suffix(ext).read_bytes())
        seal(folder, sheet)
        return
    if a.action == "receiver" and a.profile.startswith("Unreal"):
        receive(None, None, folder, sheet)
        return
    require(a.exe and a.staged, "supply executable and isolated staged copy")
    exe, staged = a.exe.resolve(strict=True), a.staged.resolve(strict=True)
    require(a.gallery.resolve() not in staged.parents and staged != a.gallery.resolve(),
            "use a staged copy outside the gallery")
    if a.action == "reference":
        require(staged.suffix == ".scene" and not any(folder.glob("reference.*")), "fresh shot required")
        stamp = {k: sheet[k] for k in ("shot", "inputs", "joined", "scene", "profile", "eye")}
        stamp.update(filename=staged.name, staged=verify.digest(staged), binary=verify.digest(exe))
        if a.profile == "UnityUrp":
            stamp["run"] = secrets.token_hex(16)
        (folder / "reference.json").write_text(json.dumps(stamp), encoding="utf8")
        linear = a.profile.startswith("Blender") or a.profile == "UnityUrp"
        reference(exe, staged, folder, linear, stamp.get("run"),
                  sheet.get("requested_camera", {}).get("exposure_ev", 0))
        check_reference(folder, sheet)
        require((folder / "reference.png").is_file(), "missing reference")
        if linear:
            require((folder / "reference.exr").is_file(), "missing linear render")
    else:
        receive(exe, staged, folder, sheet)


if __name__ == "__main__":
    main()
