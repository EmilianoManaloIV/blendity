# 1110: Godot light and probe conversion

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub 1110 at 439a18a3
- **Requirements:** R-05 light and HDR conversion, R-11 modes and probes, Q-03 tests, Q-04/Q-06 bounded per-record work. R-06 file formats and R-10 filters unchanged. Q-05 scene transactions belong to receiver.
- **Decisions:** ADR 0123, 0134 and proposed 0214 (1066)
- **Implementation:** implementer
- **PR:** Hub integration

## Goal
Convert tagged lighting to Godot resources with honest approximation warnings.

## Scope
Construct detached native nodes from world frames, then replace managed children in object-local space. The 1107 receiver owns binding, snapshot staging, legacy fallback, scene ownership and undo. Respect explicit local overrides. 1079 owns payload integrity. No renderer changes or automatic bakes.

## Likely files
- bridges/godot/addons/blendity_livelink/lighting.gd and companion UID
- tools/ll125/tests/1110/

## Acceptance criteria
1. Compare a lux sun with a rectangle of known flux. Preserve color, ranges, spot half-angle and shadow strength. Warn on approximations and nonphysical projects.
2. Reject malformed or incompatible values before replacement. Preserve unrelated worlds and accept decoded HDR panorama on a new sky.
3. Reflection boxes request local capture only. Never claim imported samples or silently substitute irradiance.

## Tests and checks to run
CPU fixture checks and independent review. Hub runs isolated Godot scene save/reload, rendering, reconnect, timing, platform and stress gates.

## Risks and edge cases
Renderer differences, stale captures, doubles from already baked direct lighting, untagged peers.

## Documentation to update
changelog.d/1110-godot-light-and-probe-conversion.md

## Outcome
Seven CPU arithmetic cases passed with py -3 tools/ll125/tests/1110/calibration.py.
Godot RD uses intensity divided by 4π for omni and π for spot, or energy times π without physical units (Godot 4.5 servers/rendering/renderer_rd/storage_rd/light_storage.cpp lines 603–609 and 804–817).
Engine, renderer and joined acceptance are pending. HDR needs a session-resolved ImageTexture and an explicitly marked blendity_world node. Unresolved asset zero leaves the legacy sky intact.
