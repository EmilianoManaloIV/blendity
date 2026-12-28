## 2026-12-26 (round 1200): Share Reflection Probe captures over Live Link

**Asked:** Make Reflection Probes easier to create and transfer their influence bounds, settings and compatible captures.

**Changed (task 1200, ADRs 0099 and 0214)**

- Reuse the Reflection Probe creation and refresh actions.
- Transfer the world-space influence box and capture eye separately. Include projection, blending, intensity, importance, resolution, clips, HDR and culling mask.
- Freeze a completed native cube against the bake's original placement and lighting inputs. Send placement with a local recapture signal when the capture is missing, stale or incompatible.

**Checked:** The source and focused fixture compile with Windows Clang in C++17 mode. Joined editor, transport, receiver and rendering checks are pending.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
Live Link can send a Reflection Probe's box and compatible native cube, and signal when the destination needs a recapture (round 1200).

<!-- docs/USABILITY.md -->
after: | A Unity scene's reflection probes showed a room lit a little differently from its lightmaps
| A linked Reflection Probe needs the room's influence bounds and a capture that matches the scene. (round 1200) | Transfer the world-space box and settings, then use the destination lighting policy when a local recapture is needed. |

<!-- docs/ARCHITECTURE.md -->
after: | `LightProbeGroupComponent`, `probe_volume_from_points`
| `begin_reflection_capture`, `finish_reflection_capture`, `reflection_probe_transfer` (`editor/artist126/probes/a126_probes_1200.cpp`) | Round 1200 binds complete native cubes to the originating placement and scene lighting key and numbers placement and capture with the destination revision. | Live Link probe body v1 |
