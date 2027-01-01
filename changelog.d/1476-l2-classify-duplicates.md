## 2026-12-28 (round 1476): Identify repeated Live Link mesh deliveries

**Asked:** Preserve intentional instances and manual assets during duplicate cleanup.

**Added (task 1476, ADRs 0212 and 0221)**
- Compare local creation records with observed resource IDs, scoped component and mesh keys, level, revision and delivery. Recommend quarantine only for an unchanged, unused generated extra. Leave uncertain records for review.

**Checked:** Four focused test cases await the combined C2 build and Hub test slots. No geometry changes or stress runs apply.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `link_duplicates::reconcile` (`src/scene/link_duplicates.cpp`) | Native mesh creation and usage evidence with scoped placement and asset keys | Live Link duplicate decisions (round 1476) |
