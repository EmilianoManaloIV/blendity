## 2026-12-21 (round 932): Share Auto Colliders geometry and preview checks

**Asked** Keep a fitted set tied to its source through edits, background work and target conversion.

**Added (task 0932, ADR 0202)** A detached model validates owner-local IDs, primitive and convex parts, reflected transforms and legacy migration. Request tokens and cancellation guard the final preview check.

**Checked** Model fixtures cover legacy and new records, malformed geometry and superseded requests. Native execution and joined integration are pending Hub verification.

<!-- docs/ARCHITECTURE.md -->
after: | `blockout_opening_placements()`, `blockout_opening_copies()`
| `ac123::valid_compound()`, `ac123::check_apply()` | `src/scene/ac123/model.cpp`, `src/scene/ac123/api.cpp` | validate detached collision sets and reject outdated previews before installation (round 932, ADR 0202) |
