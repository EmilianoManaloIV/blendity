## 2026-12-31 (round 1692): Retire 2D drawing input

**Asked:** Remove 2D drawing and preserve saved artwork.

**Changed (task 1692, ADR 0255)**

- Removed the sketch and paper commands, drawing shortcuts, wheel sets, hints and the Scene and Game pen overlays. Old preferences skip retired controls and retain modeling bindings.
- Bare draw starts Polyline. An unknown shape or a former pad command leaves the current modeling tool and its settings intact.
- Board and Sequencer pictures use the saved artwork at thumbnail scale.

**Checked:** Reviewed the dispatch and overlay paths. Replaced obsolete authoring tests in test_sketch.cpp and test_input.cpp with checks for old preferences, pen input, command rejection and surviving tools. Kept the research, serialization and edge-path tests. The hub owns build and runtime verification.

**Fixed** Saving a legacy scene keeps artboards even when there are no strokes.

<!-- docs/USABILITY.md -->
after: | Drawing on the Draw tab's Paper drew into the scene
| A mistyped draw command could start a polyline and reset the current stroke. | The console accepts the six modeling shapes and rejects unrecognized names before changing the tool (round 1692). |

<!-- docs/ARCHITECTURE.md -->
after: | `Editor::PadView`, `pad_to_screen`
| `retired_drawing_command` and `Editor::run_console_command` (`editor/editor_commands.cpp`) | The console, custom tools and wheel filter retired 2D commands. Modeling validates the shape before changing tool state (ADR 0255). | - | - (task 1692) |
