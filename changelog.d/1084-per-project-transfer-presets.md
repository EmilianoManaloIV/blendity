## 2026-12-22 (round 1084): Per-project Live Link transfer presets

**Asked:** Keep transfer preferences separate for each destination project.

**Changed (task 1084, ADR 0055)**
- Added a project-local preset store for category filters, scene or scoped transfers, renderer, quality and CPU, memory and bandwidth limits. A missing preset leaves the existing sync policy in place. The store does not change receiver settings.

- Window > Live Link lets you load a draft, save it to the project or apply it to a ready peer. Choose a hierarchy root, grid cell, current selection or visible renderers for supplemental assets. Legacy sync retains full-scene coverage. Comparison duty, queue and cache memory, and chunk pacing have separate limits.

**Checked:** Isolated test group ll125_1084 prepared for Hub execution. Joined editor and receiver checks pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `bl::ll125::presets::load` and `save` | `src/editor/ll125/ll125_presets.cpp` | Transfer preferences by project root and stable peer ID in .blendity-transfer-v1 (round 1084) |
