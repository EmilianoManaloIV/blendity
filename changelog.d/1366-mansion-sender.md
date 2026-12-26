## 2026-12-26 (round 1366): Frozen Mansion sender

**Asked:** Capture Mansion before and after the west wall edit on one live Unity connection.

**Added (task 1366)** A headless diagnostic checks the evaluated camera, static scene, retained lightmap, render clock and applied sampling. It saves through the reference renderer and verifies both sides’ original files and receipts through acknowledgement. Ordinary captures and the wire format stay unchanged.

**Checked:** Focused CPU tests cover clock and sampling mismatches, state and connection drift, scratch confinement and receipt reuse. Joined live capture and visual comparison remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `Editor::capture_mansion` (`app/mansion_capture.h`), `editor/ll125/mansion_sender.h` | Headless static Mansion sender coordinates reference saves through local transaction records on one existing Live Link connection | R-05, C-04 | task 1366 |
