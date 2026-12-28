# 1148 Unity solid box batching

The owner requests one collider object where useful. Unity 2022.3.22f1 isolated Play Mode runs with 113 aligned solids showed faster creation and consistently cheaper queries with one transform. All 2,048 query comparisons agreed. Simulation time varied by run.

On the Unity v2 receiver, store two or more solid unrotated boxes sharing one layer as native BoxCollider components on the single Colliders object. Preserve IDs and the exact center, size, masks and surface for each. Retain independent holders for triggers, mixed shapes, rotations and different layers. Do not claim manual components. Exercise reload, removal, failed replacements, volume membership and the existing layer regression. Check large-set ownership in the joined volume probe. Keep project lighting and user scenes intact.
