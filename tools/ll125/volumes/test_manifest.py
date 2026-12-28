# SPDX-License-Identifier: GPL-2.0-or-later
"""Check fresh Unity staging without private scenes or native editors."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import sandbox


class UnityManifest(unittest.TestCase):
    def test_volume_project_includes_unity_test_framework_for_nunit(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            stairs = root/"stairs.txt"
            stairs.touch()
            for i in range(len(sandbox.vg.SCENES)):
                (root/f"case{i}-auto.scene").touch()
            # Only the route digest and scene inventory require private inputs.
            base = root/"stage"
            with patch.object(sandbox, "STAIRS", sandbox.sha(stairs)), patch.object(
                    sandbox.vg, "references"):
                sandbox.stage(base, "a"*40, root, stairs)

            unity = base/"Unity"
            version = (unity/"ProjectSettings/ProjectVersion.txt").read_text().strip()
            self.assertEqual(version, "m_EditorVersion: 2022.3.22f1")
            manifest = unity/"Packages/manifest.json"
            dependencies = sandbox.read(manifest)["dependencies"]
            self.assertEqual(dependencies.pop("com.unity.test-framework", None), "1.1.33")
            modules = ("ai animation assetbundle audio imageconversion imgui jsonserialize "
                       "particlesystem physics terrain terrainphysics ui uielements "
                       "unitywebrequest video xr")
            self.assertEqual(dependencies, {"com.unity.modules."+name: "1.0.0"
                                            for name in modules.split()})
            files = sandbox.read(base/"stage.json")["files"]
            self.assertEqual(files[str(manifest.relative_to(base))], sandbox.sha(manifest))
