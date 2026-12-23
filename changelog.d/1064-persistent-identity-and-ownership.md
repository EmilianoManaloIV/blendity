## 2026-12-22 (round 1064): Keep Live Link identity separate from names

**Asked:** Preserve independent native overrides when identically named rooms share a mesh or change hierarchy.

**Added (task 1064, ADR 0212)**
- Defined versioned binding and asset keys, owner and revision checks, receiver-local override references and persistent deletion records.

**Checked:** CPU fixture covers duplicate rooms, relinking, replay, deletion and recovery. Joined native runs pending. No geometry stress applies.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `IdentityStore`, `identity_key`, `asset_key` (`scene/ll125/ll125_identity.cpp`) | Persistent Live Link binding revisions, native overrides and tombstones | Scene and placement identifiers | task 1064, ADR 0212 |
