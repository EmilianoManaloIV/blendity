# 1426: Unreal lightmap charts for untextured wall copies

- **Status:** in review
- **Authorization:** Hub, isolated 6692e2cc2 after released d3d9 diagnostics
- **Requirements:** R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055. Retain 1408 and downstream 1423 scope checks.
- **Implementation:** assigned Unreal worker
- **PR:** Hub integration, including downstream #556

## Goal
Allow explicit native generation on untextured flat faces without treating zero UV0 as charts. Keep refusals observable and fail closed on loss.

## Scope
Build on copied descriptions only. Preserve material UV0, imported UV2, geometry, collision, immutable files, owner and pair checks. Leave the normal native repacker for usable UV0. No sender changes or automatic saves.

## Likely files
Unreal Private/LinkStaticAssets.cpp and tools/ll125/tests/1426.

## Acceptance criteria
1. Project disconnected triangles or paired face triangles into disjoint padded cells when generation is requested and UV0 is constant. Preserve all 792 triangles in both Wall66 revisions and the original corner associations.
2. Refuse unsupported sharing, folds, degenerate positions, excessive chart demand and lost built triangles or invalid UV2. Never replace supplied channels.
3. Retain copy, refresh and offline proof requirements. Hub to verify native results and #556 paired scope after integration.

## Tests and checks to run
CPU replay of released d3d9 wall GLBs and negative controls, existing static checks, Unreal automation fixture for Hub. No native launches.

## Risks and edge cases
The Unreal capture contains a summary refusal only. Peer captures and the Unreal log support a diagnosis, not proof of the failed triangle. Split-free projection intentionally supports a bounded subset of untextured topology.

## Documentation to update
changelog.d/1426-unreal-wall-charts.md

## Outcome
Released d3d9 supplement/wall/unreal/1.raw records copy refusal before any durable actor. unreal-editor.log at 02:48:32 shows generate classic, successful engine build and degenerate tangent bases. Blender, Godot and Unity GLBs agree on two revisions with no TEXCOORD_0. BlendityLinkProtocol supplies zero UV0 and FillDescription retains it. Unreal repacks the source channel. The summary does not identify the exact failed check or prove the Unreal wire was identical.

Project into UV1 only for a constant single channel in generate mode. Up to 16,384 triangles use cells with a two-texel inset at a minimum resolution of 64, up to 2048. Reject a projected altitude below one texel. Mesh generation runs only in the existing explicit action. Classic builds must keep triangle counts. Reduced Nanite fallback geometry keeps the usual index and chart validation. Counts do not prove triangle identity.

Independent Python geometry oracle plus regression controls passed seven tests on released godot/2.wire. Both revisions have 792 triangles, 1,584 vertices and 396 padded cells at 512. Nine 1100 source checks passed. Hub must run Blendity.LiveLink.StaticAsset, JoinedReceiver, and a fresh 1416 wall copy, refresh and offline proof with both packages. Verify paired and legacy proof on #556. No native runs here.
