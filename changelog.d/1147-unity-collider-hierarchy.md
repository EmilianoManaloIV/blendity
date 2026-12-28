## 2026-12-22 (round 1147): Group Live Link colliders in Unity

**Asked** Keep individual primitive shapes inside one Colliders child on each source object.

**Changed (task 1147)**
- Unity organizes linked collision under each object's Colliders transform, preserving per-shape rotations, trigger behavior and manual children.

**Checked** Unity 2022.3.22f1 replay coverage and a live 113-box Blockout transfer with a bound lightmap.
