## 2026-12-22 (round 1132): Cross-renderer capture diagnostics

**Asked:** Identify visual regressions independently across eleven renderer profiles.

**Added (task 1132)** Offline paired image probes and explicit missing evidence for ten scenes, including separate VR eyes.

**Checked:** Synthetic CPU controls only. Engine captures, calibration repeatability, human review and joined stress remain pending.

<!-- tools/README.md -->
append:
### Visual capture diagnostics (round 1132)

Run `py -B tools/ll125/visual/visual.py CAPTURES` to list blockers and measured differences. See [capture preparation](ll125/visual/README.md) before comparing frames.
