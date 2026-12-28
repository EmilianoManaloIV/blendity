# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate URP native diagnostic evidence without manufacturing a LookCapture lock."""
import array
import hashlib
import json
import math
import re
import sys

import gallery_camera
from visual import number, label, require

EXTRA = ("reference.exr", "image.linear.json", "image.linear.rgb")


def exact(a, b, reason):
    # JSON true must never satisfy a numeric schema or a timestamp.
    require(json.dumps(a, sort_keys=True, allow_nan=False) ==
            json.dumps(b, sort_keys=True, allow_nan=False), reason)


def close(value, expected, name):
    # Float32 engine transforms versus the double precision gallery request.
    require(number(value) and math.isclose(value, expected, rel_tol=2e-6, abs_tol=2e-6), name)


def basis(cam):
    pitch, yaw, _ = map(math.radians, cam["euler"])
    cx, sx = math.cos(pitch), math.sin(pitch)
    cy, sy = math.cos(yaw), math.sin(yaw)
    return [[cy, 0, -sy], [sx*sy, cx, sx*cy], [cx*sy, -sx, cx*cy]]


def unity_camera(info, cam):
    require(info["physical"] is False and info["orthographic"] is False, "Unity projection")
    for key, expected in (("near", cam["near_m"]), ("far", cam["far_m"]),
                          ("verticalFov", cam["vertical_fov_deg"]), ("aspect", 16/9)):
        close(info[key], expected, "Unity " + key)
    for axis in "xy":
        close(info["shift"][axis], 0, "Unity shift")
        require(number(info["sensor"][axis]) and info["sensor"][axis] > 0, "Unity sensor")
    require(number(info["focalLength"]) and info["focalLength"] > 0, "Unity focal length")
    right, up, forward = basis(cam)
    view = [right, up, [-v for v in forward]]
    for row in view:
        row.append(-sum(v*p for v, p in zip(row, cam["position"])))
    view.append([0, 0, 0, 1])
    scale = 1/math.tan(math.radians(cam["vertical_fov_deg"])/2)
    n, f = cam["near_m"], cam["far_m"]
    projection = [[scale*9/16, 0, 0, 0], [0, scale, 0, 0],
                  [0, 0, (f+n)/(n-f), 2*f*n/(n-f)], [0, 0, -1, 0]]
    for key, matrix in (("worldToCamera", view), ("projection", projection)):
        require(len(info[key]) == 16, key)
        for i, row in enumerate(matrix):
            for j, value in enumerate(row):
                close(info[key][f"e{i}{j}"], value, key)


def unity(folder, pair, verify):
    data = verify.read(folder / "image.linear.json")
    files = pair["files"]
    expected = dict(schema=1, image="image.linear.rgb", sha256=files["image.linear.rgb"],
                    displaySha256=files["image.png"], displayMetadataSha256=files["image.png.json"],
                    stage="URP post disabled", encoding="RGB32F_LE", origin="top-left",
                    colorSpace="Linear Rec709", targetFormat="R32G32B32A32_SFloat", locked=False)
    require(set(data) == {*expected, "display", "linear"}, "Unity evidence keys")
    for key, value in expected.items():
        exact(data[key], value, "Unity " + key)
    info = verify.read(folder / "image.png.json")
    unity_info(info, pair["native_camera"])
    exact(data["display"]["camera"], info, "display observation")
    exact(data["linear"]["camera"], dict(info, image=data["image"], output="Scene Linear"),
          "linear observation")
    for key in ("display", "linear"):
        obs = data[key]
        unity_pass(obs, info)
    # CaptureLinear binds each descriptor to its target. Only the linear target is repeated.
    require(data["display"]["passFormat"] in ("R8G8B8A8_SRGB", "B8G8R8A8_SRGB"),
            "Unity display pass format")
    exact(data["linear"]["passFormat"], data["targetFormat"], "Unity linear pass format")
    for key in ("frame", "renderedFrame", "timeSeconds", "volumeStack", "volumePostExposure"):
        exact(data["display"][key], data["linear"][key], "Unity " + key)
    return data


def unity_info(info, camera_name):
    require(set(info) == {"profile", "build", "hardware", "scene", "camera", "quality",
                          "colorSpace", "image", "output", "width", "height", "orthographic",
                          "physical", "near", "far", "verticalFov", "orthoSize", "focalLength",
                          "aspect", "sensor", "shift", "projection", "worldToCamera", "pending"}
            and label(info["pending"]) and number(info["orthoSize"]) and info["orthoSize"] > 0
            and type(info["width"]) is int and type(info["height"]) is int, "Unity observation")
    require(info["colorSpace"] == "Linear" and info["profile"] == "UnityUrp"
            and info["camera"] == camera_name and label(info["scene"])
            and info["build"].startswith("6000."), "Unity source")


def unity_pass(obs, info):
    require(set(obs) == {"camera", "frame", "renderedFrame", "timeSeconds", "postProcessing",
                         "hdr", "renderScale", "msaa", "antialiasing", "passFormat",
                         "nonJitteredProjection", "volumeStack", "volumePostExposure"},
            "Unity pass keys")
    require(obs["postProcessing"] is False and obs["hdr"] is True
            and number(obs["renderScale"]) and obs["renderScale"] == 1
            and type(obs["msaa"]) is int and obs["msaa"] == 1
            and obs["antialiasing"] == "None", "Unity pass controls")
    exact(obs["nonJitteredProjection"], info["projection"], "Unity jitter")
    require(label(obs["volumeStack"]) and number(obs["volumePostExposure"]), "Unity volume")
    require(all(type(obs[k]) is int and obs[k] >= 0 for k in ("frame", "renderedFrame"))
            and number(obs["timeSeconds"]) and obs["timeSeconds"] >= 0, "Unity clock")


def source_camera(info, cam):
    require(set(info) == {"id", "projection", "physical", "near_m", "far_m", "vertical_fov_deg",
                          "view_matrix", "projection_matrix", "lens_mm", "sensor_width_mm",
                          "sensor_height_mm", "sensor_fit", "shift_x", "shift_y"}, "source camera keys")
    require(re.fullmatch("[1-9][0-9]*", info["id"]) and info["projection"] == "Perspective"
            and info["physical"] is False and all(info[k] is None for k in
            ("lens_mm", "sensor_width_mm", "sensor_height_mm", "sensor_fit")), "source camera")
    for key in ("near_m", "far_m", "vertical_fov_deg"):
        close(info[key], cam[key], key)
    for key in ("shift_x", "shift_y"):
        close(info[key], 0, key)
    # Blendity Mat4 is column-major with +Z forward and depth in [0,1].
    rows = basis(cam)
    view = [v for column in zip(*rows) for v in (*column, 0)]
    view.extend(-sum(x*y for x, y in zip(row, cam["position"])) for row in rows)
    scale = 1/math.tan(math.radians(cam["vertical_fov_deg"])/2)
    n, f = cam["near_m"], cam["far_m"]
    projection = [scale*9/16, 0, 0, 0, 0, scale, 0, 0, 0, 0, f/(f-n), 1, 0, 0, -n*f/(f-n), 0]
    for key, matrix in (("view_matrix", view + [1]), ("projection_matrix", projection)):
        require(isinstance(info[key], list) and len(info[key]) == 16, key)
        for value, expected in zip(info[key], matrix):
            close(value, expected, key)


def source(folder, files, cam, verify):
    stamp = verify.read(folder / "reference.json")
    require(re.fullmatch("[0-9a-f]{32}", stamp["run"]) and all(
        re.fullmatch(verify.SHA, stamp[k]) for k in ("staged", "binary")), "source stamp")
    marker = "BLENDITY_REFERENCE_V1 "
    lines = (folder / "reference.log").read_text(encoding="utf8").splitlines()
    records = [json.loads(line[len(marker):], object_pairs_hook=verify.unique)
               for line in lines if line.startswith(marker)]
    return reference_records(records, stamp["run"], files, cam)


def reference_records(records, run, files, cam, *, centered=False):
    require(len(records) == 2, "expected two completed reference saves")
    for record, output, fmt, name in zip(records, ("Display", "Linear"), ("PNG8", "EXR-half"),
                                         ("reference.png", "reference.exr")):
        exact([record.pop(k) for k in ("output", "format", "sha256")],
              [output, fmt, files[name]], "reference file")
    data = records[0]
    exact(data, records[1], "reference job changed")
    expected = dict(version=1, run=run, profile="Blendity", width=1920, height=1080,
                    eye="Mono", origin="top-left", transparent=False, playing=False,
                    view="Standard", filtered=False, filters=[])
    require(set(data) == {*expected, "job", "play_time_s", "animation_frame", "exposure_ev",
                          "camera", "sampling"}, "reference keys")
    for k, value in expected.items():
        exact(data[k], value, "reference " + k)
    require(type(data["job"]) is int and data["job"] > 0 and number(data["play_time_s"])
            and data["play_time_s"] >= 0 and number(data["animation_frame"])
            and data["animation_frame"] >= 0, "reference clock or job")
    require(number(data["exposure_ev"]) and data["exposure_ev"] == cam["exposure_ev"],
            "reference exposure")
    source_camera(data["camera"], cam)
    sampling = data["sampling"]
    fixed = dict(engine="Path", device="CPU", width=1920, height=1080, denoise="off",
                 seed=None, seed_rule="pcg_hash(pixel*9781+sample*6271+1)", jitter="pcg-xy")
    if centered:
        fixed.update(seed=1, jitter="center", algorithm="path-center", samples=1, target=1,
                     guiding_updates=0)
    require(set(sampling) == {*fixed, "backend", "samples", "target", "max_bounces",
                              "guiding_updates", "clamp_indirect", "aperture_radius_m",
                              "focus_distance_m"}, "sampling keys")
    for k, value in fixed.items():
        exact(sampling[k], value, "sampling " + k)
    require(sampling["backend"] == "Embree" and all(type(sampling[k]) is int and sampling[k] >= 0
            for k in ("samples", "target", "max_bounces", "guiding_updates"))
            and sampling["samples"] == sampling["target"] > 0
            and all(number(sampling[k]) and sampling[k] >= 0 for k in
                    ("clamp_indirect", "aperture_radius_m", "focus_distance_m"))
            and sampling["aperture_radius_m"] == 0, "source sampling")
    return data


def rgb(path, digest):
    require(path.stat().st_size == 1920*1080*12, "Unity sample size")
    raw = path.read_bytes()
    require(hashlib.sha256(raw).hexdigest() == digest, "Unity linear digest")
    values = array.array("f", raw)
    if sys.byteorder != "little":
        values.byteswap()
    require(all(map(math.isfinite, values)), "nonfinite Unity sample")
    return raw


def ingest(folder, target, pair, plan, record, verify, png, exr):
    require(pair["locked"] is False and pair["route"] in ("native", "imported", "preview"),
            "unsupported Unity lock or route")
    cam = gallery_camera.camera(pair["shot"], plan["camera"])
    exact(pair["requested_camera"], cam, "gallery request")
    unity_camera(record["display"]["camera"], cam)
    files = pair["files"]
    ref = source(folder, files, cam, verify)
    images = {"reference.Linear.rgb": exr(folder / "reference.exr", reference_half=True),
              "destination.Linear.rgb": rgb(folder / "image.linear.rgb", record["sha256"]),
              "reference.Display.rgb": png(folder / "reference.png"),
              "destination.Display.rgb": png(folder / "image.png")}
    decoded = {name: hashlib.sha256(raw).hexdigest() for name, raw in images.items()}
    for side in ("reference", "destination"):
        for output in ("Linear", "Display"):
            entry = pair[side][output]
            expected = dict(version=1, scene=pair["scene"], eye="Mono", output=output,
                            profile="Blendity" if side == "reference" else "UnityUrp",
                            width=1920, height=1080, crop=[0, 0, 1920, 1080],
                            color_space="Rec709" if output == "Linear" else "sRGB")
            if side == "destination" and output == "Display":
                for key in "near_m far_m lens sensor_mm camera hardware build quality projection".split():
                    expected[key] = entry[key]
                close(entry["lens"], cam["lens"], "Unity equivalent lens")
                close(entry["sensor_mm"], cam["sensor_mm"], "Unity equivalent gate")
                require(entry["projection"] == "Perspective", "Unity projection")
            if "image" in entry:
                expected["image"] = decoded[f"{side}.{output}.rgb"]
            exact(entry, expected, "unsupported or inconsistent observation")
    require(all(verify.digest(folder / name) == digest for name, digest in files.items()),
            "capture changed during decode")
    # These are two local Unity render requests. Neither the Unity engine clock nor
    # the source animation cursor proves playback on the gallery clock.
    result = dict(status="blocked", reason="Unverified shared clock, exposure, sampling, filters "
                  "and display transform", files=files, decoded=decoded, reference=ref, unity=record,
                  manifest=verify.digest(folder / "observations.json"))
    target.mkdir(parents=True)
    for name, raw in images.items():
        (target / name).write_bytes(raw)
    (target / "diagnostic.json").write_text(json.dumps(result, allow_nan=False), encoding="utf8")
    return result
