## 2026-12-26 (round 1343): Verify bake evidence before release qualification

**Asked:** Prevent reviewed bake claims from overriding receiver refusals.

**Fixed (task 1343)**
- Qualification reruns the 1131 checker on the reviewed capture bundle. Missing raw evidence, inconsistent probe identities and contradicted routes block the bake matrix. Verified refusals require documented exceptions and earn no passes.

**Checked:** Synthetic CPU regression tests only. Joined captures, native checks and release review remain with the Hub.
