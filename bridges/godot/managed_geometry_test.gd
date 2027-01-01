# SPDX-License-Identifier: GPL-2.0-or-later
# Run only in a disposable copy with --headless --script res://managed_geometry_test.gd
extends "res://project_sync_test.gd"

const OTHER := 18
const SOURCE := "mesh_17"


func geometry_frame(id: int, mode := "follow", source := SOURCE) -> Dictionary:
	return {"t":"mesh", "id":id, "meshSource":source, "instanceMode":mode, "verts":6, "topology":"wall"}


func room(client: Client, delayed := false) -> bool:
	if not connect_pair(client, "protect"):
		return false
	if not client.managed_offer or not send(client, {"t":"sync", "scene":"Walls", "objects":2}):
		return false
	materials(client)
	for id in [ID, OTHER]:
		var obj := OBJECT.duplicate()
		obj.id = id
		obj.name = "Wall%d" % id
		obj.position = [id, 0, 0]
		if not send(client, obj):
			return false
		if not delayed and not send(client, geometry_frame(id), glb([0])):
			return false
	return send(client, {"t":"sync_end"})


func shared(client: Client, expected: Mesh, label: String) -> void:
	var first := owned_node(client)
	var second: MeshInstance3D = client.applier.objects[OTHER]
	check(first.mesh != null and first.mesh == expected and second.mesh == expected, label + " shared resource")
	check(first.owner == client.scene_owner and second.owner == client.scene_owner
		and first.position.x != second.position.x, label + " placement and scene ownership")
	var child := first.get_node_or_null("ArtistBody")
	check(child is StaticBody3D and child.owner == client.scene_owner, label + " artist child")


func exercise(client: Client) -> void:
	var first := owned_node(client)
	var second: MeshInstance3D = client.applier.objects[OTHER]
	var active := first.mesh
	var paint := StandardMaterial3D.new()
	paint.resource_name = LOCAL
	second.set_surface_override_material(0, paint)
	var final := change(client, "mesh", "mesh", "final", "17")
	final.meshSource = SOURCE
	send(client, final, glb([1]))
	check(position_at(second, 0).x == 2 and first.mesh == active and second.mesh == active, "final updates both in place")
	send(client, final, glb([0]))
	send(client, geometry_frame(ID, "follow", "mesh_0"), glb([0]))
	send(client, geometry_frame(ID, "invalid"), glb([0]))
	send(client, geometry_frame(ID), PackedByteArray([1, 2]))
	check(position_at(first, 0).x == 2 and first.mesh == active, "replay and malformed updates leave active mesh intact")
	for id in [ID, OTHER]:
		send(client, {"t":"lod", "id":id, "screen":[0.5, 0.1]})
		var level := geometry_frame(id)
		level.t = "lodmesh"
		level.level = 1
		send(client, level, glb([0]))
	var lod := client.applier._part(first, "lod", 1) as MeshInstance3D
	var other_lod := client.applier._part(second, "lod", 1) as MeshInstance3D
	check(lod != null and other_lod != null and lod.mesh == other_lod.mesh and lod.mesh != active, "LOD shares separately")
	send(client, geometry_frame(OTHER, "frozen"), glb([1]))
	send(client, geometry_frame(ID), glb([0]))
	check(first.mesh == active and second.mesh != active and position_at(second, 0).x == 2, "freeze keeps prior geometry")
	send(client, geometry_frame(OTHER), glb([1]))
	check(second.mesh == active and position_at(second, 0).x == 0, "resume rejoins latest source")
	check(second.get_surface_override_material(0) == paint and first.get_surface_override_material(0) != paint,
		"local slot override returns only to its placement")
	send(client, geometry_frame(OTHER, "unlinked"), glb([0]))
	send(client, geometry_frame(OTHER), glb([1]))
	send(client, geometry_frame(ID), glb([1]))
	check(second.mesh != active and position_at(second, 0).x == 0, "unlinked placement ignores future meshes")


func revision_frame(client: Client, id: int, revision: String, source := SOURCE, mode := "follow") -> Dictionary:
	var message := change(client, "mesh", "mesh", "final", revision)
	message.id = id
	message.revision126.object = str(id)
	message.meshSource = source
	message.instanceMode = mode
	return message


func transitions() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	if not check(room(client), "paired transition fixture"):
		holder.free()
		return
	var first := owned_node(client)
	var second: MeshInstance3D = client.applier.objects[OTHER]
	var active := first.mesh
	second.set_meta("blendity_override", true)
	var update := revision_frame(client, ID, "5")
	send(client, update, glb([1]))
	check(position_at(first, 0).x == 0, "local follower override blocks shared write")
	second.remove_meta("blendity_override")
	send(client, update, glb([1]))
	check(position_at(first, 0).x == 2, "same revision retries after removing override")
	send(client, revision_frame(client, OTHER, "3"), glb([0]))
	send(client, geometry_frame(OTHER), glb([0]))
	check(first.mesh == active and second.mesh == active and position_at(first, 0).x == 2,
		"stale follower and direct resend cannot roll back canonical revision")
	var deform := geometry_frame(OTHER)
	deform.t = "deform"
	deform.topology = "new"
	var points := PackedByteArray()
	points.resize(72)
	send(client, deform, points)
	check(position_at(first, 0).x == 2, "follower cannot deform the shared source")
	send(client, revision_frame(client, ID, "6", SOURCE, "frozen"), glb([0]))
	var frozen := first.mesh
	send(client, revision_frame(client, OTHER, "7", "mesh_18"), glb([0]))
	check(first.mesh == frozen and first.mesh != second.mesh and position_at(first, 0).x == 2
		and position_at(second, 0).x == 0, "re-election leaves the former owner frozen")
	send(client, revision_frame(client, OTHER, "8", "mesh_18"), glb([1]))
	check(position_at(second, 0).x == 2 and first.mesh == frozen, "new owner remains live")
	holder.free()


func run() -> void:
	var prior = ProjectSettings.get_setting(Sync.PAIR, null)
	transitions()
	var holder := Node3D.new()
	holder.name = "GeometryFixture"
	root.add_child(holder)
	var client := attach(holder)
	if not check(room(client), "paired snapshot"):
		holder.free()
		ProjectSettings.set_setting(Sync.PAIR, prior)
		quit(1)
		return
	var body := StaticBody3D.new()
	body.name = "ArtistBody"
	owned_node(client).add_child(body)
	body.owner = holder
	shared(client, owned_node(client).mesh, "initial")
	var path := "user://geometry_%d_%d.tscn" % [OS.get_process_id(), Time.get_ticks_usec()]
	var packed := PackedScene.new()
	var saved := packed.pack(holder) == OK and ResourceSaver.save(packed, path) == OK
	holder.free()
	if check(saved, "save native scene"):
		var scene := ResourceLoader.load(path, "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
		DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
		if check(scene != null, "read scene from disk"):
			holder = scene.instantiate() as Node3D
			root.add_child(holder)
			client = attach(holder)
			var loaded := owned_node(client).mesh
			shared(client, loaded, "reloaded")
			if check(room(client, true), "reconnect before geometry"):
				shared(client, loaded, "delayed")
				client = attach(holder)
				if check(room(client), "reconnect with geometry"):
					shared(client, loaded, "staged")
					exercise(client)
					client = attach(holder)
					if check(room(client), "reconnect after unlink"):
						check(owned_node(client).mesh != client.applier.objects[OTHER].mesh, "unlink survives reconnect")
			holder.free()
	var recovery := client.catalog.folder(PAIR, "Recovery/Meshes") as DirAccess
	check(recovery != null and recovery.get_current_dir().begins_with("user://"), "private recovery outside import scan")
	ProjectSettings.set_setting(Sync.PAIR, prior)
	print("1501 ", checks, " checks, ", failures, " failures")
	quit(int(failures != 0 or checks < 25))
