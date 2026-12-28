# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline workflow checks. Run with Python, PyYAML and Bash."""
import os
from pathlib import Path
import subprocess
import unittest

import yaml


WORKFLOW = Path(__file__).resolve().parents[1] / ".github/workflows/build.yml"
JOBS = yaml.safe_load(WORKFLOW.read_text(encoding="utf-8"))["jobs"]
BUILD = JOBS["macos-build"]
STEPS = BUILD["steps"]
GATE = JOBS["macos"]


class MacOSCapacity(unittest.TestCase):
    def test_one_runner_and_one_package(self):
        runners = [name for name, job in JOBS.items() if job["runs-on"].startswith("macos")]
        self.assertEqual(runners, ["macos-build"])
        self.assertEqual(BUILD["runs-on"], "macos-15")
        self.assertEqual(BUILD["if"], "needs.changes.outputs.build == 'true'")
        self.assertEqual(STEPS[0]["with"]["path"], "mac-build")
        package = next(step for step in STEPS if step.get("id") == "package")
        self.assertEqual(package["with"]["name"], "blendity-macos")
        self.assertNotIn("GITHUB_ENV", str(STEPS))
        self.assertNotIn("BLENDITY_RTC_ROOT", str(BUILD.get("env", {})))
        scripts = "\n".join(step.get("run", "") for step in STEPS)
        for command in ("./build.sh release all", "zip -r Blendity-macos.zip Blendity.app",
                        "--headless-screenshot screenshot-macos.png"):
            self.assertEqual(scripts.count(command), 1)
        uploads = [step["with"]["name"] for step in STEPS
                   if step.get("uses") == "actions/upload-artifact@v4"]
        self.assertEqual(uploads, ["blendity-macos", "screenshot-macos", "stress-results-macos"])

    def test_each_suite_starts_from_the_package_even_after_unit_failure(self):
        for suite in ("unit", "stress"):
            with self.subTest(suite=suite):
                index = next(i for i, step in enumerate(STEPS) if step.get("id") == suite)
                checkout, download, run = STEPS[index-2:index+1]
                path = f"mac-{suite}"
                self.assertEqual(checkout["uses"], "actions/checkout@v4")
                self.assertEqual(checkout["with"]["path"], path)
                self.assertEqual(download["uses"], "actions/download-artifact@v4")
                self.assertEqual(download["with"]["name"], "blendity-macos")
                self.assertEqual(download["with"]["path"], f"{path}/dist/macos")
                self.assertEqual(run["working-directory"], path)
                self.assertEqual(run["shell"], "bash")
                self.assertEqual(BUILD["outputs"][suite], f"${{{{ steps.{suite}.outcome }}}}")
                # An explicit status function suppresses Actions' implicit success() guard.
                previous = "package"
                for step in (checkout, download, run):
                    self.assertEqual(step["if"], f"!cancelled() && steps.{previous}.outcome == 'success'")
                    self.assertFalse(step.get("continue-on-error"))
                    previous = step["id"]

    def test_suite_failure_signals_and_reports(self):
        steps = {step.get("id"): step for step in STEPS}
        unit, stress = steps["unit"], steps["stress"]
        for suite in (unit, stress):
            self.assertIn("status=${PIPESTATUS[0]}", suite["run"])
            self.assertIn("::error::", suite["run"])
            self.assertIn("exit $status", suite["run"])
        self.assertIn("./dist/macos/blendity_tests 2>&1 | tee tests.log", unit["run"])
        self.assertIn("[ ok ] Collaboration sends approved ordered binary messages both ways", unit["run"])
        self.assertIn("status=1", unit["run"])
        self.assertEqual(stress["timeout-minutes"], 20)
        self.assertIn("perl -e 'alarm shift; exec @ARGV' 900 ./dist/macos/blendity_stress "
                      "--quick --out stress/results/ci 2>&1 | tee stress.log", stress["run"])
        perf, upload = STEPS[-2:]
        self.assertIn("--baseline stress/results/ci-macOS.md --annotate", perf["run"])
        self.assertTrue(perf["continue-on-error"])
        self.assertEqual(upload["with"]["path"], "mac-stress/stress/results/ci")
        for step in (perf, upload):
            self.assertEqual(step["if"], "always() && steps.stress_download.outcome == 'success'")

    def test_protected_gate_requires_both_suites_except_for_docs(self):
        self.assertEqual(GATE["needs"], ["changes", "macos-build"])
        self.assertEqual(GATE["if"], "always()")
        gate, = GATE["steps"]
        self.assertEqual(gate["env"], {
            "CHANGES": "${{ needs.changes.result }}",
            "BUILD": "${{ needs.changes.outputs.build }}",
            "PACKAGE_JOB": "${{ needs.macos-build.result }}",
            "UNIT": "${{ needs.macos-build.outputs.unit }}",
            "STRESS": "${{ needs.macos-build.outputs.stress }}",
        })
        bash = "C:/Program Files/Git/bin/bash.exe" if os.name == "nt" else "bash"
        success = dict.fromkeys(gate["env"], "success")
        success["BUILD"] = "true"
        docs = dict(success, BUILD="false", PACKAGE_JOB="skipped", UNIT="", STRESS="")
        cases = [(success, True), (docs, True), (dict(docs, CHANGES="failure"), False),
                 (dict(docs, PACKAGE_JOB="failure"), False), (dict(success, BUILD=""), False)]
        for key in ("CHANGES", "PACKAGE_JOB", "UNIT", "STRESS"):
            for result in ("failure", "skipped", "cancelled", ""):
                cases.append((dict(success, **{key: result}), False))
        for values, expected in cases:
            with self.subTest(values=values):
                result = subprocess.run([bash, "-e", "-c", gate["run"]], env={**os.environ, **values},
                                        capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode == 0, expected, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
