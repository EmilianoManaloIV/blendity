# 1647-decal-workflows
- **Status:** in review
- **Authorization:** Owner requested remaining local decal stress, accessibility and VRChat verification. No PR or upload.
- **Decisions:** ADR 0251 and 0252
## Goal and acceptance
Artist access. Own tests/test_decal_workflows.cpp void run_decal_workflow_tests(). Test real UI events for interior and organic workflows from empty scene via Blockout/modeling, UV, modifiers, sculpt, lighting, decals, save, reopen, shortcuts and keyboard where feasible. Track every gap. No src changes.
## Dependencies and test
Independent files against 1642–45. Hub owns shared files, hardware, builds and deployment. Scratch projects only. Report actual results, repro steps and unresolved gaps.
## Evidence
tests/test_decal_workflows.cpp passed 40 checks on Windows and Linux. Mouse and keyboard events cover an interior with Blockout and a sculpted sphere with Smart UV, subdivision, lighting, placement and reopen. Fixtures supply panels, camera and test image. The Windows chooser separately accepted test.png via the accessible File name field and Enter. The custom editor controls did not expose a comparable Windows accessibility tree. Full screen reader and Hub-to-bake coverage remain open.
