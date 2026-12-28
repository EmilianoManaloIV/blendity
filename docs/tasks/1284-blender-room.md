# 1284: Blender room acceptance

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan 097, Hub wiring.json roomblender assignment.
- **Requirements:** R-01, R-06, Q-03 through Q-06 as in task 1163.
- **Decisions:** ADR 0123 for documentation. Existing transport and editor APIs suffice.
- **Implementation:** Assigned integration worker, sequential independent test and review.
- **PR:** Pending Hub integration.

## Goal

Give the Hub a reproducible native check for the same Office Ceiling room across missing texture, reconnect and stair deletion.

## Scope

Include the Blender receiver and isolated CLI using task 1157 and the task 1163 sender. Exclude product changes, rendering comparisons, other receivers and live trials here.

## Likely files

`tools/artist126/hub/room_blender/` runner, Blender script, checks, negative tests and instructions.

## Acceptance criteria

1. Require a fresh directory, verified generated source, isolated sender copy and one clean Blender process. Use product Live Link with two PID-checked sender requests. Reject stale or incomplete evidence.
2. Read native Blender objects by owner, verify room and ramp geometry, UV layers, polygon material bindings and shared wall maps. Observe absent ceiling albedo followed by correct decoded pixels on both rooms.
3. Require the actual staircase before deletion, then its removal and editable stair geometry retirement with no surviving helpers. Preserve the baked stairs and unrelated surfaces. Reject missed phases or disconnect before deletion.
4. Provide exact CLI and offline rejection tests. Only a witnessed native run counts toward acceptance.

## Tests and checks to run

Run focused Python unittest discovery, syntax and whitespace checks. Hub owns reserved native trials and joined verification. No product stress workload changes.

## Risks and edge cases

Partial syncs, stale or duplicate owners, wrong maps with identical filenames, invalid UVs, orphan helpers and timing races must fail closed.

## Documentation to update

Local README and `changelog.d/1284-blender-room.md` including a tools guide entry.

## Outcome

Candidate on base `1a0c4dd0bddefbe1247dad2f38f706d129a78430` reuses task 1163 `smoke.send` and Blender `LINK.connect`, `LINK.tick`, `Applier.on_mesh` and `mesh_assets.owned_data`. See [trial instructions](../../tools/artist126/hub/room_blender/README.md). Windows `py -B -m unittest discover -s tools/artist126/hub/room_blender -v` passed twelve offline controls with task 1157 generation. Hub native transfer, joined builds and CI pending.

Independent review identified double encoding, duplicated wall maps and incomplete owner coverage. The repair follows [Blender 4.5 rna_Image_pixels_get](https://github.com/blender/blender/blob/v4.5.0/source/blender/makesrna/intern/rna_image.cc#L591-L612) for byte-backed images, checks requested and shared texture keys per `Link::Impl::texture_key` and pins task 1157 `scene_records` parents. Three additional controls cover these findings.
