# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for the observer's final save. Godot is never launched."""

from pathlib import Path
import unittest


OBSERVER = (
    Path(__file__).resolve().parents[3]
    / "tools/artist126/hub/four/godot1376/observer.gd"
)


class ObserverSaveTests(unittest.TestCase):
    def control(self, save_ok):
        source = OBSERVER.read_text(encoding="utf-8")
        process = source.split("func _process(_delta: float) -> void:\n", 1)[1]
        process = process.split("\nfunc finish(", 1)[0].rstrip()

        # Anchor the CPU model to the GDScript entry guard and terminal paths.
        self.assertIn("\nvar save_started := false\n", source)
        self.assertTrue(process.startswith("\tif save_started:\n\t\treturn\n"))
        save_tail = [
            line for line in process.splitlines() if not line.lstrip().startswith("#")
        ][-7:]
        self.assertEqual(save_tail, [
            '\tif phase == "saved":',
            "\t\tsave_started = true",
            "\t\tset_process(false)",
            "\t\tif EditorInterface.save_scene() != OK:",
            '\t\t\tfail("Save failed")',
            "\t\t\treturn",
            "\tfinish(phase, report)",
        ])

        request = {"phase": "saved"}
        phases = ["saved"]
        results = {"deleted": "prior observation"}
        calls = []
        outcomes = []
        save_started = False
        processing = True

        def save_scene():
            calls.append("save")
            self.assertFalse(processing)
            tick()  # Simulate a synchronous nested dispatch through the entry guard.
            self.assertEqual(calls, ["save"])
            self.assertEqual(phases, ["saved"])
            self.assertEqual(request, {"phase": "saved"})
            self.assertEqual(results, {"deleted": "prior observation"})
            self.assertEqual(outcomes, [])
            return save_ok

        def tick():
            nonlocal save_started, processing
            if save_started:
                return
            save_started = True
            processing = False
            if not save_scene():
                outcomes.append("Save failed")
                return
            results["saved"] = dict(request)
            request.clear()
            phases.pop(0)
            outcomes.append("finished")

        tick()
        tick()  # A direct dispatch after either outcome cannot retry.
        self.assertEqual(calls, ["save"])
        return request, phases, results, outcomes

    def test_nested_tick_leaves_finalization_to_successful_save(self):
        request, phases, results, outcomes = self.control(save_ok=True)
        self.assertEqual(request, {})
        self.assertEqual(phases, [])
        self.assertEqual(results, {"deleted": "prior observation", "saved": {"phase": "saved"}})
        self.assertEqual(outcomes, ["finished"])

    def test_nested_tick_and_failed_save_leave_evidence_unpublished(self):
        request, phases, results, outcomes = self.control(save_ok=False)
        self.assertEqual(request, {"phase": "saved"})
        self.assertEqual(phases, ["saved"])
        self.assertEqual(results, {"deleted": "prior observation"})
        self.assertEqual(outcomes, ["Save failed"])


if __name__ == "__main__":
    unittest.main()
