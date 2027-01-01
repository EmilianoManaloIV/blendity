## 2026-12-31 (round 1647): Decal artist workflows

**Asked** Test decal workflows under production load and repair failures.

**Checked (task 1647, ADR 0251 and 0252)** tests/test_decal_workflows.cpp passed 40 checks on Windows and Linux. Mouse and keyboard events cover an interior with Blockout and a sculpted sphere with Smart UV, subdivision, lighting, placement and reopen. Fixtures supply panels, camera and test image. The Windows chooser separately accepted test.png via the accessible File name field and Enter. The custom editor controls did not expose a comparable Windows accessibility tree. Full screen reader and Hub-to-bake coverage remain open.
