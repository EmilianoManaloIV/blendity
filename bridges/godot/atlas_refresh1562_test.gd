# SPDX-License-Identifier: GPL-2.0-or-later
# Run only in an isolated copy with --headless --script res://atlas_refresh1562_test.gd.
extends "res://managed_geometry_test.gd"


# Reproduce the resource swap at the atlas commit boundary without a renderer.
func chart(client: Client, id: int) -> Mesh:
	var n: MeshInstance3D = client.applier.objects[id]
	var base := client.bulk.Assets.snapshot(n)
	var corners := StreamPeerBuffer.new()
	for i in 3:
		corners.put_u32(i)
		corners.put_u32(i)
		corners.put_float(-1.0 if i == 1 else 0.0)
		corners.put_float(1.0 if i == 2 else 0.0)
		corners.put_float(0.0)
		corners.put_float(0.9 if i == 1 else 0.1)
		corners.put_float(0.9 if i == 2 else 0.1)
	var copy := client.bulk.atlas._chart(client.applier.meshes[id], corners.data_array)
	if not check(copy != null, "reconstruct native UV2 chart"):
		return null
	var mat := ShaderMaterial.new()
	mat.set_meta("blendity_atlas_preview", true)
	var after := {"mesh":copy, "override":mat, "materials":base.materials}
	client.bulk._install(n, after)
	client.bulk.atlas.owners[id] = {"node":n, "base":base, "after":after}
	return copy


func refresh(client: Client) -> void:
	var first := owned_node(client)
	var second: MeshInstance3D = client.applier.objects[OTHER]
	var original := first.mesh
	var one := chart(client, ID)
	var two := chart(client, OTHER)
	var mat := second.material_override
	send(client, revision_frame(client, ID, "3"), PackedByteArray([1, 2]))
	check(first.mesh == one and second.mesh == two and second.material_override == mat,
		"invalid final preserves charts")
	var preview := revision_frame(client, ID, "3")
	preview.revision126.op = "preview"
	var prepare := preview.merged({"history127":true, "prepare127":true, "guard127":true})
	check(client._apply_revision(prepare, glb([1])) and client.project.display.active.is_empty()
			and first.mesh == one and second.mesh == two, "history prepare preserves charts")
	send(client, preview, glb([1]))
	check(client.project.display.active.has(ID) and first.mesh == one and second.mesh == two,
		"preview displays without replacing charts")
	send(client, revision_frame(client, ID, "3"), glb([0]))
	check(client.project.display.active.is_empty() and first.mesh == one and second.mesh == two and
		second.material_override == mat, "equivalent final retains charts")
	var local := StandardMaterial3D.new()
	second.material_override = local
	var guarded := revision_frame(client, ID, "4").merged({"history127":true, "guard127":true})
	check(not client._apply_revision(guarded, glb([1])) and client.project.rejected_final,
		"guarded restore reports a protected local override")
	send(client, revision_frame(client, ID, "4"), glb([1]))
	check(first.mesh == one and second.mesh == two and second.material_override == local,
		"local override protects shared group")
	second.material_override = mat
	send(client, revision_frame(client, ID, "4"), glb([1]))
	check(first.mesh == original and second.mesh == original and position_at(second, 0).x == 2,
		"changed final updates source and follower in place")
	check(first.material_override == null and second.material_override == null and
		client.bulk.atlas.owners.is_empty(), "changed geometry retires obsolete atlas")


func run() -> void:
	var prior = ProjectSettings.get_setting(Sync.PAIR, null)
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	if check(room(client), "paired atlas fixture"):
		refresh(client)
	holder.free()
	ProjectSettings.set_setting(Sync.PAIR, prior)
	print("1562 atlas ", checks, " checks, ", failures, " failures")
	quit(int(failures != 0 or checks < 19))
