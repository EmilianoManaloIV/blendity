## 2026-12-21 (round 970): Auto Colliders release checks

**Asked:** Track verification for the integrated 1.2.3 candidate.

**Changed (task 0970)**
- Added a readiness checklist and a validator for independent reviews, platform checks, engine evidence and package hashes.
- Added a fallback to Blender's GitHub mirror for missing colour data. The fetch checks the pinned commit and config before installation.

**Checked:** Offline fixtures passed for primary and mirror fetches, retries and invalid data. Synthetic records exercise the validator. Joined candidate verification remains pending.
