## 2026-12-28 (round 1477): Control a linked copy

**Asked:** Keep intentional copies following by default while letting an artist hold one copy or disconnect another.

**Changed (task 1477, ADRs 0221 and 0223)**
- Added Freeze Copy, Resume Following and Unlink Copy Permanently for a selected mesh in Live Link. The panel displays the requested mode. Each setting uses the scoped placement identity.
- Added a mesh binding operation that retains the current geometry on freeze or unlink, reuses a frozen snapshot on retry and resumes with the active mesh. A disconnected placement rejects resume.

**Checked:** Added six-placement, stale binding and settings reload cases in tests/test_link_instances.cpp. Joined builds and native checks await Hub coordination.

<!-- README -->
after: Godot Live Link can replace static compound collision
Live Link lets you request Freeze Copy, Resume Following or Unlink Copy Permanently for the selected mesh (round 1477).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| A shared wall needed to keep its shape while other copies changed. (round 1477) | Choose Freeze Copy in Live Link. Resume Following requests the latest shape. Unlink Copy Permanently keeps the copy separate. |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `link_instances::requested`, `link_instances::apply` (`scene/link_instances.cpp`) | Read the per-placement policy. Detach a private mesh before a shared update or resume with the active mesh while retaining components (round 1477). | ADRs 0221 and 0223 |
