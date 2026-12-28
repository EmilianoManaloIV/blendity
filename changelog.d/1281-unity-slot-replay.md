## 2026-12-25 (round 1281): Preserve local Unity edits during bulk material updates

**Asked:** Fix rejected material revisions in active URP replay.

**Fixed (task 1281)**
- Repeated assignments leave verified slots untouched. New assignments check the original serialized material and texture references so Unity can replace an unchanged material while preserving local edits.

**Checked:** Unity 2022.3.22f1 Built-in and URP EditMode each passed 42 cases with zero failures. Both skipped captured environment and rendered lightmap tests. Desktop editor stress does not exercise this receiver.
