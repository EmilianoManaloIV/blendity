# 1292: Unreal project synchronization

- **Status:** approved for dispatch
- **Authorization:** Hub wiring.json syncunreal, owner-approved 1.2.6
- **Requirements:** 005, 020–040 and 049–056 receiver integration
- **Decisions:** ADR 0212, existing 125 session and 126 identity contracts
- **Implementation:** syncunreal
- **PR:** Hub integration pending

## Goal
Pair a saved workspace explicitly with an Unreal project. Keep interactive updates separate from saved work and protect local removals.

## Scope
- In: scoped transient mesh and material display, exact replacement, native live ownership and source inventory, protected recovery and supported mode handling.
- Out: modifying baked user assets, purging, reverse source edits, sender, 1282 fixes, launches or deployment.

## Likely files
- bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private, applier hooks and separate sync modules and tests.
- Dedicated standalone CPU tests under bridges/unreal.

## Acceptance criteria
1. Without local pairing preserve legacy exact delivery. Reject wrong scopes, sessions, duplicate keys and stale revisions.
2. Display temporary geometry and pixels only on verified live owners. Preserve exact UVs, slots, physics and bake inputs. Cancel or disconnect drops previews. Failed candidates preserve working data.
3. Bind texture by persistent material, channel, current slot and session key. Reject ambiguity.
4. Reconcile source inventory against transient native instances, protect saved and local work, default to protected handling and never authorize reverse deletion. Fence late traffic after removal.
5. Bound work to events and touched routes, avoid per-frame scene scans. Keep unsupported paths on safe fallback.

## Tests and checks to run
Focused CPU protocol tests, Unreal automation fixtures for Hub, changelog and whitespace checks. Hub owns engine, stress, joined editor and performance runs.

## Risks and edge cases
Session changes, reused aliases, missing actors, edited slots, malformed GLB, incomplete inventories and stale map arrivals.

## Documentation to update
changelog.d/1292-unreal-sync.md with README guidance.

## Outcome
Reviewed for Hub integration. Independent test1292 added the standalone receiver suite. MSVC and Clang C++17 each passed 90 checks in bridges/unreal/tests/ProjectSync126.cpp linked with BlendityLinkProtocol.cpp. Evidence in build/sync/ms.log and clang.log. build/sync/join.cpp used the working sender a126_syncsender.h, identity encoder and ll125 protocol. Eleven interoperability checks passed including the 485-byte offer, map and mesh stages, inventory, delete and restore. Independent review1292 approved after correcting actor scope inheritance, padded UV assertions, local material overrides, empty or mismatched geometry and deferred map replacement at capacity.

Unreal automation Blendity.LiveLink.ProjectSync126 and native compilation remain for Hub with ddadaaa0d. No engine, socket, GPU, stress, render or restart evidence here. Saved/Blendity126 checkpoints transient link metadata synchronously. Large-project latency and crash recovery need evaluation. Only one overlay per actor is visible at a time. Early final maps are bounded to 256 routes and 64 MiB. Two-way requests remain protected locally. No reverse edits, baked asset reconciliation, file recovery or purge authorization.
