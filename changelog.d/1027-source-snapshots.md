## 2026-12-22 (round 1027): Volume source snapshots

**Asked:** Capture selected live rooms and mesh sources for volume generation.

**Added (task 1027)**
- Resolve overlapping selections once. Keep the building as the sensor owner, with the source piece ID and its hierarchy path for tracking edits. Discard stale previews after geometry, placement or door changes.

**Checked:** Four focused cases in vg124_1027 cover nested selection, disabled construction, evaluated geometry, stale previews and invalid inputs. Runtime checks await joined verification.

<!-- docs/ARCHITECTURE.md -->
after: | `blockout::build`, `Piece`, `Settings`
| `vg124::capture_sources`, `vg124::sources_current` | Capture live kernel pieces and evaluated mesh copies on the scene thread. Check revisions before applying a worker result. Retained baked rooms require a separate recovery check. | Task 1027 |
