# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline bridge release checks. Run with python tools/test_package_bridges.py."""
import contextlib
import io
import json
from pathlib import Path
import re
import tarfile
import tempfile
import unittest
import zipfile

import package_bridges


VERSION = "1.2.1"  # Bridge release, independent of the application VERSION.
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
        self.assertEqual(json.loads((UNREAL / "BlendityLiveLink.uplugin").read_bytes())["VersionName"], VERSION)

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
                hello, = (line for line in src.replace('\\', '').splitlines() if '"bridge":' in line)
                self.assertRegex(hello, r'"bridge":\s*(?:""\s*\+\s*)?' + symbol + r'\b')
                if symbol == "kBridgeVersion":
                    self.assertNotIn('"caps"', hello)
                else:
                    caps = '["skins","lightmaps"]' if symbol == "BridgeVersion" else '["skins"]'
                    self.assertIn('"caps":' + caps, hello.replace(" ", ""))

    def unity_assets(self):
        entries = {}
        for path in UNITY.rglob("*"):
            rel = path.relative_to(UNITY).as_posix()
            if path.suffix == ".meta" or rel == "package.json" or any(s.startswith(".") for s in rel.split("/")):
                continue
            meta = Path(str(path) + ".meta").read_bytes()
            guid, = re.findall(r"^guid: ([0-9a-f]{32})\s*$", meta.decode(), re.M)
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
        with tempfile.TemporaryDirectory() as out:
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


if __name__ == "__main__":
    unittest.main()
