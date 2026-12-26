## 2026-12-25 (round 1159): Live Link capability exchange

**Asked:** Show which additional Live Link operations each connected bridge supports before sending changes.

**Changed (task 1159, ADR 0211)**
- Added per-receiver support decisions for geometry, textures, lighting, collision, recovery, materials, HDR, alpha and VRChat Light Volumes.
- Require every feature in an extended request at the exact supported version and verify the active peer, scene and session.

**Checked:** Windows MSVC and Clang each passed 377 focused checks across four synthetic receiver offers, legacy behavior and rejected requests. Joined editor and native receiver verification await the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Live Link lists support for extended operations per bridge (round 1159).

<!-- docs/USABILITY.md -->
after: | Live output, shared edits and Git publication have different destinations.
| An older Live Link bridge may support fewer operations. | Review each receiver's capabilities in Live Link before sending extended edits. Unsupported requests provide a reason (round 1159). |

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382` (`tests/test_livelink.cpp`)
| `capabilities::list`, `capabilities::preflight` (`editor/artist126/capabilities/a126_capabilities_exchange.cpp`) | List versioned receiver capabilities and require the complete request against the active connection | Live Link hello and session binding | Task 1159, ADR 0211 |
