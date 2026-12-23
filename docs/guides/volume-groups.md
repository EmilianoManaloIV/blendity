# Volume Groups

A group answers “is this actor inside any of these regions?” A solid collider answers “what blocks movement?” Keep the two separate. A door can lead straight into another member of the same group without firing a second Enter.

Copy the three [example scenes](../../examples/vg124/) into the Scenes folder of a new scratch project. Open one copy at a time from the Project window in Blendity 1.2.4. They contain static meshes, Mesh colliders and owner-local sensor boxes. Bring your own player for Play or use the probe without a player. Coordinates below are metres, Y up.

Press **Ctrl+K** or **F3**, search for **Volume Groups** and press Enter. Select a group in the browser. Toggle **Volume Overlay** from the same palette to see the boxes. To jump to a page from the Console, use `volume_groups` followed by `browser`, `manage`, `inspector`, `pick`, `generate` or `trace`. Use `volume_groups close` to close the panel.

## Group rooms in mansion.scene

1. Select **Gallery** (100). A, C and D belong together even though D lives on a second mesh. **Alarm** (101) contains only B, on the same mesh as A and C. The letters identify boxes. Selecting the whole building would include too much.
2. In Edit mode open **Select Volumes**. Pick A and C by their footprints at X = 2 and 10, Z = 2. Open **Manage** and choose **Split** to put that subset into a new group. Check that D remains in Gallery and B stays in Alarm. Undo once to restore the authored grouping. Save a copy and reopen it.
3. Inspect points inside the rooms in order at Y = Z = 2. X = 2, 6, 10 and 18 should give Gallery, Alarm, Gallery and Gallery. Sample X = 14 between the last two to see the gap. Leaving the union ends a visit even when the next room shares its profile. These are independent probes, since the wall beyond B blocks a straight walk.
4. For your own bake, select its owner and open **Generate Volumes From Rooms**. Preview first, inspect the bounds, choose the purpose and grouping, and apply only checked rooms. Cancel if a window, missing roof or merged wall makes the preview ambiguous. A mesh with no room history may need manually placed boxes. The samples already have boxes. Generating again can add overlapping sensors.

## Preview the seam in underwater.scene

Select **Lobby**, open **Volume Trace** and turn on **Probe path**. Set Start and End to go from (−1, 2, 2) to (9, 2, 2). Move through the midpoint. Compare the group weight on either side, then select **Pool** and repeat.

| X | Lobby with a 1 m fade | Pool |
|---|---|---|
| −1 | Outside | Outside |
| 0.5 | Half weight | Outside |
| 3.75, 4, 4.25 | Full weight across the seam | Inside |
| 7.5 | Half weight | Outside |
| 9 | Outside | Outside |

A continuous actor crossing should produce one Lobby Enter and one Lobby Exit. Pool overlaps from X = 2 to 6 with a surface at Y = 3. Raise the probe to Y = 3.5 at X = 4 to leave Pool while remaining in Lobby. The probe samples points and never invokes game actions. Water describes a request to a compatible receiver. The floor alone supplies neither swimming physics nor a water shader.

## Bind one checkpoint in checkpoints.scene

West (100, profile 300, key `gate.west`) and East (101, profile 301, key `gate.east`) are separate checkpoint groups. Both use version 1. At Y = Z = 2, move from X = 0 through 2, 4, 6 and 8. Expect Enter West, Exit West, Enter East, Exit East. A Stay should never grant another checkpoint.

For a **Godot** example, sync just this scene into a scratch level with the matching Live Link add-on. Save the received scene. In your local level script, drag the generated **BlendityVolumes** node and your player physics body into the two exported slots. If the body sits under a root in the `blendity_actor` group, assign that root as player. Make sure the body overlaps the generated areas and their collision masks include its layer.

```gdscript
extends Node

@export var volumes: Node
@export var player: Node
var checkpoint := ""

func _ready() -> void:
    volumes.connect("group_entered", _on_enter)

func _on_enter(group: String, actor: Node) -> void:
    if actor == player and group == "100" and checkpoint != "gate.west":
        checkpoint = "gate.west"
        print("Saved West for this run")
```

This local action uses a raw occupancy signal specific to this level. It does not resolve a profile automatically. West prints once and East stays silent. To enable East independently, handle group "101" with its own key. Group IDs are scene-local. Never reuse this mapping for another scene. For native integrations, register the exact purpose, key and version with `volume_runtime(scene).actions.bind` after starting the scene, using an Enter policy and a local handler. A saved profile cannot install code. Missing handlers leave the action unbound.

## Save, refresh and repair

Save the edited source and reopen it before reconnecting. Update the receiver from the same Blendity version, reload the add-on or plugin and reconnect Live Link. Use a fresh scratch destination per scene. Check for two groups with their original IDs after the initial sync and again after disconnecting and reconnecting. Check the receiving editor directly. Sending a definition does not confirm the receiver applied it. Reconnecting alone should never award a checkpoint. Test a fresh crossing separately.

| Receiver | What to inspect |
|---|---|
| Unity | Check the generated BlendityVolumeGroup and trigger references. Keep local callbacks separate from generated shapes. |
| Unreal | In Window → Blendity Live Link, click **Bake or Update Blendity Volumes** while connected to keep the preview in the level. Save the level. |
| Godot | Check the Live Link root’s `blendity_volume_groups` metadata, the BlendityVolumes child and Area3D shapes. Run the saved level to test signals. |
| Blender | Inspect `blendity_vg1` on each owner. It carries that owner’s subset as metadata only. |

- **Older files and peers.** A 1.2.3 scene opens with no groups. Save a new copy in 1.2.4. An older editor may discard group data on save. A peer without vg1 support can receive ordinary geometry without receiving groups.
- **Missing or stale member.** In the browser select the affected group and inspect its owner and part IDs. After a rebake, verify the new bounds before replacing the reference. Undo a wrong edit. A matching name alone cannot prove identity. To check a companion file, run `volume_groups manifest_export rooms.vgmanifest` in the original scene and `volume_groups manifest_preview rooms.vgmanifest` against the destination using the same file. Resolve ambiguous or changed object matches before using the result.
- **No action.** Check group and member enablement, target, layer mask, selected profile, version and local handler. Check that the actor actually exits before re-entering. A disabled or removed region may cancel an active visit. Use cancellation for cleanup.
- **Remove safely.** In Edit mode select West, open Manage and delete only the group. Save, reopen and refresh the link. East should remain. On Baked 10 check that the floor still has its Mesh collider. With physics available, walk across both former and current regions and verify the floor supports the player. Undo before saving if you deleted the wrong group.

From the repository root, run `py -3 -B examples/vg124/verify.py` (or `python3 -B examples/vg124/verify.py`) to compare the scenes with the reference geometry and point paths. Run the joined test executable with `--group vg124_1052` from the same directory for native loading and deletion checks.
