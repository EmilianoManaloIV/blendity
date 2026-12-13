# 0737: Protect shared folders and scene objects

- **Status:** in review
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Named implementer, test engineer and reviewer in sequence.
- **PR:** pending joined verification.

## Goal
Configure inherited permissions for roles and named participants and serve a filtered replica.

## Scope
Stable principals, Hidden/View/Read/Write, host write checks, policy-change fencing, derived per-principal history with filtered dependencies, and recovery of unauthorized offline drafts. View can transmit renderable geometry and host explains retained data.

## Likely files
Own new `src/core/collab_access.*`, `src/core/collab_projection.*` and focused tests. Hub integrates existing peer, wire, scene and editor files. Communicate the authorization and projection contracts before shared integration.

## Acceptance criteria
1. At each resource the closest explicit rule wins and a named rule wins over a role at the same scope. Inherit through scene parents and folder ancestors.
2. Hidden names, records, blobs and dependencies stay out of live sync and late join. View allows rendering while denying source actions. A move validates source and destination. Ambiguous shared geometry uses the strictest dependency policy.
3. Offline conflicts cannot publish unauthorized changes. A narrowed policy invalidates old streams and sessions. Previously downloaded data can be retained.

### First restricted write route

The Hub assigned an in-place transform validator after the filtered display review. The host supplies the current canonical records and authenticated access session. Bind proposals to the current displayed revision. Accept only updates of existing native transform records with matching authoritative and displayed identity, ancestry and before value, and Write access on every touched object and all descendants whose world pose would move with it. Reject detached or aliased objects, stale proposals, batches containing other mutations, invalid or oversized native values, and stale sessions. Validate affected complete candidate scenes with the bounded native peer decoder before returning an edit. The worker applies the validated edit against the same canonical head. Expose one derived access/transform/<scene-id>/<object-uuid> marker for each currently eligible visible transform so the guest can request an appropriate lease. Markers disclose only already visible identities. Use the same eligibility check in the host validator, and always recheck the current authoritative state. Keep rejected offline drafts recoverable.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0737-collab-permissions.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome
The core candidate in `src/core/collab_access.*` and `src/core/collab_projection.*` resolves host-authenticated principal, role and resource paths. A rule or role change invalidates sessions. The host must resolve the complete set of resources affected by each edit, including both move endpoints, from authoritative state before publication.

Each restricted connection starts from a newly identified, parentless replica. Its scene is rebuilt from native admitted input using visible objects and display geometry. Geometry is limited to active, solid, static surfaces with the default material. The filtered scene excludes custom-material and shape-key meshes, bounds-only and wire displays, disabled renderers, authoring layers, loose vertices, unclassified external resources and opaque records. A shared mesh is withheld when any referring object fails these checks. A visible child under a Hidden object uses its local transform in the detached hierarchy. A Hidden scene containing a visible child receives a connection-specific alias and a generic title. Asset and board records require a trusted, dependency-aware codec.

A permitted transform edit may retain its filtered parent. Removing a previously served record or replacing other payloads starts a fresh replica identity and retires old revision lookups. The wire adapter must drop queued and partial messages when a stream becomes unavailable or receives a new replica identity. Previously downloaded revisions and drafts may remain on the participant's computer.

The independent Linux fixture initially caught disclosure of a Hidden scene ID and stale mesh ancestry after the mesh moved into Hidden ownership. Both regression cases remain in `tests/test_collab_access.cpp`. The final twelve-case focused executable passed all 444 checks on Windows (MSVC 19.51, release library build) and WSL Linux (GCC, native scene object bank). Each linked the new implementation and independent tests to the Hub-designated scene baseline. The fixtures encode, filter, decode and inspect renderable indices and scan serialized revisions for withheld values. A subsequent display review caught source geometry on non-rendering and shape-key objects. The regression now checks the projected mesh records for those cases. Four additional cases exercise the scoped transform validator, including a real two-object commit through Project and Store, reopening the scene to measure child world pose, denied edits to non-writable descendants, stale and aliased identities, and mixed proposal rejection. Scratch evidence is in `build/0737-check/windows.log` and `build/0737-check/linux.log` in the assigned worktree. Independent code review approved the corrected core, including the scoped write validator. Joined transport, editor source actions, preservation of offline drafts, stress and CI are Hub checks.

The scoped write entry is `ReplicaProjection::authorize_transforms`. It checks the guest's current derived revision, matches the canonical snapshot, compares transform bytes and both full parent chains, and verifies Write rights across every affected subtree. The operation accepts a batch of up to 128 existing transforms. Each proposed value must be one bounded, native-format transform line. The host validates the complete candidate scenes before returning the authorized edit and must keep its canonical base pinned until publication. A rejected proposal leaves caller-owned output and draft data intact.

The joined Windows and Linux collaboration runs verified a passcode guest receiving only the allowed object, committing its scoped transform, reconnecting after the host removed Write, and returning to its original copy. Filtered file types and structural edits remain withheld until their dependency classifiers and write routes are verified.
