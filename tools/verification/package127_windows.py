# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the reviewed Windows pair in fresh scratch. Requires a Hub build and GPU slot."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from artist126.installer.rehearse import REQUIRED_FILES, inventory, verify_bridge_versions
from dev.bench_render_0629 import check_png
from vg124.install.rehearse import expected_files, files_under, hashes, require_file

VERSION = "1.2.7"
FULL = "Blendity-full.exe"
LITE = "Blendity.exe"


def copy_checked(files, target):
    expected = hashes(files)
    target.mkdir()
    for name, source in files.items():
        dest = target / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, dest)
    check_files(target, expected)
    return expected


def check_files(root, expected):
    actual = inventory(root).files
    if actual != expected:
        changed = sorted(k for k in actual.keys() | expected.keys() if actual.get(k) != expected.get(k))
        raise ValueError(f"Unexpected file list or SHA-256 in {root}: {changed}")


def isolated_env(work):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("BLENDITY_", "_BLENDITY_"))}
    for key, folder in (("USERPROFILE", "home"), ("HOME", "home"), ("APPDATA", "roaming"),
                        ("LOCALAPPDATA", "local"), ("BLENDITY_PREFS_DIR", "prefs"),
                        ("BLENDITY_PROJECT", "project"), ("BLENDITY_TRASH", "trash"),
                        ("BLENDITY_CACHE_DIR", "cache"), ("TEMP", "tmp"), ("TMP", "tmp")):
        path = work / folder
        path.mkdir(parents=True, exist_ok=True)
        env[key] = str(path)
    return env


def launch(work, files, exe):
    work.mkdir()
    app = work / "app"
    expected = copy_checked(files, app)
    env = isolated_env(work)
    system = Path(os.environ["SystemRoot"])
    env["PATH"] = os.pathsep.join(map(str, (system / "System32", system)))
    shot = work / "frame.png"
    args = [str(app / exe), "--headless-screenshot", str(shot), "--size", "1024x768"]
    if exe == LITE:
        args.append("--no-libs")
    subprocess.run(args, cwd=work, env=env, check=True, timeout=180)
    # main.cpp writes the headless canvas using write_png with alpha disabled.
    try:
        check_png(shot, 1024, 768, 3)
    except zlib.error as error:
        raise ValueError(f"Invalid PNG image stream for {exe}") from error
    check_files(app, expected)
    return {"executable": expected[exe], "frame": hashes({"png": shot})["png"]}


def verify_payload(root, pin):
    required = (*REQUIRED_FILES, "licenses/libdatachannel/plog.txt", "shaderc_shared.dll",
                "vcruntime140.dll", "msvcp140.dll")
    result = inventory(root, required).files
    verify_bridge_versions(root, VERSION)
    shaders = files_under(root / "shaders")
    if not shaders:
        raise ValueError("Missing warmed shaders")
    for name, path in shaders.items():
        data = path.read_bytes()
        if (not re.fullmatch(r"gpu_kernel_[0-9a-f]{16}\.spv", name) or len(data) < 20
                or len(data) % 4 or not data.startswith(bytes.fromhex("03022307"))):
            raise ValueError(f"Invalid SPIR-V shader {name}")
    for exe, flavor in ((FULL, "full"), (LITE, "lite")):
        data = (root / exe).read_bytes()
        if not data.startswith(b"MZ") or (VERSION + "\0").encode() not in data or tag(pin, flavor) + b"\0" not in data:
            raise ValueError(f"Wrong build identity for {exe}")
    return result


def tag(pin, flavor):
    return f"local127_{flavor}_{pin}".encode("ascii")


def build(source, args, flavor):
    env = isolated_env(args.work / (flavor + "-state"))
    for key in ("CL", "_CL_", "LINK", "_LINK_"):
        env.pop(key, None)
    env.update(BLENDITY_BUILD=tag(args.pin, flavor).decode(), BLENDITY_NO_WARM="1")
    if flavor == "full":
        env.update(BLENDITY_LIBDIR=str(args.libs), BLENDITY_RTC_ROOT=str(args.rtc),
                   BLENDITY_OUT=r"dist\windows\Blendity-full.exe")
    else:
        env["BLENDITY_NO_LIBS"] = "1"
    log = args.work / (flavor + ".log")
    with log.open("xb") as stream:
        subprocess.run(["cmd.exe", "/d", "/c", "build.bat", "release", "app"], cwd=source,
                       env=env, stdout=stream, stderr=subprocess.STDOUT, check=True)
    dist = source / "dist/windows"
    if flavor == "full":
        # build.bat tolerates a failed warmup. This distribution needs the complete set.
        subprocess.run([dist / FULL, "--warm-shaders", dist / "shaders"], cwd=dist,
                       env=env, check=True, timeout=600)
    return dist


def package_bridges(source, work):
    env = isolated_env(work / "package-state")
    for script, *args in (("tools/test_package_bridges.py",),
                          ("tools/package_bridges.py", "--joined", "--out", work / "archives"),
                          ("packaging/make_icon.py", work / "icons")):
        subprocess.run([sys.executable, "-B", script, *args], cwd=source, env=env, check=True)
    archives = inventory(work / "archives").files
    expected = {f"blendity_livelink-{VERSION}.zip", f"blendity_livelink-godot-{VERSION}.zip",
                f"BlendityLiveLink-unreal-{VERSION}.zip", f"com.blendity.livelink-{VERSION}.tgz",
                f"BlendityLiveLink-{VERSION}.unitypackage"}
    if archives.keys() != expected:
        raise ValueError("Expected five versioned bridge packages")
    return archives


def reviewed_sources(args):
    # Q5 supplies the evidence gate and the exact list and digest it reviewed.
    from review127 import audit, files, snapshot

    review = audit(ROOT, args.pin, args.review)
    if review["gaps"]:
        raise ValueError(f"Incomplete Q5 review: {review['gaps']}")
    names = files(ROOT)
    inputs = {name: require_file(ROOT / name) for name in names}
    if any(name.lower().startswith(("dist/", "build/")) for name in names):
        raise ValueError("Build products in source snapshot")
    args.work.mkdir()
    for flavor in ("full", "lite"):
        dest = args.work / flavor
        copy_checked(inputs, dest)
        if snapshot(dest, names) != review["candidate"]:
            raise ValueError(f"{flavor} snapshot changed since Q5")
    return review["candidate"]


def assemble(args):
    candidate = reviewed_sources(args)
    work = args.work
    source = work / "full"
    archives = package_bridges(source, work)
    # build.bat takes OCIO from the sibling Blender checkout.
    ocio = work / "blender/release/datafiles/colormanagement"
    ocio.parent.mkdir(parents=True)
    require_file(args.ocio / "config.ocio")
    colors = copy_checked(files_under(args.ocio), ocio)
    dist = build(source, args, "full")
    check_files(dist / "datafiles/colormanagement", colors)
    lite = build(work / "lite", args, "lite")
    shutil.copyfile(require_file(lite / LITE), dist / LITE)
    inputs = expected_files(dist, source, work / "icons", "full")
    inputs.update({"docs/guides/" + k: v for k, v in files_under(source / "docs/guides").items()})
    target = work / "windows"
    files = copy_checked(inputs, target)
    if verify_payload(target, args.pin) != files:
        raise ValueError("Payload changed before launch")
    full_files = {name: target / name for name in files if name != LITE}
    launches = {FULL: launch(work / "run-full", full_files, FULL),
                LITE: launch(work / "run-lite", {LITE: target / LITE}, LITE)}
    for exe, result in launches.items():
        if result["executable"] != files[exe]:
            raise ValueError(f"Launch used a different {exe}")
    check_files(target, files)
    check_files(work / "archives", archives)
    result = dict(source=args.pin, candidate=candidate, version=VERSION, files=files,
                  archives=archives, launches=launches)
    receipt = work / "pending.json"
    receipt.write_text(json.dumps(result, sort_keys=True, indent=2) + "\n", encoding="utf-8")
    receipt.rename(work / "verified.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pin", help="full Q5 Git commit or tree ID")
    parser.add_argument("work", type=Path, help="new short scratch path outside the repository")
    for option in ("review", "libs", "rtc", "ocio"):
        parser.add_argument("--" + option, type=Path, required=True)
    args = parser.parse_args()
    args.work = args.work.resolve()
    if os.name != "nt" or args.work.is_relative_to(ROOT) or args.work.exists():
        parser.error("Use Windows and a new scratch folder outside the source tree")
    for key in ("review", "libs", "rtc", "ocio"):
        setattr(args, key, getattr(args, key).resolve(strict=True))
    require_file(args.libs / "tbb/lib/tbb12.lib")
    require_file(args.rtc / "bin/datachannel.dll")
    assemble(args)


if __name__ == "__main__":
    main()
