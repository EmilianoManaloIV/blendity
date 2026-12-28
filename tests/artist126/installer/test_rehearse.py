# SPDX-License-Identifier: GPL-2.0-or-later
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from tools.artist126.installer import rehearse


TOOL = Path(__file__).resolve().parents[3] / "tools/artist126/installer/rehearse.py"
DESCRIPTORS = {
    "unity": (
        "bridges/unity/com.blendity.livelink/package.json",
        '{{"version":"{version}"}}',
    ),
    "unreal": (
        "bridges/unreal/BlendityLiveLink/BlendityLiveLink.uplugin",
        '{{"VersionName":"{version}"}}',
    ),
    "godot": (
        "bridges/godot/addons/blendity_livelink/plugin.cfg",
        '[plugin]\nversion="{version}"\n',
    ),
    "blender": (
        "bridges/blender/blendity_livelink/blender_manifest.toml",
        'version="{version}"\n',
    ),
}
# Sources declared by Inno Setup and the Windows release job.
RELEASE_FILES = (
    "Blendity.exe", "Blendity-full.exe", "blendity.ico", "LICENSE", "docs/MANUAL.md",
    "embree4.dll", "sycl9.dll", "OpenImageDenoise.dll", "OpenColorIO_2_5.dll",
    "Jolt.dll", "avcodec-62.dll", "aom.dll", "datachannel.dll",
    "licenses/libdatachannel/LICENSE", "licenses/libdatachannel/OpenSSL.txt",
    "datafiles/colormanagement/config.ocio",
    "bridges/unity/com.blendity.livelink/Runtime/Blendity.LiveLink.asmdef",
    "bridges/unity/com.blendity.livelink/Editor/Blendity.LiveLink.Editor.asmdef",
    "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/BlendityLiveLink.Build.cs",
    "bridges/unreal/BlendityLiveLink/Resources/livelink_stream.bin",
    "bridges/godot/addons/blendity_livelink/plugin.gd",
    "bridges/blender/blendity_livelink/__init__.py",
)
RECEIVER_FILES = (
    "bridges/unity/com.blendity.livelink/Runtime/BlendityLink.cs",
    "bridges/unity/com.blendity.livelink/Editor/LiveLinkClient.cs",
    "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLiveLinkModule.cpp",
    "bridges/godot/addons/blendity_livelink/link_client.gd",
    "bridges/blender/blendity_livelink/apply.py",
)
PRIOR_ONLY = "old payload/retained.txt"
CANDIDATE_ONLY = "new payload/résumé.bin"


def write(root, relative, data):
    path = root / relative
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def snapshot(root):
    return {
        path.relative_to(root).as_posix(): None if path.is_dir() else path.read_bytes()
        for path in root.rglob("*")
    }


class InstallerRehearsalTests(unittest.TestCase):
    def setUp(self):
        fixture = tempfile.TemporaryDirectory(prefix="installer-test-")
        self.addCleanup(fixture.cleanup)
        self.root = Path(fixture.name).resolve()
        self.prior = self.root / "1.2.5 install"
        self.candidate = self.root / "1.2.6 révision"
        self.scratch = self.root / "scratch"
        self.scratch.mkdir()
        self.environment = os.environ | dict.fromkeys(("TMPDIR", "TEMP", "TMP"), str(self.scratch))
        for root, version in ((self.prior, "1.2.5"), (self.candidate, "1.2.6")):
            for relative in (*RELEASE_FILES, *RECEIVER_FILES):
                write(root, relative, f"{version} fixture for {relative}\n".encode())
            for relative, template in DESCRIPTORS.values():
                write(root, relative, template.format(version=version).encode())
        write(self.prior, PRIOR_ONLY, b"prior only")
        (self.prior / "old empty directory").mkdir()
        write(self.candidate, CANDIDATE_ONLY, b"\x00\xffcandidate only")
        (self.candidate / "new empty directory").mkdir()

    def run_cli(self, prior=None, candidate=None, environment=None):
        return subprocess.run(
            [sys.executable, "-B", str(TOOL), str(prior or self.prior),
             str(candidate or self.candidate)],
            capture_output=True, text=True, encoding="utf-8", check=False,
            env=(environment or self.environment) | {"PYTHONIOENCODING": "utf-8"}, timeout=30,
        )

    def assert_refusal(self, result, diagnostic):
        self.assertEqual(result.returncode, 1, result.stderr or result.stdout)
        self.assertIn(diagnostic, result.stderr, result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertNotIn("Traceback", result.stderr)
        self.assertEqual(list(self.scratch.iterdir()), [])

    def observe_rehearsal(self):
        original_verify = rehearse.verify
        observations = {"completed": [], "rollbacks": [], "projects": []}

        def verify(root, expected, phase):
            if phase == "Completed upgrade":
                observations["completed"].append(snapshot(root))
            if phase == "Rollback":
                observations["rollbacks"].append(snapshot(root))
            if phase.startswith("Synthetic project"):
                observations["projects"].append(snapshot(root))
            original_verify(root, expected, phase)

        return observations, mock.patch.object(rehearse, "verify", side_effect=verify)

    def test_cli_rehearses_both_outcomes_twice_without_changing_inputs(self):
        before = (snapshot(self.prior), snapshot(self.candidate))
        reports = []
        for _ in range(2):
            result = self.run_cli()
            self.assertEqual(result.returncode, 0, result.stderr)
            reports.append(json.loads(result.stdout))
            self.assertEqual((snapshot(self.prior), snapshot(self.candidate)), before)
            self.assertEqual(list(self.scratch.iterdir()), [])
        first, second = reports
        self.assertEqual(first, second)
        self.assertEqual(first["status"], "match")
        self.assertEqual(first["input_trees"], "match")
        self.assertEqual(first["windows_vm"], "unverified")
        self.assertEqual(first["completed_upgrade"]["upgrade"], "match")
        self.assertEqual(first["interrupted_upgrade"]["upgrade"], "interrupted")
        copied = first["interrupted_upgrade"]["partial_executable_bytes"]
        self.assertGreater(copied, 0)
        self.assertLess(copied, len(before[1]["Blendity.exe"]))
        for case in ("completed_upgrade", "interrupted_upgrade"):
            self.assertEqual(first[case]["rollback"], "match")
            self.assertEqual(first[case]["project"], "match")

    def test_rollback_restores_prior_inventory_and_preserves_project(self):
        before = snapshot(self.prior)
        candidate = snapshot(self.candidate)
        observations, observe = self.observe_rehearsal()
        with observe, mock.patch.object(rehearse.tempfile, "gettempdir", return_value=self.scratch):
            rehearse.rehearse(self.prior, self.candidate)
        self.assertEqual(observations["completed"], [before | candidate])
        self.assertEqual(observations["rollbacks"], [before, before])
        self.assertEqual(len(observations["projects"]), 6)
        project = observations["projects"][0]
        self.assertTrue(any(path.endswith(".scene") and data for path, data in project.items()))
        self.assertEqual(observations["projects"], [project] * 6)
        self.assertEqual((snapshot(self.prior), snapshot(self.candidate)), (before, candidate))
        self.assertEqual(list(self.scratch.iterdir()), [])

    def test_copy_mismatch_refuses_success_and_restores_prior(self):
        before = snapshot(self.prior)
        candidate = snapshot(self.candidate)
        observations, observe = self.observe_rehearsal()
        original_copy = rehearse.shutil.copyfile

        def copy_with_damage(source, destination):
            result = original_copy(source, destination)
            if source == self.candidate / CANDIDATE_ONLY:
                original = destination.read_bytes()
                destination.write_bytes(bytes([original[0] ^ 1]) + original[1:])
            return result

        with (observe,
              mock.patch.object(rehearse.tempfile, "gettempdir", return_value=self.scratch),
              mock.patch.object(rehearse.shutil, "copyfile", side_effect=copy_with_damage)):
            with self.assertRaisesRegex(ValueError, "Completed upgrade mismatch"):
                rehearse.rehearse(self.prior, self.candidate)
        self.assertEqual(observations["rollbacks"], [before])
        self.assertEqual(len(observations["projects"]), 2)
        self.assertEqual(*observations["projects"])
        self.assertEqual((snapshot(self.prior), snapshot(self.candidate)), (before, candidate))
        self.assertEqual(list(self.scratch.iterdir()), [])

    def test_missing_setup_payload_files_are_refused(self):
        for relative in (*RELEASE_FILES, *(item[0] for item in DESCRIPTORS.values())):
            with self.subTest(relative=relative):
                path = self.candidate / relative
                data = path.read_bytes()
                path.unlink()
                try:
                    before = (snapshot(self.prior), snapshot(self.candidate))
                    self.assert_refusal(self.run_cli(), relative)
                    self.assertEqual((snapshot(self.prior), snapshot(self.candidate)), before)
                finally:
                    path.write_bytes(data)

    def test_bridge_receivers_with_missing_entry_code_are_refused(self):
        for relative in RECEIVER_FILES:
            with self.subTest(relative=relative):
                path = self.candidate / relative
                data = path.read_bytes()
                path.unlink()
                try:
                    self.assert_refusal(self.run_cli(), relative)
                finally:
                    path.write_bytes(data)

    def test_empty_runtime_payload_is_refused(self):
        write(self.prior, "datachannel.dll", b"")
        self.assert_refusal(self.run_cli(), "datachannel.dll")

    def test_each_bridge_descriptor_requires_the_version_for_its_tree(self):
        for tree, expected, wrong in (
            (self.prior, "1.2.5", "1.2.6"), (self.candidate, "1.2.6", "1.2.5"),
        ):
            for bridge, (relative, template) in DESCRIPTORS.items():
                with self.subTest(tree=tree.name, bridge=bridge):
                    write(tree, relative, template.format(version=wrong).encode())
                    try:
                        self.assert_refusal(self.run_cli(), f"Expected bridge version {expected}")
                    finally:
                        write(tree, relative, template.format(version=expected).encode())

    def test_malformed_manifest_is_refused(self):
        relative, _ = DESCRIPTORS["unreal"]
        write(self.candidate, relative, b'{"VersionName": 126}')
        self.assert_refusal(self.run_cli(), "unreal")

    def test_shared_or_nested_inputs_are_refused(self):
        self.assert_refusal(self.run_cli(candidate=self.prior), "separate, non-nested")
        nested = self.prior / "candidate"
        nested.mkdir()
        self.assert_refusal(self.run_cli(candidate=nested), "separate, non-nested")

    def test_temporary_directory_inside_an_input_is_refused(self):
        environment = self.environment | {"TMPDIR": str(self.prior)}
        before = (snapshot(self.prior), snapshot(self.candidate))
        self.assert_refusal(self.run_cli(environment=environment), "TMPDIR")
        self.assertEqual((snapshot(self.prior), snapshot(self.candidate)), before)

    def test_linked_file_is_refused_even_when_its_target_has_the_right_bytes(self):
        path = self.candidate / "Blendity.exe"
        outside = self.root / "linked executable"
        path.rename(outside)
        os.link(outside, path)
        self.assert_refusal(self.run_cli(), "Blendity.exe")
        self.assertEqual(path.read_bytes(), outside.read_bytes())

    def test_linked_ancestor_is_refused(self):
        alias = self.root / "alternate parent"
        if os.name == "nt":
            import _winapi

            _winapi.CreateJunction(str(self.root), str(alias))
            self.addCleanup(alias.rmdir)
        else:
            alias.symlink_to(self.root, target_is_directory=True)
            self.addCleanup(alias.unlink)
        self.assert_refusal(self.run_cli(prior=alias / self.prior.name), "alternate parent")


if __name__ == "__main__":
    unittest.main()
