# 0202: Detached Auto Colliders model

- **Status:** accepted under the approved 0932 plan
- **Date:** 2026-12-21
- **Requirements:** R-01, R-02, R-03, R-08, Q-01, Q-03 through Q-06

## Context

ADR 0196 defines primitive compounds bound to evaluated geometry. A worker can outlive that geometry or its scene. A primitive-only reader cannot represent hulls, per-part physics or moving-body intent.

## Decision

Retain ADR 0196 for legacy reads. Introduce a separate version 2 value model with explicit shape tags, persistent owner-local ID floor, bounded indexed convex hulls, optional physics overrides and explicit moving intent. Require target support before use. Follow the numeric rules and vectors in docs/tasks/0932-model.md. The model owns native local metres and applies the world transform once. Transport owns basis conversion. Fitting owns padding.

Capture detached immutable inputs and compare full request tokens at commit. Producers must advance generation on every relevant state change, including Undo. Persist geometry and dependency provenance independently of transient generation. Only a ready, validated, current result may participate in an atomic installation. Removal is explicit.

## Consequences

Legacy code keeps its own validation and encoding. Persistence and bridges must reject unsupported sets atomically and preserve recovery data. Geometry caches may share immutable candidates but must rebind identity and repeat dependent checks. Model checks alone cannot certify clearance, target support or successful Play.
