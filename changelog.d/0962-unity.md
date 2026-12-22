## 2026-12-21 (round 0962): Static Auto Colliders in Unity

**Asked:** Map compound shapes and physics settings in Unity while preserving manual collision.

**Changed (task 0962, ADR 0196)**
- Unity Live Link accepts versioned static compounds, including convex hulls, triggers, material keys and layer masks. Unsupported replacements retire linked collision for the affected object.

**Checked:** Isolated C# compilation against Unity 2022.3 and 6 assemblies and stream parsing. Licensed import, replay, joined suites and CI pending.

<!-- README -->
after: Unity saves linked meshes under
  Unity Live Link receives static Auto Collider parts with triggers, physics materials and layer masks.
