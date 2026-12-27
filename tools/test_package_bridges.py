# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline bridge release checks. Run with python tools/test_package_bridges.py."""
import contextlib
import io
import json
from pathlib import Path
import re
import shutil
from unittest.mock import patch
import tarfile
import tempfile
import unittest
import zipfile

import package_bridges
import unity_meta


VERSION = "1.2.6"  # Bridge release, independent of the application VERSION.
ROOT = Path(package_bridges.BRIDGES)
BLENDER = ROOT / "blender/blendity_livelink"
GODOT = ROOT / "godot/addons/blendity_livelink"
UNITY = ROOT / "unity/com.blendity.livelink"
UNREAL = ROOT / "unreal/BlendityLiveLink"


def sources(folder, prefix=""):
    return {prefix + p.relative_to(folder).as_posix(): p.read_bytes()
            for p in folder.rglob("*") if p.is_file() and p.suffix != ".pyc"
            and not any(s.startswith(".") or s == "__pycache__" for s in p.relative_to(folder).parts)}


class BridgePackages(unittest.TestCase):
    def test_manifests_and_client_reports(self):
        for path in (BLENDER / "blender_manifest.toml", GODOT / "plugin.cfg"):
            self.assertEqual(re.findall(r'^version\s*=\s*"([^"]+)"', path.read_text("utf-8"), re.M), [VERSION], path)
        self.assertIn('"version": ' + str(tuple(map(int, VERSION.split(".")))), (BLENDER / "__init__.py").read_text("utf-8"))
        self.assertEqual(json.loads((UNITY / "package.json").read_bytes())["version"], VERSION)
        unreal = json.loads((UNREAL / "BlendityLiveLink.uplugin").read_bytes())
        self.assertEqual(unreal["VersionName"], VERSION)
        self.assertEqual(unreal["Version"], 6)

        protocol = UNREAL / "Source/BlendityLiveLink"
        for path, symbol in [(BLENDER / "discovery.py", "BRIDGE_VERSION"),
                             (GODOT / "link_discovery.gd", "BRIDGE_VERSION"),
                             (UNITY / "Editor/LiveLinkDiscovery.cs", "BridgeVersion"),
                             (protocol / "Public/BlendityLinkProtocol.h", "kBridgeVersion")]:
            with self.subTest(client=path):
                src = path.read_text("utf-8")
                self.assertIn('"blendity-livelink/1"', src)
                self.assertEqual(re.findall(r'\b' + symbol + r'\s*:?=\s*"([^"]+)"', src), [VERSION])
                if symbol == "kBridgeVersion":
                    src = (protocol / "Private/BlendityLinkProtocol.cpp").read_text("utf-8")
                # Capabilities are negotiated independently of the package version.
                self.assertRegex(src.replace("\\", ""), r'"bridge":\s*(?:""\s*\+\s*)?' + symbol + r'\b')

    def unity_assets(self):
        entries = {}
        for path in UNITY.rglob("*"):
            rel = path.relative_to(UNITY).as_posix()
            if path.suffix == ".meta" or rel == "package.json" or any(s.startswith(".") for s in rel.split("/")):
                continue
            meta = Path(str(path) + ".meta").read_bytes()
            guid, = re.findall(r"^guid: ([0-9a-f]{32})\s*$", meta.decode(), re.M)
            self.assertEqual(guid, unity_meta.guid(rel))
            self.assertNotIn(guid, entries, rel)
            entries[guid] = None
            entries[guid + "/asset.meta"] = meta
            entries[guid + "/pathname"] = ("Assets/BlendityLiveLink/" + rel).encode()
            if path.is_file():
                entries[guid + "/asset"] = path.read_bytes()
        return entries

    def test_archives_match_sources(self):
        unreal = sources(UNREAL, "BlendityLiveLink/")
        unreal["BlendityLiveLink/Resources/livelink_stream.bin"] = (ROOT.parent / "tests/fixtures/livelink_stream.bin").read_bytes()
        expected = {
            f"blendity_livelink-{VERSION}.zip": sources(BLENDER),
            f"blendity_livelink-godot-{VERSION}.zip": sources(GODOT, "addons/blendity_livelink/"),
            f"BlendityLiveLink-unreal-{VERSION}.zip": unreal,
            f"com.blendity.livelink-{VERSION}.tgz": sources(UNITY, "package/"),
            f"BlendityLiveLink-{VERSION}.unitypackage": self.unity_assets(),
        }
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp) / "caf\u00e9"
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(package_bridges.main(["--out", out]), 0)
            self.assertCountEqual((p.name for p in Path(out).iterdir()), expected.keys())
            for name, files in expected.items():
                with self.subTest(archive=name):
                    path = Path(out) / name
                    if path.suffix == ".zip":
                        with zipfile.ZipFile(path) as archive:
                            self.assertCountEqual(archive.namelist(), files.keys())
                            for key, data in files.items():
                                self.assertEqual(archive.read(key), data, key)
                    else:
                        with tarfile.open(path, "r:gz") as archive:
                            self.assertCountEqual(archive.getnames(), files.keys())
                            for item in archive:
                                data = files[item.name]
                                if data is None:
                                    self.assertTrue(item.isdir(), item.name)
                                else:
                                    self.assertTrue(item.isfile(), item.name)
                                    self.assertEqual(archive.extractfile(item).read(), data, item.name)

            first = sources(out)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(package_bridges.main(["--out", out]), 0)
            self.assertEqual(first, sources(out))
            with patch.object(package_bridges, "FIXTURE", out / "absent"), self.assertRaises(FileNotFoundError):
                package_bridges.main(["--out", out])
            self.assertEqual(first, sources(out))

    def test_joined_inventory(self):
        # Omit whole modules as well as companions. A source/archive byte
        # comparison alone would accept both sides missing the same module.
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "bridges"
            for folder in (UNITY, GODOT, BLENDER, UNREAL):
                shutil.copytree(folder, root / folder.relative_to(ROOT))
            absent = (UNITY / "Editor/Photometry.cs.meta", GODOT / "link_skin_follow.gd.uid",
                      GODOT / "capture.gd", GODOT / "capture.gd.uid", BLENDER / "compare_capture.py",
                      UNREAL / "Source/BlendityLiveLink/Private/LinkRender.cpp")
            for path in absent:
                (root / path.relative_to(ROOT)).unlink(missing_ok=True)
            with self.assertRaises(SystemExit) as rejected:
                package_bridges.validate(root, unity_meta, True)
            for path in absent:
                if path.name != "capture.gd.uid":
                    self.assertIn(path.name, str(rejected.exception))

    def test_bad_sources(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "bridges"
            for folder in ("unity/com.blendity.livelink", "godot/addons", "blender/blendity_livelink",
                           "unreal/BlendityLiveLink"):
                shutil.copytree(Path(package_bridges.BRIDGES) / folder, root / folder)
            godot = root / "godot/addons/blendity_livelink"
            descriptor = godot / "plugin.cfg"
            original = descriptor.read_bytes()
            descriptor.write_bytes(original.replace(VERSION.encode(), b"1.2.5"))
            with self.assertRaisesRegex(SystemExit, "manifest versions"):
                package_bridges.validate(root, unity_meta, False)
            descriptor.write_bytes(original)
            for path in (godot / "plugin.cfg", godot / "link_client.gd",
                         root / "unity/com.blendity.livelink/Runtime.meta",
                         root / "blender/blendity_livelink/__init__.py",
                         root / "unreal/BlendityLiveLink/Source/BlendityVolumes/BlendityVolumes.Build.cs"):
                with self.subTest(path=path):
                    data = path.read_bytes()
                    path.unlink()
                    with self.assertRaises(SystemExit):
                        package_bridges.validate(root, unity_meta, False)
                    path.write_bytes(data)


if __name__ == "__main__":
    unittest.main()
