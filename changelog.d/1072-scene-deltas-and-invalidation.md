## 2026-12-22 (round 1072): Live Link scene deltas

**Asked:** Separate movement from changes to evaluated resources.

**Changed (task 1072, ADRs 0178 and 0183)**
- Added a sender helper that compares each binding by field, identifies stale lighting and collision work and remembers deleted identities across subsequent updates in the session.

**Checked:** Native group ll125_1072 and joined delivery checks await the Hub build.
