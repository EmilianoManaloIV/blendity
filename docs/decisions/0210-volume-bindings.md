# 0210: Volume profile bindings

- **Status:** accepted under the approved 1.2.4 plan, round 1012
- **Date:** 2026-12-22
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05

## Context

Several groups can request the same effect while a project owns the actual asset or callback. A scene rename or bridge reconnect must preserve that ownership.

## Decision

Group profile references use the canonical decimal text of a nonzero scene-local profile ID. Store optional enabled state and typed overrides under the group ID and profile reference. Keep missing links for repair. Refuse ambiguous IDs. Resolve defaults, authored values and overrides on a copy when settings change. Priority, distance, time and target selection belong to the group.

Version 1 uses the defaults, units and inclusive ranges in profile_purposes(). Preserve booleans, signed 32-bit integers, finite doubles and UTF-8 strings with explicit tags. Accept up to 64 fields with ASCII identifier names of up to 64 bytes. Strings allow 1024 bytes, labels 256 and local keys 128. Local keys allow ASCII letters, digits, underscores, dots, colons and hyphens. Treat them only as opaque identifiers. Custom fields are inert data. Keep well-formed unknown purposes and versions unsupported until the catalog recognizes them.

Blendity, Unity, Unreal and Godot can request unkeyed post-processing, environment and water state. Blender stores metadata only. A keyed effect or any other purpose stays unbound until the target matches the exact purpose, version, key and effective parameters against local registrations and assets. Never persist or transmit local approval. Catalog readiness alone cannot confirm pipeline support, delivery or execution. Adapters must check actual capabilities and report unsupported effects. Dispatch owns callback lifetime and suppression on restore.

## Consequences

Renaming a label leaves references intact. Resetting a group override reveals the shared value. Changing a default needs a new schema version or a migration. A project can inspect unresolved data without executing code, creating contacts or modifying external assets. Setup includes a profile lookup and a copy per binding. Consumers should cache resolved settings until the catalog, group or local mapping changes.
