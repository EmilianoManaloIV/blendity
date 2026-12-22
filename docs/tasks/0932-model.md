# 0932: Auto Colliders model and preview contract

- **Status:** in review
- **Authorization:** Owner approved the 0932–0970 implementation plan on 2026-12-21 via Hub dispatch. Scope limited to 0932.
- **Requirements:** R-01, R-02, R-03, R-08, Q-01, Q-03, Q-04, Q-05, Q-06
- **Decisions:** ADR 0196 retained for legacy data. ADR 0202 extends it for versioned parts and explicit moving-body support. Coordinate with proposed ADR 0203.
- **Implementation:** planning task for cross-cutting architecture after approval
- **PR:** pending Hub integration

## Goal

A designer can preview a fit, edit individual parts and apply the whole choice in one Undo step. Every consumer can determine which geometry and settings produced the parts and when using them would be unsafe.

## Scope

0932 owns shared value types, validation, canonical comparisons, transform rules, revision checks, result states and test vectors. The following decisions define model version 2, algorithm revision 1. They freeze the interface for review. 0932 supplies detached validation and transaction predicates. Consumers own application, IO and target behavior.

### Evidence and compatibility

Read-only base C:/blab/p122/rc122/prep at 2e7fbd1a1bdaf3dc6fedb045d6b3fabfd695d345. Follow AGENTS.md, docs/handoff/README.md, CODEX.md compact handoffs and METHOD.md template audit. Reconfirm the base and available numbers before dispatch.

- docs/decisions/0196 compound ownership and src/scene/colliders.h (ColliderPart, ColliderFit, kCompoundLimit) establish owner-local IDs, detached preview and 64 parts. src/scene/scene.h stores CompoundColliderComponent as Parts text separately from ColliderComponent.
- src/scene/colliders.cpp lines 72–146 and 310–466 define valid_part, fingerprint, encode_fit/decode_fit, collider_world_part, eligible and preview/apply. Keep those legacy entry points and acceptance rules. Even a present disabled single blocks competing generation. An enabled Rigidbody excludes the legacy compound. Keep single mesh and convex meanings intact.
- src/scene/physics_jolt.cpp near line 74 and src/editor/livelink.cpp collider_message consume compound_parts. The sender already reflects center X and quaternion Y/Z and emits single shape none with optional parts. Keep model coordinates native. Never pass new records through this primitive-only path or infer deletion from failed validation.
- Leave single and cc1 data unchanged through open/save. On explicit upgrade or accepted edit, migrate all parts atomically, retaining source, options, sampled flag, transforms and IDs. Map manual to manual and locked, inherit physics defaults, start the ID counter at maximum existing ID. Missing historical IDs cannot be recovered. Require a matching evaluated source to stamp new provenance. Preserve original bytes for Undo. A stale record requires explicit refit and manual reconciliation.
- 0952 owns the cc2 encoding. One authoritative version per owner. Reject conflicting records, unknown mandatory fields, tags or shapes as a whole. Preserve opaque bytes within storage bounds for round-trip and recovery, refuse unsafe oversized reads before allocation and prevent destructive resave. Never downgrade on save or use a partial set. Keep documented legacy static triangle fallback visibly separate from generated success. No implicit fallback for incompatible cc2 semantics.

### Model and numeric rules

- Follow src/core/math.h lines 5–9 and Quat. Left-handed +X right, +Y up, +Z forward. One unit equals one metre. Local positions, full lengths, padding and fit errors are in evaluated owner space. Routes, avatar radius, total height, step, drop and margin use world metres. Angles use radians. Evaluate predicates in double, validate again after float storage and target conversion. Reject nonfinite values, absolute coordinates or lengths above 1,000,000 m, and invalid indices before arithmetic. Canonicalize signed zero. Compare identities and discrete options exactly.
- Use 0.000001 m absolute distance tolerance for geometric comparisons and 0.000001 rad for angles. If conversion or sampling uncertainty exceeds that bound, report unknown for affected tests unless conservative bounds prove the result. Use separate explicit nonnegative maximum missed and excess distances supplied by profiles. Require upper error bounds within those limits. No numeric tolerance may consume protected space.
- For a centered passage use residual half-width minus radius minus margin after padding. Above distance tolerance is clear for that cross-section, below negative tolerance blocked, within the band caution for proven contact or unknown if unresolved. Neither grants a route pass. Any proven penetration blocks even inside the band. Exclude intended supporting contact from overhead and lateral tests. Use the worst point over the full sweep. A protected empty volume forbids any solid interior overlap independently of route labels.
- Store center and proper unit rotation (x,y,z,w). Require absolute squared-norm deviation below 0.0001, normalize and choose the first nonzero component in w,x,y,z order positive. Box 0 has full XYZ size each at least 0.002 m. Sphere 1 has radius at least 0.001 m. Capsule 2 has the same radius floor and total Y height strictly greater than twice radius. End centers lie at plus/minus (height/2 minus radius). Omit unused fields in tagged payloads.
- Hull 3 in cc2 only holds 4–64 distinct part-local vertices and 4–124 indexed triangles. Zero-based indices. Require one connected closed convex surface, every vertex used, every edge paired in opposite directions, no collapsed or intersecting faces, positive signed volume and outward cross(b-a,c-a) pointing away from the interior. Refuse uncertain degeneracy. Sort vertices lexicographically, remap indices, cycle each triangle to its smallest index first and sort triangles. Mesh 4 is single-only. Target limits may be stricter.
- Apply local padding in [0,1] m once to fresh generated geometry. Add twice padding to box lengths and capsule height, padding to radii, offset hull support planes outward and intersect again. Store final dimensions. Never repad saved or locked parts. Revalidate limits, error and voids after padding, merging or edits. Refuse a conflict with the offending part and location.
- Transform a point by part rotation then center addition then the complete owner world matrix once. Transform each rotated unit axis by the linear matrix. Require finite affine nonsingular transforms, axis lengths above 0.000001 and absolute normalized pairwise dots below 0.0001 for primitives. Scale box dimensions by corresponding lengths. For sphere and capsule require max/min at most 1.0001, use X for radius and Y for height. Require resulting surface displacement from approximation within distance tolerance. For reflection negate the third normalized primitive axis to recover proper rotation. Bake the full linear map into hull vertices, reverse triangle winding once for negative determinant and revalidate. Reject unsupported shear on primitives. Recheck world limits. Keep original local data immutable.

### Identity, physics and lifecycle

- Key parts by scene instance, persistent GameObject.id and positive unsigned 64-bit local ID. Serialize large IDs losslessly. Persist an owner high-water mark, allocate strictly above it in deterministic source-feature and canonical geometry order, refuse overflow. Preserve IDs through reorder and unique matches. Split and merge retire inputs and allocate fresh IDs. Preserve tombstones for deleted generated features across refit. Keep a session allocation floor across Undo branches, restore original IDs on Redo. Duplicates get a new owner with independent values. Ambiguous or orphaned manual edits, locks or exclusions require resolution before replacement.
- Each part carries manual, locked, trigger, optional stable physics-material asset reference, optional layer index 0–31 and optional unsigned 32-bit collision mask. Absent fields inherit resolved owner/project values. Zero mask means no contacts. Both masks must admit the opposite layer. Unresolved references block use. Triggers report overlap only and contribute neither solid obstruction nor mass. Require explicit support for per-part differences, mixed sensors, hulls and moving bodies. Default static. Moving requires opt-in, compatible enabled body, supported convex solids and validated mass/inertia. Report unsupported per target before installation or transmission.
- Immutable input includes version, owner, request token, evaluated local positions, face offsets, corner indices, stable face provenance where available, modifier settings and dependencies, full transform, prior component and enabled state, body and material settings, locks, exclusions, selected region, protected volumes, required routes, avatar, profile ID/version and overrides, effective options, seed, target capabilities, part/work/byte limits and scene allocation. Own arrays or hold a pinned immutable copy. No mutable scene, editor or SDK references. Require complete evaluation. Validate offsets from zero through corner count, monotonic faces of at least three corners, finite vertices, checked counts and allocation products. Bound new input by declared work and memory caps. Keep cc1 fingerprint limits specific to legacy reads.
- Persist source revision as versioned evaluated geometry fingerprint plus modifier/dependency revision by content, algorithm revision and effective fit options. For the geometry fingerprint use the base fingerprint word order and mixing with checked 32-bit counts for v2, validating new bounds separately. Include face mapping in provenance when referenced. Use canonical ordered values for dependency and option comparisons. Never treat an absent revision as current. Runtime token also binds scene generation, owner incarnation, mesh UID/version, evaluation generation, prior data, transform, resolved settings, constraints, allocation and monotonically increasing request generation. Undo, F9, close, replacement and supersession invalidate pending requests even if values recur. World movement alone revalidates installed local parts and invalidates world diagnostics. Export checks actual exported geometry.
- Cache only detached owner-independent candidates with exact canonical input equality after lookup. Rebind IDs, edits and token per request. Include every influencing field in the key or repeat the dependent stage. No pointer, wall clock or worker ordering in canonical results.
- Output echoes token and source, effective options, ordered complete parts and high-water mark, provenance, protected regions, sample bounds, errors, cost, target support and diagnostics. Separate ready, invalid, unsupported, budgetExceeded, unresolved, stale and cancelled. Only ready carries an installable set of 1 through effective limit (1–64 including locks). Explicit remove is a distinct owner-scoped event. Diagnostic fields include stable code, severity, stage, owner, optional part/face/route, coordinate space and position, observed value, limit, units, uncertainty and repair. Sort by stage, owner, part, feature and code. Keep pass/caution/blocked/unknown observations separate from operation status and actual Play evidence.
- Poll shared request cancellation before each stage, allocation, every 256 work items or fewer including inner loops, and before publication. Report stage and monotonic completed/total work through a detached channel. Release resources on every exit. Cancellation wins until main-thread commit begins. Discard late callbacks. Recheck all tokens and validation together on the main thread before one atomic replacement of the chosen set. Failure leaves previous bytes, history, dirty state and outbound queue untouched. Never publish partial cache entries. Stale installed parts are unavailable even when retained for repair.

## Likely files

Exclusive paths from tasks.csv row 0932 only.

- src/scene/ac123/model.h, src/scene/ac123/model.cpp for values and validation
- src/scene/ac123/api.h, src/scene/ac123/api.cpp and src/scene/colliders.h for shared read, request and result contracts
- tests/ac123/test_model.cpp, docs/decisions/0202-auto-colliders.md, docs/tasks/0932-model.md and changelog.d/0932-model.md

### Consumer handoffs

After approval send the reviewed commit, model and algorithm versions, vectors below, checks and limitations directly to consumers and Hub. Record exact receipts and rerun affected cases after changes.

- 0933 uses the independent thresholds. 0934 retains the legacy baseline. Agree with 0935 on shape tags, reflection, IDs, units, winding and removal before 0960–0965 consume streams. Missing acknowledgement stays unknown.
- 0936–0944 and 0958 own geometry, fit and metrics. 0945–0946 own sweep and navigation. 0947–0951 take settings, matching, cache, cancellation and allocation respectively.
- 0952 takes persistence, 0953 runtime, 0954–0957 and 0959 presentation and transactions. 0966 registers tests and build sources. 0967–0970 consume joined evidence. All those implementations and shared file edits are outside 0932.

## Acceptance criteria

These are model fixtures and expected results. Only the cc1 string is serialized. 0952 and 0935 supply their own byte fixtures from these values.

1. **Legacy.** Owner 42, identity world, no body. Single Collider shape 0, center (1,2,3), size (2,4,6), fit false remains unchanged and blocks generation. Separately use vertices O=(0,0,0), X=(1,0,0), Y=(0,1,0), Z=(0,0,1) in that order, offsets (0,3,6,9,12), corners (0,2,1,0,1,3,0,3,2,1,2,3). Expected base fingerprint 5913101056977467139 calculated from fingerprint above. Read Parts text `cc1 5913101056977467139 32 0 0 1 7 1 0 0.5 0.5 0.5 1 1 1 0 0 0 1 0 0`. Expect manual unit box ID 7. Upgrade preserves center and locks it. Changing X to (2,0,0) makes the original stale.
2. **New records.** Four independent cc2 snapshots of owner 42 with the same tetrahedral source, empty modifier stack, static, revision 1 algorithm, limit 32, padding zero, sampled false, no exclusions or overrides, inherited defaults, automatic unlocked solid, identity rotation and center zero unless specified. Each has one part and high-water equal to its ID. These test representation independently of fit quality.

   | ID | Payload | Expected local result |
   |---|---|---|
   | 8 | Box (2,4,6), center (1,2,3), quaternion (0,0,0.70710678,0.70710678) | Bounds (-1,1,0) to (3,3,6) |
   | 9 | Sphere radius 0.5, trigger true, layer 3, mask 1, resolved material asset floor | Diameter 1, overlap with consenting layer 0 only, no blocking |
   | 10 | Capsule radius 0.25, height 2 | End centers Y = ±0.75 |
   | 9007199254740993 | Hull with the four vertices and triangles above | Volume 1/6 cubic metre, ID exact after round trip |

   Follow an accepted owner 42 snapshot at sequence 11 with remove owner 42 at 12. Replay 11 and duplicate 12. Only generated children of 42 disappear once. Preserve owner 43 and manual scene children. Sequence belongs to transport.
3. **Invalid.** Mutate one field at a time. Unknown cc9 or shape 99 gives unsupported. Duplicate or zero IDs, count 65, truncated cc1, trailing tokens, NaN, infinity, negative padding, zero quaternion, box width 0.001, capsule height 0.5 at radius 0.25, layer 32, inverted hull face and index 4 give invalid. No partial read or deletion. Accept 64 distinct valid parts at limit 64. Refuse a required 65th with budgetExceeded. Exhausted ID counter cannot wrap.
4. **Transforms.** Apply diagonal (-2,3,4) then translation (10,0,0) to fixture 8. Expect center (8,6,12), full dimensions along rotated axes (6,8,24), proper rotation. Refuse the sphere and capsule under this transform. Hull volume becomes 4 cubic metres with outward winding. Reject zero scale and a sheared box. Equivalent quaternion signs give identical canonical values.
5. **Clearance.** Radius 0.30, margin 0.02 and centered widths 0.639, 0.640, 0.641 m give blocked, contact caution and clear cross-section respectively. Padding each jamb 0.001 m blocks the widest. Reject applying that fit to a required passage. Never report clear from missing samples.
6. **Transactions.** Reorder parts, duplicate owner, delete and refit, widen a door while retaining a locked floor, then orphan its face. Verify stable surviving IDs, independent copies, no reuse and unresolved orphan. Compare cold and cached outputs excluding request metadata. Cancel before work, inside a loop and after completion before commit. Race a newer edit, pending evaluation, Undo, F9, project switch and mismatched export mesh. Require zero stale installs. One invalid member blocks the chosen batch. A valid batch creates one Undo entry and Redo restores exact parts.
7. **Compatibility.** Refuse unsupported hull, trigger, material and dynamic targets without silent substitution. Confirm unchanged legacy read and precedence, no regressions in affected tests or stress counts. 0932 tests shared validators and simulated consumers. Actual save, Play, editor and bridge checks remain joined acceptance obligations.

## Tests and checks to run

After dispatch, use BLENDITY_TEST_FILTER="Auto Colliders model" and verify nonzero discovery with 0966. Run affected collider, scene, physics, Live Link, export and editor groups on Windows and Linux, full suite if unbounded, full-library and dependency-free paths, full CI under ADR 0134. Use scratch project and trash. Run stress separately with --only editor, --only curved and --only modifiers_ngon. Compare problem and new overlap counts to the same base. Reserve measurements through Hub. Require independent tests from criteria, read-only review and joined rerun.

## Risks and edge cases

Large translations can erase millimetre gaps. Ambiguous provenance, sampled geometry and engine precision can invalidate clearance. Test open and non-manifold input, tiny and huge coordinates, repeated instances, scene teardown and out-of-order results. Reject unsupported combinations explicitly. The hull caps, numeric thresholds and moving-body policy are recorded in ADR 0202 and this spec. Legacy clients cannot establish cc2 fidelity.

## Documentation to update

Write ADR 0202 alongside 0196 and coordinate 0203. Maintain the numbered task and changelog.d/0932-model.md including the docs/ARCHITECTURE.md section and any applicable user-facing sections per ADR 0123. Leave shared documents to the fold.

## Outcome

Independent test design produced ten Auto Colliders model cases in tests/ac123/test_model.cpp. Standalone arithmetic confirmed the tetrahedral fingerprint and exposed a false shear from float rotation. Use the squared quaternion norm in double precision. Count nested payloads against request caps. Hub retains native execution, combined stress and publication. First independent review requested four corrections. Bound world displacement after float conversion, require passing evidence for explicit constraints including one sweep per requested route, reserve face ID scratch bytes and check cancellation inside hull loops. Added regression cases for the numerical, budget and evidence boundaries. FitResult cost measures relative simulation cost under 0951. Native execution remains pending. Independent reviewer approved corrected tree 7c1c5a4d after changes requested on fd8d9549. No prior reviewer contribution. Changelog fragment validation and staged whitespace checks passed. Hub to record published revision and joined evidence.
