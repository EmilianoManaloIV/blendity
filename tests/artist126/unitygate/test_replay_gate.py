# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline NUnit replay result checks. Never starts Unity."""
import contextlib
import importlib.util
import io
from pathlib import Path
import re
import tempfile
import unittest
import xml.etree.ElementTree as ET

RUNNER = Path(__file__).resolve().parents[3] / "bridges/unity/run_replay_tests.py"
spec = importlib.util.spec_from_file_location("unity_replay", RUNNER)
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)

ENV = "CapturedEnvironmentReceiptsReflectNativeApplication"
GPU = "RenderedMeshUsesNewLightmapChannelAfterInPlaceUpdate"
OMISSIONS = {
    ENV: "Supply extracted driver captures from environments.py.",
    GPU: "Requires a graphics device and the built-in Standard shader.",
}


class ReplayGate(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "scratch.xml"

    def report(self, ignored=None, missing=None):
        ignored = ignored or {}
        names = runner.REQUIRED_CASES - {missing}
        root = ET.Element("test-run", result="Skipped:Ignored" if ignored else "Passed",
                          total=str(len(names)), passed=str(len(names) - len(ignored)),
                          failed="0", skipped=str(len(ignored)), inconclusive="0")
        for name in sorted(names):
            case = ET.SubElement(root, "test-case", name=name, result="Passed",
                                 fullname="Blendity.LiveLink.Tests.ReplayTests." + name)
            if name in ignored:
                case.attrib.update(result="Skipped", label="Ignored")
                ET.SubElement(ET.SubElement(case, "reason"), "message").text = ignored[name]
        return root

    def check(self, root, expected=False, **kwargs):
        ET.ElementTree(root).write(self.path)
        with contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(runner.replay_passed(self.path, **kwargs), expected)
        return output.getvalue()

    def test_inventory_matches_replay_fixture(self):
        # Cover plain tests, Unity coroutines and single literal TestCase
        # arguments. Fail if any test attribute cannot be accounted for.
        names = []
        for path in (Path(runner.PACKAGE) / "Tests/Editor").rglob("*.cs"):
            source = path.read_text(encoding="utf-8-sig")
            for body in re.findall(r"^    public partial class ReplayTests\s*{(.*?)^    }", source, re.M | re.S):
                start = len(names)
                names.extend(re.findall(r"\[(?:Unity)?Test\]\s*public (?:void|IEnumerator) (\w+)\(", body))
                methods = re.findall(r"((?:\[TestCase\(.*?\)\]\s*)+)public void (\w+)\(", body)
                for attributes, method in methods:
                    for arg in re.findall(r"\[TestCase\((.*?)\)\]", attributes):
                        value = {"true": "True", "false": "False"}.get(arg, arg)
                        names.append(f"{method}({value})")
                self.assertEqual(len(names) - start, body.count("[Test") + body.count("[UnityTest"), path)
        self.assertCountEqual(names, runner.REQUIRED_CASES)

    def test_sdk_is_strict_and_headless_identifies_separate_skips(self):
        self.check(self.report(), True)
        self.check(self.report(), True, headless=True)
        for skips in ({ENV: OMISSIONS[ENV]}, {GPU: OMISSIONS[GPU]}, OMISSIONS):
            self.check(self.report(skips))
            lines = self.check(self.report(skips), True, headless=True).splitlines()
            self.assertCountEqual(lines, [f"scratch.xml headless skip {n} {r}" for n, r in skips.items()])

    def test_wrong_reason_or_unexpected_skip(self):
        for skips in ({GPU: OMISSIONS[ENV]}, {ENV: "other"},
                      {"RecordedSessionLeavesTheScene": OMISSIONS[GPU]}):
            self.check(self.report(skips), headless=True)
        root = self.report(OMISSIONS)
        root.find("./test-case[@name='" + ENV + "']").set("label", "Explicit")
        self.check(root, headless=True)

    def test_filtered_fixture_even_with_matching_totals(self):
        for name in (ENV, GPU, "PendingLightmapKeepsInstalledHdrPageUntilItsMatchingMeshArrives",
                     "ImportedColorPagePreservesLocalDirectionalLighting", "RecordedSessionLeavesTheScene",
                     "BulkAssetsReplaceUntouchedMaterialOnBothSlots", "BulkAssetsKeepLocallyAssignedTexture"):
            self.check(self.report(missing=name), headless=True)

    def test_failed_or_inconsistent_report(self):
        for key, value in (("result", "Failed(Child)"), ("failed", "1"), ("passed", "1"),
                           ("inconclusive", "1"), ("skipped", "0"), ("total", "2"),
                           ("testcasecount", str(len(runner.REQUIRED_CASES) + 1))):
            root = self.report(OMISSIONS)
            root.set(key, value)
            self.check(root, headless=True)
        for result in ("Inconclusive", "Failed"):
            root = self.report(OMISSIONS)
            root[0].set("result", result)
            self.check(root, headless=True)
        root = self.report(OMISSIONS)
        ET.SubElement(root, "test-suite", result="Failed")
        self.check(root, headless=True)

    def test_duplicate_and_wrong_fixture(self):
        root = self.report(OMISSIONS)
        root[1].attrib.update(root[0].attrib)
        self.check(root, headless=True)
        root = self.report(OMISSIONS)
        root.find("./test-case[@name='" + GPU + "']").set("fullname", "Other." + GPU)
        self.check(root, headless=True)

    def test_missing_and_truncated_xml(self):
        self.assertFalse(runner.replay_passed(self.path, headless=True))
        self.path.write_text("<test-run>")
        self.assertFalse(runner.replay_passed(self.path, headless=True))
