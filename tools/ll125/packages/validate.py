# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for the four Live Link source packages."""
import ast
import configparser
import json
import posixpath
import re


def require(ok, subject):
    if not ok:
        raise SystemExit(f"Invalid bridge input: {subject}")


def source(path):
    require(path.is_file(), path)
    return path.read_text(encoding="utf-8-sig")


def check_unity(root, meta):
    expected = meta.wanted(str(root))
    for path, text in expected.items():
        require(source(root / path) == text, f"{path} (run tools/unity_meta.py)")
    for path in root.rglob("*.meta"):
        require(str(path) in expected, f"orphan {path}")
    runtime = json.loads(source(root / "Runtime/Blendity.LiveLink.asmdef"))
    editor = json.loads(source(root / "Editor/Blendity.LiveLink.Editor.asmdef"))
    require(runtime["name"] == "Blendity.LiveLink" and not runtime.get("includePlatforms")
            and runtime["name"] in editor["references"] and editor["includePlatforms"] == ["Editor"],
            "Unity runtime/editor assembly boundary")


def check_godot(root, joined):
    paths = {p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()
             and not any(part.startswith(".") for part in p.relative_to(root).parts)}
    ids = set()
    for name in sorted(paths):
        if name.endswith(".uid"):
            uid = source(root / name).strip()
            require(name[:-4] in paths and re.fullmatch("uid://[a-z0-9]+", uid)
                    and uid not in ids, name)
            ids.add(uid)
        if joined and name.endswith((".gd", ".gdshader", ".gdshaderinc")):
            require(name + ".uid" in paths, name + ".uid")
        if name.endswith(".gd"):
            for ref in re.findall(r"""\bpreload\(\s*["']([^"']+)["']""", source(root / name)):
                target = (ref[len("res://addons/blendity_livelink/"):] if ref.startswith("res://addons/blendity_livelink/")
                          else posixpath.join(posixpath.dirname(name), ref))
                require(posixpath.normpath(target) in paths, f"{name} needs {ref}")


def check_unreal(root, descriptor):
    modules = {m["Name"]: m["Type"] for m in descriptor["Modules"]}
    require(modules.get("BlendityVolumes") == "Runtime" and modules.get("BlendityLiveLink") == "Editor",
            "Unreal module types")
    for name in modules:
        folder = root / "Source" / name
        source(folder / (name + ".Build.cs"))
        pattern = r"IMPLEMENT_MODULE\s*\([^,]+,\s*" + re.escape(name) + r"\s*\)"
        require(any(re.search(pattern, source(p)) for p in folder.rglob("*.cpp")), name)


def validate(root, meta, joined):
    unity = root / "unity/com.blendity.livelink"
    unreal = root / "unreal/BlendityLiveLink"
    godot = root / "godot/addons/blendity_livelink"
    blender = root / "blender/blendity_livelink"
    package = json.loads(source(unity / "package.json"))
    descriptor = json.loads(source(unreal / "BlendityLiveLink.uplugin"))
    plugin = configparser.ConfigParser(interpolation=None)
    plugin.read_string(source(godot / "plugin.cfg"))
    manifest = source(blender / "blender_manifest.toml")
    version = package["version"]
    require(package["name"] == meta.NAME and re.fullmatch(r"\d+\.\d+\.\d+", version)
            and descriptor["VersionName"] == version and plugin["plugin"]["version"] == f'"{version}"'
            and re.findall(r'^version\s*=\s*"([^"]+)"', manifest, re.M) == [version], "manifest versions")
    require(plugin["plugin"]["script"] == '"plugin.gd"' and (godot / "plugin.gd").is_file(), "plugin.gd")
    init = source(blender / "__init__.py")
    functions = {n.name for n in ast.parse(init).body if isinstance(n, ast.FunctionDef)}
    require({"register", "unregister"} <= functions, "Blender registration")
    check_unity(unity, meta)
    check_unreal(unreal, descriptor)
    check_godot(godot, joined)
    if joined:
        for path, symbol in [(unity / "Editor/LiveLinkDiscovery.cs", "BridgeVersion"),
                             (godot / "link_discovery.gd", "BRIDGE_VERSION"),
                             (blender / "discovery.py", "BRIDGE_VERSION"),
                             (unreal / "Source/BlendityLiveLink/Public/BlendityLinkProtocol.h", "kBridgeVersion")]:
            require(re.findall(r'\b' + symbol + r'\s*:?=\s*"([^"]+)"', source(path)) == [version], path)
        require('"version": ' + str(tuple(map(int, version.split(".")))) in init, "Blender bl_info")
    return version
