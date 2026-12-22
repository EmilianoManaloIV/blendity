# 0964: Unreal Auto Colliders

- **Status:** in review
- **Authorization:** Owner approved 0932 through 0970 on 2026-12-21 in Hub dispatch.
- **Requirements:** R-01, Q-01, Q-03, Q-04
- **Decisions:** ADR 0196, proposed 0202 and 0203
- **Implementation:** project implementer
- **PR:** pending Hub integration

## Goal
Refresh generated static collision in Unreal without closing openings or changing another owner.

## Scope
- In scope are negotiated AC2 static homogeneous simple shapes, convex pieces and component responses.
- Exclude moving bodies, mixed properties, asset mapping, global settings and sender changes.

## Likely files
- bridges/unreal plugin protocol, client, applier, automation tests and README
- changelog.d/0964-unreal.md

## Acceptance criteria
1. Preserve legacy behavior. Convert local dimensions, orientation and convex points once. Verify a rotated shape on a mirrored owner after reconnect.
2. Apply matching object channels and block, ignore and overlap responses. Reject unsupported sets as a unit.
3. Replace and remove only linked owner state. Ignore stale sequences and reset on fresh sync. Keep other meshes intact.
4. Check existing replay for regressions.

## Tests and checks to run
- Isolated script checks and changelog validation. Hub runs Unreal build, replay and physics checks on the joined revision.
- Native modelling stress is unrelated to this receiver.

## Risks and edge cases
Malformed hulls, sequence reuse, shared mesh mutation, negative scale, delayed mesh rebuilds and project collision defaults.

## Documentation to update
Plugin README and changelog fragment with receiver limitations.

## Outcome
Independent replay cases added. Three fixture JSON fragments parsed, whitespace and changelog checks passed. Hub to compile the plugin and run replay and live collision queries. Independent review approved after restoring disconnected settlement and retaining the accepted snapshot during unsupported scale. The added transform-only replay checks suspension and recovery. Script inspection checked the offer and geometry against 11 producer JSON records. Engine execution and CI remain pending.
