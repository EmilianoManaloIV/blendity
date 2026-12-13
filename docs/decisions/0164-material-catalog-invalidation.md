# 0164: Invalidate the loaded material catalog at binding changes

- **Status:** accepted under standing Hub approval
- **Date:** 2026-12-04
- **Requirements:** R-04, Q-07

## Context

The editor runs material-name synchronization during a normal frame. This reads a sorted catalog of already-loaded material assets. The catalog currently reads every path and shared pointer to recompute a signature before deciding whether to return its previous vector. The map is private to Scene IO and its structural changes pass through a small set of load, publication, replacement, retarget, forget and project-reset routes.

The catalog describes the binding between a key and a shared material. The material content can also change in place, including while the catalog membership stays fixed. Name synchronization needs to see those edits in the current frame.

## Decision

Give the material asset library one owner for structural changes. Expose a read-only map of the entries to catalog consumers. The owner marks the catalog dirty when an insertion, removal or replacement changes a visible key or shared binding. A dirty read rebuilds the sorted vector with the current shared identities and clears the flag after the rebuild succeeds. A clean read returns the existing vector.

Keep the existing catalog API and borrowed-reference lifetime. Preserve in-place value editing, per-frame name synchronization, rename and collision handling, loaded versus on-disk scope, project lifecycle, redirect semantics and Unity material refresh behavior. Worker preloads publish their successful bindings through the same main-thread owner.

Paired attribution confirms recurring work and a repeatable reduction on the dense catalog. Verify the mutation routes in Task 0681 on every required platform before publishing. The owner's standing approval applies within the weekly usage limit.

## Consequences

Stable catalog reads can skip the path signature walk. Actual binding changes retain a sorted rebuild. Future structural writers must go through the library owner. Tests must cover no-op and failed operations as well as replacement, directory retargeting, deletion, recreation, scene reopen, and a name-only edit that triggers a move. Include the size and quiet timing controls and record the measured overhead of a real rebuild.

Sources: [Task 0681](../tasks/0681-material-catalog-frame-hashing.md) · [Material asset library](../../src/scene/scene_io.cpp) · [Per-frame name synchronization](../../src/editor/project_window.cpp)
