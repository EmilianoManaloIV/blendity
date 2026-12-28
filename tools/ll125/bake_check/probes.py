# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate receiver inputs and normalize actual editor preflight logs."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


def pairs():
    for name, flags in (("Room", 0), ("Direction", 1), ("Mask", 2)):
        page = struct.pack("<4s3I4Q6f", b"BAP1", 1, 2, flags, 7 if flags == 2 else 0,
                           0, 0, 0, 2, 0, 0, 0, 1, 0)
        if flags:
            page += struct.pack("<4f", .5, .5 if flags == 1 else 1, 1, 1) * 2
        digest = 14695981039346656037
        for byte in page:
            digest = ((digest ^ byte) * 1099511628211) & 0xffffffffffffffff
        yield name + ".bap", page
        yield name + ".bab", struct.pack("<4s4Q5f", b"BAB1", digest, 11, 12, 13, 16, 1, 1, 0, 0)


def write_pairs(folder):
    folder.mkdir()
    for name, data in pairs():
        (folder / name).write_bytes(data)


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


# Preserve command boundaries. Unreal performs inspection asynchronously.
COMMANDS = (
    ("negative", "Blendity.Bake.Check /Game/BlendityStage/Wrong1131"),
    ("native", "Blendity.Bake.Check /Game/BlendityStage/Room"),
    ("color", "Blendity.Atlas.Inspect Room 11 12 13"),
    ("stale", "Blendity.Atlas.Inspect Room 11 12 14"),
    ("direction", "Blendity.Atlas.Inspect Direction 11 12 13"),
    ("mask", "Blendity.Atlas.Inspect Mask 11 12 13"),
)


def commands(profile):
    tag = {"Unreal/Lumen": "Lumen", "Unreal/Static lighting": "Static",
           "Unreal/Path tracing": "Path"}[profile]
    return ((COMMANDS[0][0], COMMANDS[0][1] + tag), *COMMANDS[1:])


def unreal(log, profile):
    events = []
    for line in log.splitlines():
        match = re.search(r"(Cmd: Blendity\.(?:Bake|Atlas)\..*|LogBlendityBake: .*)$", line)
        if match:
            events.append(match[1].strip())
    require(len(events) == 2 * len(COMMANDS), "expected six isolated Unreal command/response pairs")
    result = {}
    for i, (key, command) in enumerate(commands(profile)):
        require(events[2*i] == "Cmd: " + command, "unexpected command " + events[2*i])
        reply = events[2*i+1]
        require(reply.startswith("LogBlendityBake: "), "missing " + key)
        result[key] = re.sub(r"^LogBlendityBake: (?:Display: |Warning: )?", "", reply)
    require(result["negative"].startswith("Specify the current staged map"), "wrong map accepted")
    require(result["color"].startswith("Tone-mapped page (indirect only), no GI applied. Open ")
            and result["color"].endswith(".bmp"), "no atlas inspection")
    require(result["stale"] == "Stale revisions", "stale revision accepted")
    for key in ("direction", "mask"):
        require(result[key].startswith("Only RGB pages supported."), "unsupported channel " + key)
    if profile == "Unreal/Lumen":
        require(result["native"].startswith("Lumen GI or unknown GI settings."), "expected Lumen refusal")
    elif profile == "Unreal/Static lighting":
        require(result["native"].startswith("Eligible for CPU Lightmass preview."), "ineligible static map")
    else:
        require(result["native"].startswith(("Eligible for CPU Lightmass preview.",
                                            "Precomputed static lighting unavailable",
                                            "Lumen GI or unknown GI settings.")), "unexpected native check")
    return result


def observe(profile, raw):
    log = raw.decode("utf-8-sig")
    engine = profile.split("/")[0]
    if engine == "Unreal":
        return unreal(log, profile)
    hits = [line.split("BAKE1131|", 1)[1].strip().split("|")
            for line in log.splitlines() if "BAKE1131|" in line]
    require(len(hits) == 1 and len(hits[0]) == 7, "expected one complete probe record")
    observed, native, negative, color, stale, direction, mask = hits[0]
    require(observed == profile, "different renderer")
    if engine == "Unity":
        require(native == "eligible" and negative == "excluded" and stale == "not-tested",
                "unexpected Unity eligibility")
        require(color.startswith("Color page decoding is unsupported in HDRenderPipelineAsset.")
                if profile == "Unity/HDRP" else color == "legacy-import", "unexpected pipeline result")
        require(direction.startswith("Directional lighting is unverified.")
                and mask.startswith("Shadow mask channel assignments are unverified."), "optional channels")
    elif engine == "Godot":
        require(native == "eligible" or native.startswith("Use an editor with a supported rendering device"),
                "invalid Godot stage")
        require(negative.startswith("Preserve native data.") and color == "preview"
                and stale.startswith("Invalid or stale binding.") and direction == mask
                and direction.startswith("Request color only."), "Godot guard failure")
    elif engine == "Blender":
        require(native == "cycles-stage" and negative.startswith("Missing lightmap UV layer ")
                and color == "preview" and stale == "Missing or stale atlas binding"
                and direction == mask and direction.startswith("Only color pages supported."),
                "Blender guard failure")
    else:
        raise ValueError("unknown engine")
    return dict(native=native, negative=negative, color=color, stale=stale, direction=direction, mask=mask)


def collect(profile, raw):
    return dict(profile=profile, log_sha256=hashlib.sha256(raw).hexdigest(),
                observations=observe(profile, raw))


def main():
    from check import PROFILES
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--fixtures", type=Path)
    group.add_argument("--profile", choices=PROFILES)
    group.add_argument("--commands", choices=[p for p in PROFILES if p.startswith("Unreal/")])
    parser.add_argument("--log", type=Path)
    args = parser.parse_args()
    if args.fixtures:
        write_pairs(args.fixtures)
    elif args.commands:
        print(*(cmd for _, cmd in commands(args.commands)), sep="\n")
    elif args.log:
        print(json.dumps(collect(args.profile, args.log.read_bytes()), indent=2))
    else:
        parser.error("supply --log")


if __name__ == "__main__":
    main()
