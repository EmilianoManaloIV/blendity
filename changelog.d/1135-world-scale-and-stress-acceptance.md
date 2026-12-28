## 2026-12-23 (round 1135): World scale and stress acceptance

**Asked:** Compare full and scoped Live Link updates and check cleanup over 100 cycles.

**Changed (task 1135, ADR 0056)**
- Added a standalone spatial scheduler probe and per-peer checks for paired world measurements.

**Checked:** Seven synthetic tests and a synthetic four-peer metrics run passed. Joined scheduler and live runs remain pending.

<!-- tools/README.md -->
after: | `ac123/replay.py`
| `ll125/stress/world.py` | [Check world measurements](ll125/stress/README.md) | `py -3 -B tools/ll125/stress/test_world.py` |
