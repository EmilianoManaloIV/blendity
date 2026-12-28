## 2026-12-26 (round 1247): Check rendered lighting acceptance evidence

**Asked:** Verify lighting status, applied data, rebuilds and protected bakes across the receiver matrix.

**Added (task 1247)**
- Audit 234 renderer, policy, schedule and connection combinations with matched frames, destination readbacks and retained-bake evidence.
- Track unsupported routes with an observed fallback alongside failed, blocked and missing cases.

**Checked:** The offline CLI enumerated all 234 combinations. Live receiver captures and joined acceptance remain pending.

<!-- tools/README.md -->
after: | `ac123/replay.py`
| `artist126/lightcheck/check.py` | Audit light transfer, local rebuilds and protected bakes against the 1.2.6 matrix (round 1247) | See [lighting acceptance](artist126/lightcheck/README.md) |
