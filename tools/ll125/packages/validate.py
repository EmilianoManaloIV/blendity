# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for the four Live Link source packages."""
import ast
import configparser
import json
import posixpath
import re
from pathlib import Path


def require(ok, subject):
    if not ok:
        raise SystemExit(f"Invalid bridge input: {subject}")


def source(path):
    require(path.is_file(), path)
    return path.read_text(encoding="utf-8-sig")


def check_joined_inventory(unity, unreal, godot, blender, metadata, resources):
    """A missing optional handler silently disables a feature at runtime.

    Check independently of the source walk so losing a module and its companion
    together fails the release. Report all owners' missing inputs in one pass.
    """
    editor = unity / "Editor"
    private = unreal / "Source/BlendityLiveLink/Private"
    required = {
        editor: ("NativeBake.cs", "Photometry.cs", "RenderProfiles.cs", "ReturnEdits.cs", "SurfaceProfiles.cs"),
        unity / "Runtime": ("VolumeAdapters.cs", "VolumeChannels.cs"),
        private: ("BlendityLinkSnapshot.cpp", "LinkBake.cpp", "LinkLighting.cpp",
                  "LinkMaterials.cpp", "LinkRender.cpp", "LinkStaticAssets.cpp"),
        godot: ("mesh_assets.gd", "materials.gd", "lighting.gd", "bake.gd", "atlas_preview.gdshader",
                "render_profile.gd", "capture.gd", "return_edits.gd", "volumes/runtime.gd"),
        blender: ("mesh_assets.py", "surfaces.py", "photometry.py", "lightmaps.py", "native_bake.py",
                  "look.py", "compare_capture.py", "snapshot.py", "vg124.py", "volume_preview.py"),
    }
    missing = [folder / name for folder, names in required.items() for name in names
               if not (folder / name).is_file()]
    missing.extend(Path(path) for path in metadata if not Path(path).is_file())
    missing.extend(godot / (name + ".uid") for name in resources
                   if name.endswith((".gd", ".gdshader", ".gdshaderinc")) and name + ".uid" not in resources)
    require(not missing, "missing joined files\n" + "\n".join(map(str, sorted(missing))))


def check_unity(root, expected):
    for path, text in expected.items():
        require(source(root / path) == text, f"{path} (run tools/unity_meta.py)")
    for path in root.rglob("*.meta"):
        require(str(path) in expected, f"orphan {path}")
    runtime = json.loads(source(root / "Runtime/Blendity.LiveLink.asmdef"))
    editor = json.loads(source(root / "Editor/Blendity.LiveLink.Editor.asmdef"))
    require(runtime["name"] == "Blendity.LiveLink" and not runtime.get("includePlatforms")
            and runtime["name"] in editor["references"] and editor["includePlatforms"] == ["Editor"],
            "Unity runtime/editor assembly boundary")


def godot_resources(root):
    return {p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()
             and not any(part.startswith(".") for part in p.relative_to(root).parts)}


def check_godot(root, paths):
    ids = set()
    for name in sorted(paths):
        if name.endswith(".uid"):
            uid = source(root / name).strip()
            require(name[:-4] in paths and re.fullmatch("uid://[a-z0-9]+", uid)
                    and uid not in ids, name)
            ids.add(uid)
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
    metadata = meta.wanted(str(unity))
    resources = godot_resources(godot)
    if joined:
        check_joined_inventory(unity, unreal, godot, blender, metadata, resources)
    check_unity(unity, metadata)
    check_unreal(unreal, descriptor)
    check_godot(godot, resources)
    if joined:
        for path, symbol in [(unity / "Editor/LiveLinkDiscovery.cs", "BridgeVersion"),
                             (godot / "link_discovery.gd", "BRIDGE_VERSION"),
                             (blender / "discovery.py", "BRIDGE_VERSION"),
                             (unreal / "Source/BlendityLiveLink/Public/BlendityLinkProtocol.h", "kBridgeVersion")]:
            require(re.findall(r'\b' + symbol + r'\s*:?=\s*"([^"]+)"', source(path)) == [version], path)
        require('"version": ' + str(tuple(map(int, version.split(".")))) in init, "Blender bl_info")
    return version
