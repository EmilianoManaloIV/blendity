## 2026-12-20 (round 888): Keep curved edits from leaving zero-area faces

**Asked:** Isolate curved modeling failures and classify Push/Pull overlaps.

**Changed (task 0888)**
- Stop a recess border before its wall pinches shut, remove quads collapsed by welding opposite corners and join retraced bevel arcs.
- Record each Push/Pull overlap by input, selection, distance, scale and contact, with skipped checks counted separately.

**Checked:** 3441 joined Windows checks passed. The full curved workload dropped from six problems to zero across 5032 operations and from 67 to 66 overlap cases. The same 394 Push/Pull overlaps remain. Joined benchmarks remain open.
