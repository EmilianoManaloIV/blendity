# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare or verify CPU-only reference camera copies and blank observation sheets."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess

from capture import template
from collect import require, schedule, verify, visual


def package_files(package, revision):
    require(re.fullmatch("[0-9a-f]{40}", revision), "full SHA required")
    paths = ["tools/ll125/visual", "tools/ll125/live", "tools/ll125/gallery",
             "tools/image_compare.py", "bridges/blender/blendity_livelink/compare_capture.py",
             "bridges/godot/addons/blendity_livelink/capture.gd",
             "bridges/unity/com.blendity.livelink/Editor/RenderProfiles.cs",
             "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkRender.cpp"]
    listing = subprocess.check_output(["git", "ls-tree", "-r", revision, "--", *paths],
                                      cwd=Path(__file__).resolve().parents[3], text=True)
    hashes = {}
    for line in listing.splitlines():
        info, name = line.split("\t")
        data = (package / name).read_bytes()
        normalized = data.replace(b"\r\n", b"\n")
        blob = hashlib.sha1(f"blob {len(normalized)}\0".encode() + normalized).hexdigest()
        require(info.split()[-1] == blob, "wrong package file " + name)
        hashes[name] = hashlib.sha256(data).hexdigest()
    for path in paths:
        require(any(k == path or k.startswith(path + "/") for k in hashes), path)
    return hashes


def camera(shot, defaults):
    for key in ("xyz", "target"):
        require(len(shot[key]) == 3 and all(map(visual.number, shot[key])), "invalid " + key)
    for v in (defaults["verticalFov"], shot.get("horizontal_fov_deg", 60)):
        require(visual.number(v) and 1 <= v <= 179, "invalid field of view")
    for v in (shot.get("near_m", .1), shot.get("lens_mm", 50)):
        require(visual.number(v) and v > 0, "invalid near or focal length")
    require(.001 <= shot.get("near_m", .1) <= 100, "near outside camera range")
    require(visual.number(shot.get("eye_offset_local_x_m", 0)), "invalid offset")
    dx, dy, dz = (t-p for t, p in zip(shot["target"], shot["xyz"]))
    require(math.hypot(dx, dz) > 1e-8, "undefined yaw")
    yaw = math.atan2(dx, dz)
    pitch = -math.atan2(dy, math.hypot(dx, dz))
    # Blendity local +Z, Y up. Shift parallel eyes along camera-local X.
    offset = shot.get("eye_offset_local_x_m", 0)
    x, y, z = shot["xyz"]
    position = [x + offset*math.cos(yaw), y, z - offset*math.sin(yaw)]
    sx, cx = math.sin(pitch/2), math.cos(pitch/2)
    sy, cy = math.sin(yaw/2), math.cos(yaw/2)
    quat = [cy*sx, sy*cx, -sy*sx, cy*cx]
    span = 36*1080/1920
    lens = span / (2*math.tan(math.radians(defaults["verticalFov"])/2))
    if "horizontal_fov_deg" in shot:
        lens = 18/math.tan(math.radians(shot["horizontal_fov_deg"])/2)
    lens = shot.get("lens_mm", lens)
    require(1 <= math.degrees(2*math.atan(span/(2*lens))) <= 179, "unsupported camera lens")
    return dict(position=position, quaternion=quat, euler=[math.degrees(pitch), math.degrees(yaw), 0],
                vertical_fov_deg=math.degrees(2*math.atan(span/(2*lens))),
                sensor_mm=36, lens=lens, near_m=shot.get("near_m", .1), far_m=1000,
                exposure_ev=shot.get("exposure_ev", defaults["exposureEV"]))


def reference_copy(raw, name, cam):
    ids = re.findall(rb"^object (\d+) ", raw, re.M)
    require(ids and not re.search(rb"^active_camera ", raw, re.M) and name.encode() not in raw,
            "ambiguous camera")
    oid = max(map(int, ids)) + 1
    transform = cam["position"] + cam["quaternion"] + [1, 1, 1] + cam["euler"]
    fields = dict(Physical_Camera=0, Field_Of_View=cam["vertical_fov_deg"],
                  Near=cam["near_m"], Far=cam["far_m"])
    lines = [f"active_camera {oid}", f'object {oid} 0 "{name}" 1',
             "transform " + " ".join(format(v, ".12g") for v in transform), "component Camera 1"]
    lines.extend(f"  {key} {value}" for key, value in fields.items())
    return raw + ("\n" + "\n".join(lines) + "\nend\nend\n").encode()


def stage(package, revision, gallery, root, check):
    hashes = package_files(package, revision)
    if not check:
        root.mkdir()
    jobs = []
    expected = set()

    def emit(relative, value):
        data = value if isinstance(value, bytes) else (
            json.dumps(value, sort_keys=True, indent=2, allow_nan=False) + "\n").encode()
        path = root / relative
        expected.add(path)
        if check:
            require(not path.is_symlink() and path.read_bytes() == data, "changed job " + str(path))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as stream:
                stream.write(data)

    for scene in visual.SCENES:
        inputs, ticks = schedule(gallery, scene)
        plan = verify.read(gallery / (scene + ".json"))
        raw = (gallery / (scene + ".scene")).read_bytes()
        emit(f"gallery/{scene}.scene", raw)
        emit(f"gallery/{scene}.json", (gallery / (scene + ".json")).read_bytes())
        for tick, eyes in ticks.items():
            for eye, shot in eyes.items():
                cam = camera(shot, plan["camera"])
                name = f"Gallery_{scene}_{tick}_{eye}"
                scene_path = f"references/{name}/{name}.scene"
                emit(scene_path, reference_copy(raw, name, cam))
                control = None
                if scene == "vr" and tick == 120:
                    control = f"controls/{name}/{name}_Control.scene"
                    emit(control, reference_copy(raw, name + "_Control", dict(cam, near_m=.03)))
                for profile in visual.PROFILES:
                    folder = f"raw/{scene}/{profile}/{tick}/{eye}"
                    sheet = template(scene, profile, eye, revision, inputs, shot)
                    sheet.update(reference_camera=name, requested_camera=cam)
                    if profile.startswith("Blender"):
                        sheet["blender"] = dict(
                            profile=profile, scene=scene, camera=name, eye=eye, frame=tick,
                            time_us=round(tick*1000000/60), width=1920, height=1080,
                            crop=[0, 0, 1920, 1080], projection="Perspective",
                            pixel_aspect=1, shift_x=0, shift_y=0,
                            seed=0 if profile == "BlenderEevee" else plan.get("seed", 1126),
                            **{k: cam[k] for k in ("near_m", "far_m", "sensor_mm", "lens", "exposure_ev")})
                    emit(folder + "/sheet.json", sheet)
                    jobs.append(dict(folder=folder, staged=scene_path, control=control, tick=tick, eye=eye,
                                     scene=scene, profile=profile, setup=plan["setup"],
                                     edits=[e for e in plan["edits"] if e["tick"] <= tick],
                                     mono_only=eye != "Mono" and not profile.startswith("Blender"),
                                     display_only=not profile.startswith("Blender")))
    emit("jobs.json", dict(revision=revision, package=hashes, jobs=jobs))
    if check:
        require({p for p in root.rglob("*") if p.is_file()} == expected, "unexpected staging files")
    print(len(jobs), "jobs,", len({j["staged"] for j in jobs}), "camera copies,",
          sum(j["mono_only"] for j in jobs), "unsupported stereo shots")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("package", type=Path)
    cli.add_argument("revision")
    cli.add_argument("gallery", type=Path)
    cli.add_argument("root", type=Path)
    cli.add_argument("--check", action="store_true")
    stage(**vars(cli.parse_args()))
