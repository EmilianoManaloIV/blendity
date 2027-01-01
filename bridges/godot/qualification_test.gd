# SPDX-License-Identifier: GPL-2.0-or-later
# Launched only by qualify_godot.py in its disposable project.
extends "res://project_catalog_test.gd"

const References := preload("res://addons/blendity_livelink/native_references.gd")
const ROOM := "res://qualification.tscn"
const IMAGE := "res://qualification.png"


func paint_png(color: Color) -> void:
	var image := Image.create(8, 4, false, Image.FORMAT_RGBA8)
	image.fill(color)
	check(image.save_png(IMAGE) == OK, "write scratch import input")


func texture_policy(client: Client) -> void:
	var paint: StandardMaterial3D = client.applier.materials[31]
	var wire := revision(client, "test", "texture", "map_5_paint_Base_Map", "final", "107")
	wire.revision126.asset = "material_paint"
	wire.merge({"key":51, "format":"png", "width":8, "height":4, "non_color":false, "import_mode":"export_only"})
	var bytes := FileAccess.get_file_as_bytes(IMAGE)
	check(paint.albedo_texture == null, "export only fixture starts with an empty slot")
	send(client, wire, bytes)
	check(paint.albedo_texture == null and not client.applier.tex_by_key.has(51)
		and "export only" in client.project.display.import_status, "wire export only leaves empty slot empty")
	final_texture(client, "test", "108")
	var saved := paint.albedo_texture
	if not check(saved != null and saved.get_width() == 4, "managed PNG imported"):
		return
	wire.revision126.revision = "110"
	send(client, wire, bytes)
	check(paint.albedo_texture == saved and client.applier.tex_by_key.get(51) == saved
		and saved.get_width() == 4 and "export only" in client.project.display.import_status,
		"wire export only keeps managed texture and binding")
	var manual := ImageTexture.create_from_image(saved.get_image())
	paint.albedo_texture = manual
	final_texture(client, "test", "111")
	check(paint.albedo_texture == manual, "automatic preserves replacement")
	var j := revision(client, "test", "texture", "map_5_paint_Base_Map", "final", "112")
	j.revision126.asset = "material_paint"
	j.merge({"key":51, "format":"png", "width":8, "height":4, "non_color":false, "importMode":"export_only"})
	send(client, j, bytes)
	check(paint.albedo_texture == manual and "export only" in client.project.display.import_status,
		"export only keeps local material")
	j.revision126.revision = "113"
	j.erase("importMode")
	j.import_mode = "automatic"
	send(client, j, bytes)
	check(paint.albedo_texture == manual, "wire automatic preserves local image")
	j.revision126.revision = "114"
	j.import_mode = "enforce"
	j.width = 9
	send(client, j, bytes)
	check(paint.albedo_texture == manual, "wrong dimensions keep prior texture")
	j.width = 8
	send(client, j, bytes)
	check(paint.albedo_texture != manual and paint.albedo_texture.get_size() == Vector2(8, 4)
		and manual.get_width() == 4, "enforce rebinds without modifying native image")


func recovery_bytes(client: Client) -> void:
	final_mesh(client, "test", "102")
	final_mesh(client, "test", "103")
	var owner := str(ID)
	var catalog := client.catalog
	var previous := catalog.verified_mesh(client, owner, "102")
	if not check(previous == glb([1, 0]), "read exact superseded GLB"):
		return
	check(catalog.verified_mesh(client, owner, "103").is_empty(), "active mesh is outside recovery")
	var wall := owned_node(client)
	var active := wall.mesh
	wall.mesh = BoxMesh.new()
	check(catalog.verified_mesh(client, owner, "102").is_empty(), "manual replacement invalidates recovery")
	wall.mesh = active
	client.online = false
	check(catalog.verified_mesh(client, owner, "102").is_empty(), "disconnect revokes recovery")
	client.online = true
	var replay := revision(client, "test", "mesh", "mesh", "final", "104")
	replay.merge({"id":ID, "topology":"replay", "verts":6})
	send(client, replay, previous)
	check(not file_for(client, "Meshes", "104").is_empty(), "fresh replay uses normal final path")
	var folder := catalog.folder(pair, "Recovery/Meshes")
	var file := file_for(client, "Meshes", "102")
	var output := FileAccess.open(folder.get_current_dir().path_join(file), FileAccess.WRITE)
	if not check(output != null, "open disposable recovery payload"):
		return
	previous[0] ^= 1
	output.store_buffer(previous)
	output.close()
	check(catalog.verified_mesh(client, owner, "102").is_empty(), "same-size altered recovery refused")


func save_room() -> void:
	paint_png(Color.RED)
	var scene := Node3D.new()
	scene.name = "Room"
	root.add_child(scene)
	scene.scene_file_path = ROOM
	var parent := Node3D.new()
	parent.name = "Group"
	scene.add_child(parent)
	parent.owner = scene
	parent.position = Vector3(4, 2, 1)
	parent.scale = Vector3(-2, 3, 1)
	var box := BoxMesh.new()
	for name in ["Left", "Right"]:
		var wall := MeshInstance3D.new()
		wall.name = name
		parent.add_child(wall)
		wall.owner = scene
		wall.mesh = box
		wall.layers = 4
		wall.add_to_group("Walls", true)
		wall.position.x = 1 if name == "Left" else 2
	var gi := LightmapGI.new()
	gi.name = "LocalLight"
	scene.add_child(gi)
	gi.owner = scene
	var client := fixture_client(scene, "automatic", "test")
	if snapshot(client):
		send(client, inventory(client, "test", "101", [str(ID)]))
		recovery_bytes(client)
		texture_policy(client)
		check(References.placement(owned_node(client), scene, "foreign", "mesh_1").is_empty(),
			"linked geometry cannot return as a reference")
		client.applier.mark_local_probe_bake()
		check("locally" in Applier.local_probe_bake_status(client.applier.root) and gi.light_data == null,
			"local bake remains required")
		var packed := PackedScene.new()
		if check(packed.pack(scene) == OK and ResourceSaver.save(packed, ROOM) == OK, "save complete scene"):
			if ResourceLoader.get_resource_uid(ROOM) < 0:
				check(ResourceSaver.set_uid(ROOM, ResourceUID.create_id()) == OK, "assign scratch scene UID")
	scene.free()


func saved_poll(client: FixtureClient, poll: Dictionary, ticket: String) -> Dictionary:
	client.sent.clear()
	send(client, poll.merged({"request":ticket}, true))
	var data := PackedByteArray()
	for frame in client.sent:
		data.append_array(Marshalls.base64_to_raw(frame.data))
	client.sent.clear()
	return JSON.parse_string(data.get_string_from_utf8())


func saved_transport(client: FixtureClient, poll: Dictionary, left: MeshInstance3D) -> void:
	var before := left.position
	var scene := client.scene_parent
	send(client, {"t":"save1549", "autosaves":false, "epoch":"server"})
	if not check(client.references.save_mode and not client.references.frozen.is_empty(), "saved transport offered"):
		return
	left.position.x += 1
	var initial := saved_poll(client, poll, "41")
	check(initial.rows.size() == 2 and initial.rows[0].world[12] == -2, "unsaved edit before initial poll stays local")
	send(client, {"t":"savedAck1549", "request":"41"})
	client.scene_saved(scene, true)
	check(client.sent.is_empty() and saved_poll(client, poll, "42").rows.is_empty(), "excluded automatic save is quiet")
	var world := left.global_position
	var packed := PackedScene.new()
	if check(packed.pack(scene) == OK and ResourceSaver.save(packed, ROOM) == OK, "save moved reference"):
		client.scene_saved(scene)
		for unchanged in 10:
			client.scene_saved(scene)
		check(client.sent == [{"t":"saved1549"}], "repeated save needs only one notice")
		left.position = before
		var delta := saved_poll(client, poll, "43")
		check(delta.rows.size() == 1 and delta.rows[0].world[12] == -world.x, "only changed saved reference transferred")
		send(client, {"t":"savedAck1549", "request":"42"})
		check(saved_poll(client, poll, "44") == delta, "stale receipt cannot discard changed reference")
		send(client, {"t":"savedAck1549", "request":"44"})
		check(saved_poll(client, poll, "45").rows.is_empty(), "acknowledged save is quiet")
		send(client, {"t":"save1549", "autosaves":true, "epoch":"server"})
		client.scene_saved(scene, true)
		check(client.sent == [{"t":"saved1549"}], "enabled automatic save triggers one notice")
		check(saved_poll(client, poll, "46").rows.size() == 1, "saved automatic change")
		send(client, {"t":"save1549", "autosaves":true, "epoch":"new"})
		check(saved_poll(client, poll, "47").rows.size() == 2, "new editor needs a new baseline")
	client.references.save_mode = false


func reference_transport(scene: Node3D, left: MeshInstance3D) -> void:
	var client := fixture_client(scene, "automatic", "poll")
	if not check(client.references.offered and snapshot(client), "saved paired client offers reference polling"):
		return
	client.sent.clear()
	var poll := header(client, "referencePoll127", "poll").merged(scope).merged({"request":"201", "offset":0})
	for field in ["project", "branch", "scene", "peer", "session", "request", "offset"]:
		var wrong := poll.duplicate()
		wrong[field] = 0.5 if field == "offset" else "foreign"
		send(client, wrong)
	check(client.sent.is_empty(), "foreign or malformed reference polls produce no chunks")
	saved_transport(client, poll, left)
	var box := left.mesh as BoxMesh
	box.subdivide_width = 60
	box.subdivide_height = 3
	left.add_to_group("Mur-éclairage")
	var before := left.global_position
	var bytes := PackedByteArray()
	var total := 8388608
	var valid := true
	while bytes.size() < total:
		client.sent.clear()
		poll.offset = bytes.size()
		if not send(client, poll) or client.sent.is_empty() or client.sent.size() > 16:
			check(false, "expected a bounded reference grant")
			return
		if bytes.is_empty():
			total = client.sent[0].total
			check(total > 32768 and total <= 8388608 and client.sent.size() == 16, "multi-grant capture")
			left.position.x += 5
		for chunk in client.sent:
			var decoded := Marshalls.base64_to_raw(chunk.data)
			if decoded.size() != mini(2048, total - bytes.size()) or decoded.is_empty():
				check(false, "exact reference chunk lengths")
				return
			valid = valid and chunk.t == "referenceChunk127" and chunk.request == "201" and chunk.peer == client.peer_id
			valid = valid and chunk.session == "poll" and chunk.offset == bytes.size() and chunk.total == total
			valid = valid and JSON.stringify(chunk).to_utf8_buffer().size() + 1 <= 4096
			bytes.append_array(decoded)
	check(valid, "bound chunk headers, byte offsets and line limit")
	var doc = JSON.parse_string(bytes.get_string_from_utf8())
	if not check(doc is Dictionary and doc.complete == false and doc.deleted == [] and doc.rows.size() == 2,
			"partial inventory cannot imply deletion or echo generated objects"):
		return
	check(doc.rows[0].world[12] == -before.x and "Mur-éclairage" in doc.rows[0].collections,
		"all chunks use the original UTF-8 capture despite a mid-grant edit")
	client.sent.clear()
	poll.offset = 0
	send(client, poll)
	check(client.sent.is_empty(), "old ticket cannot restart capture")
	poll.request = "202"
	send(client, poll)
	check(client.sent.size() == 16, "new ticket starts a fresh document")
	left.hide()
	var hidden = JSON.parse_string(client.references._document(scene).get_string_from_utf8())
	check(hidden.deleted == [] and not hidden.complete, "hiding a layer is not deletion")
	left.show()
	var parent := left.get_parent()
	parent.remove_child(left)
	var detached = JSON.parse_string(client.references._document(scene).get_string_from_utf8())
	check(detached.deleted == [], "unsaved detach cannot authorize deletion")
	var saved := PackedScene.new()
	if check(saved.pack(scene) == OK and ResourceSaver.save(saved, ROOM) == OK, "save native deletion"):
		client.references.saved(scene)
		var removed = JSON.parse_string(client.references._document(scene).get_string_from_utf8())
		check(not removed.complete and removed.deleted.size() == 1 and removed.deleted[0].object == doc.rows[0].object,
			"only removed saved placement enters recovery")
	left.free()
	client.disconnect_link()
	check(client.references.payload.is_empty() and not client.references.offered, "disconnect discards pending chunks")


func reopen_room(restart: bool) -> void:
	var packed := ResourceLoader.load(ROOM, "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	if not check(packed != null, "load saved room from disk"):
		return
	var scene := packed.instantiate()
	root.add_child(scene)
	var left := scene.get_node("Group/Left") as MeshInstance3D
	var right := scene.get_node("Group/Right") as MeshInstance3D
	check(left.mesh == right.mesh and left.mesh is BoxMesh, "saved shared mesh remains shared")
	var applier := Applier.new(scene, scene)
	check(applier.objects.size() == 1 and applier.objects.has(ID), "one managed placement after restart")
	var gi := scene.get_node("LocalLight") as LightmapGI
	check(gi.light_data == null and "locally" in Applier.local_probe_bake_status(applier.root),
		"no preview promoted to native bake")
	var refs := References.collect(scene)
	if check(refs.size() == 2, "only native placements exported"):
		check(refs[0].asset == refs[1].asset and refs[0].object != refs[1].object, "instance identity")
		check(refs[0].world[0] == -2 and refs[0].world[12] == -2 and refs[0].world[13] == 2,
			"ancestor reflection and translation")
		check(refs[0].layers == ["3"] and "Walls" in refs[0].collections and refs[0].visible,
			"native filter metadata")
		check(not refs[0].has("material") and not refs[0].triangles.is_empty(), "geometry only")
		var encoded := JSON.stringify(refs)
		if restart:
			check(FileAccess.get_file_as_string("user://rows.json") == encoded, "stable rows across restart")
		else:
			var out := FileAccess.open("user://rows.json", FileAccess.WRITE)
			out.store_string(encoded)
			out.close()
	check(ResourceLoader.load(IMAGE) is Texture2D, "native imported texture loads")
	if restart:
		reference_transport(scene as Node3D, left)
	scene.free()
	if not restart:
		paint_png(Color.BLUE)


func run() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 1 or not FileAccess.file_exists("res://qualification.scratch"):
		quit(2)
		return
	project_token = "fixture1505"
	destination = "godot_" + project_token
	set_scope("room")
	ProjectSettings.set_setting(Sync.ARCHIVE, true)
	ProjectSettings.set_setting(Sync.AUTO, false)
	if args[0] == "save":
		save_room()
	elif args[0] in ["replace", "restart"]:
		reopen_room(args[0] == "restart")
	print("1505 ", args[0], " ", checks, " checks, ", failures, " failures")
	quit(int(failures != 0 or checks < 8))
