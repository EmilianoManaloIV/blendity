## 2026-12-03 (round 662): Spread opaque Vulkan instance refreshes over held movements

**Asked:** Avoid refreshing all of SideRail's stable instance rows in a single frame while a rig moves.

**Changed (task 0662, ADR 0160)**

- Refresh opaque rows in positional cohorts and keep transparent rows on a shared phase. Each slot accounts for the calls that elapsed since its last valid gather. Keep full rebuilds on invalidation and exact comparison in explicit verify mode.

**Checked:** GPU and editor tests passed on native Windows with Blender libraries and on dependency-free Windows and Ubuntu WSL. Native tests verified four interleaved slots, packed resources beyond 320 draws, dormant-slot recovery, exact pixel parity, and zero stale pictures in explicit verification.

<!-- docs/ARCHITECTURE.md -->
replace: a whole gather within 64 calls
with: refresh phases tracked per slot under ADR 0160

after: | `Editor::InstanceRows`, `instance_item_sum`, `instances_global_key`, `card_ids_gen_`
| `instance_row_refresh_due`, `InstanceRows::last_gather_call` (`editor/gpu_views.cpp`, `editor.h`) | Round 662: opaque rows have positional refresh phases. Rows with see-through work share one phase. Each drawable slot visits the phases crossed since its last valid gather. A gap of at least 64 global draws since that gather rebuilds every row. | ADR 0160 |

<!-- docs/PERFORMANCE.md -->
append:
## Round 662 — refresh kept Vulkan rows in cohorts

Refresh stable opaque rows across held movements. Transparent rows still refresh together to avoid frequent re-sorting and repacking. In 120-movement SideRail runs the peak row count fell from 360 to 75 in IK and 77 in FK. With the optimized weight scan, peak host GPU work fell from 4.38 to 4.08 ms in IK and from 4.32 to 3.95 ms in FK. The joined short replay met all 480 deadlines.
