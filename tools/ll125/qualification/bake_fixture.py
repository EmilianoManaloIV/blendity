# SPDX-License-Identifier: GPL-2.0-or-later
"""Temporary 1131 evidence for offline tests. No engine observations."""
import hashlib
import os
import runpy
import struct

import qualify as q


def probe(profile, folder):
    if profile.startswith("Unity/"):
        color = ("Color page decoding is unsupported in HDRenderPipelineAsset."
                 if profile == "Unity/HDRP" else "legacy-import")
        return (f"BAKE1131|{profile}|eligible|excluded|{color}|not-tested|"
                "Directional lighting is unverified.|Shadow mask channel assignments are unverified.")
    probes = runpy.run_path(str(q.BAKE_CHECK.with_name("probes.py")))
    for name, data in probes["pairs"]():
        (folder / name).write_bytes(data)
    if profile.startswith("Blender/"):
        return (f"BAKE1131|{profile}|cycles-stage|Missing lightmap UV layer test|preview|"
                "Missing or stale atlas binding" + "|Only color pages supported." * 2)
    if profile.startswith("Godot/"):
        return (f"BAKE1131|{profile}|eligible|Preserve native data.|preview|Invalid or stale binding."
                + "|Request color only." * 2)
    header = struct.pack("<2sIIIIiiHH24x", b"BM", 62, 0, 54, 40, 1, 2, 1, 32)
    (folder / "preview.bmp").write_bytes(header + bytes.fromhex("0000d5ff00bc00ff"))
    native = ("Lumen GI or unknown GI settings." if profile == "Unreal/Lumen"
              else "Eligible for CPU Lightmass preview.")
    replies = ["Specify the current staged map", native,
               "Tone-mapped page (indirect only), no GI applied. Open test.bmp",
               "Stale revisions", "Only RGB pages supported.", "Only RGB pages supported."]
    return "".join(f"Cmd: {cmd}\nLogBlendityBake: {reply}\n"
                   for (_, cmd), reply in zip(probes["commands"](profile), replies))


def frame(path, pixels, frames):
    # Reuse identical test images to keep the full matrix small.
    if pixels in frames:
        os.link(frames[pixels], path)
        return
    frames[pixels] = path
    with path.open("wb") as stream:
        stream.write(b"P6\n1920 1080\n255\n")
        start = stream.tell()
        stream.truncate(start + 6220800)
        for i, pos in enumerate((518880, 519840, 1555680, 1556640)):
            stream.seek(start + 3 * pos)
            stream.write(pixels[i * 3:i * 3 + 3])


def capture(root, revision):
    frames, rows = {}, []
    for profile in q.PROFILE_IDS.values():
        folder = root / profile
        folder.mkdir(parents=True)
        raw = probe(profile, folder).encode()
        (folder / "probe.log").write_bytes(raw)
        for route, choices in q.ROUTES.items():
            path = folder / route
            path.mkdir()
            status = choices[0]
            if (route in ("direction", "mask") or (route == "color" and profile == "Unity/HDRP")
                    or (profile == "Unreal/Lumen" and route in ("native", "partial"))):
                status = "refused"
            elif route == "color" and not profile.startswith("Unity/"):
                status = "preview"
            elif route == "partial":
                status = "native"
            rows.append(write_row(path, profile, route, status, raw, frames))
    return dict(revision=revision, kind="capture", rows=rows)


def write_row(path, profile, route, status, raw, frames):
    before, after, observed = q.BAKE["expected"](route, status)
    row = dict(profile=profile, route=route, status=status, observed=observed,
               probe_sha256=hashlib.sha256(raw).hexdigest(), fixture_sha256="c"*64,
               receiver_version="1.2.5", hardware="cpu", camera="room", command="test",
               project_copy="scratch", offline_restart=True)
    if status == "refused":
        row.update(warning="unsupported", fallback="keep")
        (path / "attempt.log").write_bytes(b"unsupported")
    for phase in ("before", "after", "offline"):
        pixels = q.BAKE["pixels"](before if phase == "before" else after)
        (path / f"{phase}.ppm").write_bytes(q.BAKE["HEADER"] + pixels)
        image = path / f"{phase}-frame.ppm"
        image.unlink(missing_ok=True)  # Never overwrite a shared frame.
        frame(image, pixels, frames)
        for asset in ("native", "A", "B"):
            changed = phase != "before" and asset == "A" and status in ("imported", "preview", "native")
            (path / f"{phase}-{asset}.bin").write_bytes(f"test {asset} {changed}".encode())
    return row
