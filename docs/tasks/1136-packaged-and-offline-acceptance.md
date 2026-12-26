# 1136: Packaged and offline acceptance

- **Status:** in review
- **Authorization:** owner approved 1.2.5 plan, Hub brief 1136
- **Requirements:** R-01, R-06, R-07, Q-03 through Q-06
- **Decisions:** ADR 0123, 0134 and proposed 0212 identity contract
- **Implementation:** verification tooling
- **PR:** joined by Hub

## Goal
Verify saved receiver state in two fresh offline processes per target after closing Blendity.

## Scope
- In: isolated Unity player build, Unreal cook/package, Godot export and Blender file reopen via operator commands and receiver observations.
- Out: changing plugins, project settings, old peers, installing or qualifying renderer parity.

## Likely files
- tools/ll125/offline/ runner, test probes and operator instructions

## Acceptance criteria
1. Record revision, fixture, package and process evidence. Require successful packaging for games and two independent launches against unchanged output with sender closed and link disconnected.
2. Compare both observations to pinned per-identity geometry, lighting, materials, LODs, groups and local overrides. Require render evidence, game traversal, collision, trigger and effect observations. Reject unbound actions and startup callbacks. Blender uses preview and metadata only.
3. Reject missing, stale, mismatched, interrupted and failed runs. Keep failure evidence and allow retry in fresh scratch space.

## Tests and checks to run
Run Python subprocess fixtures for all four targets, drift and failure cases, then independent testing and review. Hub owns real engines, joined suites and stress per ADR 0134.

## Risks and edge cases
Synthetic probes cannot establish native behavior. Require operator review of offline isolation, engine logs, traces and frames. Use isolated copies and never edit the source project.

## Documentation to update
Round fragment and tools/ll125/offline/README.md.

## Outcome
Run py -3 -B -m unittest discover -s tools/ll125/offline and py -3 -B tools/dev/changelog.py check.
The synthetic suite covers four command routes, build failure, package mutation, changed overrides,
stale observations, missing output, altered bindings, truncated frames, reconnection, extra callbacks
and fresh retry. Independent review identified weak frame and binding checks. Both now have regressions.
See tools/ll125/offline/README.md for the operator contract. No editor code or undoable change.
Hub still needs instrumented local projects, isolation guards, actual builds and offline launches,
human frame and trace review, joined suites and CI. No native pass inferred from controls.

## Joined integration
Hub approved native test drivers on 48a814e1. Add scratch-only engine probes and packaging
entry points under tools/ll125/offline. Read persisted bridge identities and native resources
directly, capture frames and traces, exercise game physics and local effects and fail closed on
missing instrumentation. Coordinate saved scene inputs with j1130 and receiver owners.
Check probe contracts and failure paths with small CPU tests. Engine compilation, two launches,
actual callback coverage and capture acceptance require Hub slots.

### Joined evidence
See tools/ll125/offline/native/README.md for Unity player, Unreal subsystem, Godot
autoload and Blender background launch instructions. The native plan pins the saved
scene hash and owner map. Comparison uses observed resource names, counts, lighting
descriptors, group records, frames and game visit traces. These checks do not
establish full shader parity or controller traversal. On 48a814e1 the static copy
in LinkStaticAssets.cpp lacks the ID tag required by the cooked inventory.

Five unittest methods passed on Windows including three native data controls.
Independent CPU tests reproduced and verified fixes for unexpected report fields
and lost Blender group members. Read-only source review passed. Joined changelog
validation stops at the preexisting 1096 README fragment. Native compilation,
actual isolated launches, frame review and full 1131 and 1133 checks remain pending.
