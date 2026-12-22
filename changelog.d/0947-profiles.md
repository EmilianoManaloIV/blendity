## 2026-12-21 (round 947): Compare Auto Collider fitting profiles

**Asked:** Choose a collision budget by object type and retain custom settings.

**Changed (task 0947)**
- Added eight [profile defaults](docs/tasks/0947-profiles.md#choosing-a-profile) with separate limits on missed and excess distance. Summaries show changed values and the original defaults.
- A versioned record preserves the selected profile and effective settings. VRChat Quest sets a low part budget. Hardware performance remains unverified.

**Checked:** Profile tests cover selection, overrides and saved records. See task 0947 for execution status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  Compare [Auto Collider profiles](docs/tasks/0947-profiles.md#choosing-a-profile) by part count and maximum error.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderComponent` (`scene/scene.h`)
| `ProfileSettings`, `encode_profile`, `decode_profile` (`scene/ac123/profiles.h`) | Versioned Auto Collider budgets and overrides in local metres | Compound fit options | task 0947 |
