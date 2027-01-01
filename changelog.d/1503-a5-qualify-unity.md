## 2026-12-28 (round 1503): Unity reference capture and project replay

**Asked:** Check a disposable Unity project and a copy of Sample Residence for UV alignment, saved lighting, prefab preservation and unsolicited VRChat components.

**Changed (task 1503, ADR 0211)**
- The paired Unity receiver checks exported PNG dimensions before decoding. It can capture saved native placements, transforms, mesh geometry and filter metadata for the reference receiver. Omission alone gives no deletion authority.
- The qualification runner stages the interrupted wall transfer, nested room prefab and SDK fixtures. It requires a fresh work directory and checks the results of both projects separately.

- The paired client answers bounded reference polls and forgets pending data on disconnect. The recorded replay allows deferred SDK setup to finish before closing the scene.

**Checked:** Four offline runner tests passed. Initial fresh replay passed 53 tests with two skips. The house copy passed 51 with three skips and one delayed UdonSharp exception. After the replay fix all five targeted house tests passed, including socket reconnect and atlas reload. The full headless repeat passed 56 of 58 cases in each project, with two expected skips and zero failures. It covered missing and installed Light Volumes, manual SDK ownership, and corrupted atlas rejection.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `LiveLinkApplier.PollReferences`, `NativeReferences.Capture` (Unity Editor) | Paired native mesh observations with full placement matrices. Treat the inventory as partial. | Unity GlobalObjectId and MeshFilter | task 1503 |
