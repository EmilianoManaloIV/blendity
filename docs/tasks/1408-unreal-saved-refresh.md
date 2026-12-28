# 1408: Explicit Unreal saved mesh refresh

Status in review. Hub assigned from 5195e8156 after audit5195. R-06, Q-03. No decision changes.

The wall changes geometry and compound collision inside one owner. Add Refresh saved mesh alongside Copy selected mesh. Use the same preview selection and staged Blendity.Mesh.Copy options with a new immutable revision. Require a clean synchronized current level, same saved scene token, exact live editor actor and component, matching owner and asset family, untouched durable mesh and matching transform. Fail closed on missing evidence, ambiguous owners, stale revisions, local changes or unsupported ownership. A weak same-editor record may survive sender reconnect. Never infer ownership from copied tags after reload.

Swap only the mesh reference in an undoable transaction. Leave actor, manual children, transform, overrides and shared old assets intact. Never delete or auto-save the level. Coordinate wall step 1 save and step 3 action with 1405. Test refusal and acceptance on CPU and add disposable editor regression for later Hub execution. Native runs and sealed stages excluded.
1405 returned the probe handoff. Change HubObserve.cpp Wall to choose Refresh saved mesh only at step 3. Keep real actor observations and refusal logging. The existing level save before observation remains required.

## Implementation and evidence

Only copies made from the current receiver mesh and a package written in this editor process qualify. The weak actor and component references survive sender reconnect in the loaded map. A 32-character lowercase workspace identity, owner, folder, key, material paths and build options must match. Copy retains its duplicate refusal. Refresh rejects locked, dirty, ambiguous, reparented, transformed, painted, overridden or baked targets, an altered package and stale revisions. The new immutable package stays available after Undo. Redo restores the newer binding. Undo alone never authorizes a lower revision or a previously saved mesh swap.

For this moved wall, changed receiver positions and a changed AC2 source must both be present. Neither half alone advances the binding. Wait for a settled snapshot. The legacy mesh and collider messages have no common generation stamp for overlapping changes. Checks cover loaded owners only. The bridge does not refresh after level reload, automatically save levels or delete packages.

Portable C++17 identity controls and extracted GLB frames passed with clang++. Both frames decoded through BlendityLinkProtocol. Python checks passed for 1100 static assets (9), Unreal volumes (13), sync proof (11) and changelog. Independent test role provided the editor regression. Review caught fixture body differences, default LOD records, revision reuse between test launches and collision arriving first. Corrected and reviewed for the single update. No hot-path geometry work added beyond tracking weak references on mesh updates. No native runs or stress changes. Hub must build and run Blendity.LiveLink.JoinedReceiver, then the joined 1405 wall probe, saved first-column delta and sender-free offline reload.
