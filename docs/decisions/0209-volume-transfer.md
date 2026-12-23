# 0209: Optional Volume Group snapshots

- **Status:** accepted under round 1011, 2026-12-22
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05

## Decision

Keep ADR 0203 collision independent. A peer opts in with a top-level numeric vg of 1 on its existing client greeting. Keep UTF-8 JSON lines within 511 bytes for the greeting and 1 MiB for each update, excluding LF. Omission, malformed offers and other versions retain legacy behavior. A delayed offer requires a current snapshot. No acknowledgement is available. Report queued and unsupported states separately from actual gameplay.

## Example stream

```json
{"t":"client","vg":1,"ac":{"versions":[2],"mode":"native","features":["trigger"],"parts":65535,"vertices":64,"triangles":124}}
{"t":"vg1","op":"set","group":"12","seq":"7","index":0,"count":1,"name":"Hall","enabled":true,"priority":0,"weight":1,"distance":0,"transition":0,"mask":4294967295,"actors":true,"cameras":true,"listeners":true,"color":[1,0,0,1],"profiles":["42"],"effects":[{"id":"42","label":"Hall","purpose":"audio","version":1,"key":"hall","fields":{"gain":{"type":"number","value":0.5}}}],"members":[{"id":"31","owner":"4","part":"6","source":"42","enabled":true,"shape":"part"},{"id":"32","owner":"5","part":"0","source":"51","enabled":true,"shape":"all"}]}
{"t":"vg1","op":"remove","group":"12","seq":"8"}
{"t":"vg1","op":"unavailable","group":"12","seq":"9"}
```

AC2 snapshots precede dependent sets. Each member addresses a scene object by owner. Shape part selects one trigger and all selects every trigger of that owner. Require a matching AC2 source revision and installed trigger geometry before enabling behavior. Reject solids, missing dependencies and mismatches. Invalidate dependent behavior on owner change until verified. Resolve shared member IDs consistently across groups.

An owner-local analytic member can replace a reference in the members array.

```json
{"id":"33","owner":"5","part":"0","source":"51","enabled":true,"shape":"box","local":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1],"half":[1,2,3]}
```

Box half extents and convex hull vertices use metres. For convex use shape convex and replace half with vertices, an array of at least four XYZ arrays. Apply the column-major affine local matrix in native Blendity space and convert axes once at the receiver. Analytic members need a resolved owner, never synthesize solid collision. Preserve source provenance when known. Reject unsupported geometry.

## Validation and lifecycle

- Require the fields and types shown. IDs and sequences are canonical positive decimal uint64 strings. Part is "0" except for shape part. Analytic source "0" denotes unknown. No duplicate keys, member IDs within a group, profile keys or effect IDs. Check finite values and the model and catalog constraints.
- Profiles lists ordered string references. Each effect carries an enabled profile after overrides, identified by its decimal profile ID in profiles. Field tags bool, int, number and string select JSON boolean, signed 32-bit integer, finite double and string. Purpose, version and key require an explicitly supported local binding. Unknown, disabled, missing or unbound effects stay inert. Never execute text or replace user assets. Mask is uint32, color and weight are in [0,1], distance in metres and transition in seconds.
- One sequence per group per connection, strictly increasing across transactions including retirement. Cache the high-water mark even on interruption. Cancel prior behavior on a newer transaction. Require indices from zero through count minus one, identical metadata and consecutive chunks per group. Append members in order. Limit each group to 256 chunks, 16 MiB total and 65535 members. Only a single chunk may have no members. An unrepresentable group sends unavailable.
- Stage until complete. Discard partial data on gaps, duplication, inconsistency, timeout or disconnect. Ignore stale sequences. The native WireReceiver handles one already routed group. Its caller handles stream loss, dependency checks, expiry and cancellation. A rejected or pending transaction never publishes an output. Remove means deleted, unavailable means unresolved or unsupported. Either retires only that group's behavior. Disabled or empty sets stay inactive. Preserve independent groups, AC2 and local bindings.
- Reset stream state on reconnect or scene reset. Restore occupancy without replaying one-shot effects. Offline persistence requires explicit complete snapshots. Membership edits never alter saved 1.2.3 data by themselves.

## Consequences

Repeated metadata costs bandwidth but allows validation before commit. Profiles and individual members must fit a line. A receipt alone cannot establish engine support. Native round 1011 covers framing, typed data and transaction assembly. Sender and bridge checks belong to rounds 1041–1050.
