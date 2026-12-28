# 1291 Blender project synchronization

- **Status:** in review. Approved for dispatch by Hub under 1.2.6 wiring.json, 005, 020–040, 049–056
- **Requirements:** R-06, R-11, Q-03 through Q-06. ADRs 0055 and 0212.
- **Scope:** bridges/blender/blendity_livelink session, add-on UI, applier and separate synchronization module, bridge README, dedicated tests/artist126/syncblender and changelog.d/1291-blender-sync.md.

## Acceptance
1. Require explicit local scope and a matching live session before negotiated writes. Preserve legacy exact delivery without opt-in. Reject wrong or stale traffic, including after session replacement.
2. Display transient previews outside saved native assets. Clear on cancel, final, disconnect or history change. Route exact geometry through validated native staging with the right owner, UVs and material slots.
3. Match textures and material updates by sender binding and revision. Preserve prior native data on failure and protect local overrides. Fall back to exact delivery for unsupported routes.
4. Reconcile persisted native inventory. Protect missing owners by default with restore and unlink options, support automatic restore and require confirmation plus verified capability for source removal. Never delete user data. Withhold unsafe offers.
5. Limit work in the timer and bound transient data. Exercise focused offline Python session, replay, mismatch and failure cases plus existing bridge suites. No engine, GPU, project, install, broad build or live acceptance in this round. Hub checks joined display, persistence, timing and source authority.

## Outcome
Independent offline test engineer and reviewer completed. Review approved after fixes for rejected inventory, failed shader staging, unscoped handlers, local override and rig protection, generated material retirement and cyclic hierarchy traversal. 18 paired tests plus 74 existing Python tests passed with Blender 5.2 standalone Python. Dispatcher smoke and focused C++ sender header to Python receiver fixture passed. See C:/blab/p126/returns/syncblender.md for coverage limits. No engine or live acceptance. Two-way mode retains protected actions. No reverse deletion authority exists.
