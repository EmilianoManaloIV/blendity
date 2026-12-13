## 2026-12-03 (round 661): Search sparse skin weight groups faster

**Asked:** Keep periodic skin-cache verification within the held-pose frame budget on dense humanoids.

**Changed (task 0661, ADR 0124)**

- Inspect sparse weight groups in blocks after the first weights. Confirm candidates with the existing positive-finite comparison so the active floating-point mode still decides subnormal weights.

**Checked:** The ordinary and explicit verification tests passed on Windows with Blender libraries and on dependency-free Windows and Ubuntu WSL. The animation and editor groups passed in all three configurations.

<!-- docs/ARCHITECTURE.md -->
after: | `edit_epoch::structure()` / `transforms()` / `Moved`
| `has_bound_weight`, `bound_bones` (`scene/skin.cpp`) | Round 661: the skin key uses an unsigned bit screen for sparse weight blocks and the original positive-finite comparison for candidate weights. The cache retains its existing verification schedule. | ADR 0124 |

<!-- docs/PERFORMANCE.md -->
append:
## Round 661 — sparse skin-weight verification

The skin-key membership scan uses a block screen on sparse vertex groups. Cache verification still visits the same groups on the same schedule. Across four 120-movement IK and FK cases on Shinano and SideRail, per-case skin-key p95 fell from 2.25–2.42 ms to 1.07–1.21 ms. The control missed two 16.67 ms deadlines and the optimized scan met all 480. Longer expiry cases are tracked separately.
