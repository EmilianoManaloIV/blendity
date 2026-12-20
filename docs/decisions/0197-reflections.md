# 0197: Bound planar reflections separately from baked room probes

- **Status:** accepted through the approved Studio plan
- **Date:** 2026-12-20
- **Requirements:** R-05, R-10

## Context
Baked [room probes](../../src/render/reflection_probe.cpp) capture a fixed origin. They provide roughness filtering and influence volumes, but cannot track a moving character in a mirror. Recursive full resolution viewport copies would make cost unpredictable.

## Decision
Keep probe ownership, stored cubemaps, influence selection and bridge data intact. Bind a planar reflection to a scene object with ordinary component serialization and Undo. Keep requested settings independent from availability. Bound view-dependent work by explicit quality, visibility, resolution and a per-view capture limit. Derive each capture from the current camera. Reject geometry on the wrong side, suppress the reflector and never launch planar rendering inside a capture. Avoid sharing one camera's result with another. Keep captures transient. Unsupported and skipped cases retain ordinary shading.

## Consequences
A planar preview is an approximation for a flat surface. It cannot supply multiple mirror bounces. Probe or ordinary material lighting remains available. CPU viewport, hardware preview, final render and Live Link require separate evidence. See [0874](../tasks/0874-reflections.md).
