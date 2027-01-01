# SPDX-License-Identifier: GPL-2.0-or-later
# Run in a disposable project: godot --headless --path <copy> --script res://lighting126_test.gd
extends SceneTree

const Applier := preload("res://addons/blendity_livelink/link_applier.gd")
const Bake := preload("res://addons/blendity_livelink/bake.gd")
const Client := preload("res://addons/blendity_livelink/link_client.gd")
const Paths := preload("res://addons/blendity_livelink/resource_paths.gd")
const SCENE := "lighting126-fixture"
const GROUP := 17
const OVERRIDE_GROUP := 18
const OVERRIDE_REFLECTION := 19
const LIGHTING := &"blendity_lighting"
const DATA_NAME := "Artist lightmap data"
const POINTS := [[1, 2, -3], [4, 0, 5], [-2, 7, 1]]
const NEXT := [[8, 2, 3], [1, 2, 3]]

var checks := 0
var failures := 0


func _initialize() -> void:
	var atlas := preload("res://addons/blendity_livelink/bulk_atlas.gd").new()
	var clear := {"pages":[], "bindings":[], "corners":[], "clears":["7", "8", "9"],
		"directLights":[], "bake127":"12385267693019846912"}
	check(not atlas.decode(clear, PackedByteArray(), 0, Semaphore.new()).is_empty(), "complete bake clear")
	clear.clears.pop_back()
	check(atlas.decode(clear, PackedByteArray(), 0, Semaphore.new()).is_empty(), "reject changed bake clear")
	run.call_deferred()


func check(ok: bool, label: String) -> bool:
	checks += 1
	print(("PASS " if ok else "FAIL ") + label)
	if not ok:
		failures += 1
	return ok


func send(client: Client, frame: Dictionary) -> bool:
	client.stream.feed((JSON.stringify(frame) + "\n").to_utf8_buffer())
	var message = client.stream.next_message()
	return message != null and client.receive(message[0], message[1])


func connect_fixture(scene: Node3D) -> Client:
	var client := Client.new()
	client.change_scene(scene)
	client.applier = Applier.new(scene, scene)
	var offer: Dictionary = JSON.parse_string(client._hello().get_string_from_utf8())
	var features: PackedStringArray = offer.ll125.get_slice("|", 3).split(",")
	check("lights=1" in features and "probes=1" in features and "lighting126=1" in features,
		"hello offers native lighting and probe groups")
	return client


func announce(client: Client, session: String) -> void:
	check(send(client, {"t": "ll125", "peer": client.peer_id, "scene": SCENE, "session": session,
		"v": 1, "ready": true}) and client.binding.get("session") == session, "bind sender session " + session)


func begin_snapshot(client: Client) -> bool:
	if not send(client, {"t": "sync", "scene": SCENE, "objects": 4}):
		return false
	var parent := {"t": "object", "id": 16, "name": "Linked transform", "position": [8, -2, 3],
		"rotation": [0, 0.7071067812, 0, 0.7071067812], "scale": [2, 1, 3]}
	if not send(client, parent):
		return false
	for id in [GROUP, OVERRIDE_GROUP, OVERRIDE_REFLECTION]:
		if not send(client, {"t": "object", "id": id, "name": "Owner %d" % id, "parent": 16,
				"position": [-1, 2, 3], "rotation": [0.3826834324, 0, 0, 0.9238795325], "scale": [1, 2, 1]}):
			return false
	return true


func lighting(client: Client, owner: int, version: String, body: Dictionary) -> Dictionary:
	return {"t": "ll125_lights", "v": 1, "feature": "lights", "peer": client.peer_id, "scene": SCENE,
		"session": client.binding.get("session", "unbound"), "owner": str(owner), "revision": version, "body": body}


func group(client: Client, owner: int, version: String, points: Array) -> Dictionary:
	return lighting(client, owner, version, {"type": "probe_group", "positions": points})


func reflection(client: Client, owner: int, version: String, center: Array, retire := false) -> Dictionary:
	var body := {"type": "probe", "kind": 1, "owner": str(owner), "revision": version,
		"center": center, "position": [center[0] + 1, center[1], center[2]], "size_m": [6, 4, 8],
		"forward": [0, 0, -1], "up": [0, 1, 0], "projection": true}
	if retire:
		body.retire = true
	return lighting(client, owner, version, body)


func members(client: Client, owner: int, family: String) -> Array[Node3D]:
	var result: Array[Node3D] = []
	var parent := client.applier.objects.get(owner) as Node3D
	if parent != null:
		for child in parent.get_children():
			if child is Node3D and child.get_meta(LIGHTING, "") == family:
				result.append(child)
	return result


func probe_positions(client: Client, owner: int, positions: Array) -> bool:
	var probes := members(client, owner, "probe_group")
	if probes.size() != positions.size():
		return false
	for i in probes.size():
		var p: Array = positions[i]
		if not probes[i] is LightmapProbe or probes[i].owner != client.scene_owner \
				or not probes[i].global_position.is_equal_approx(Vector3(-p[0], p[1], p[2])):
			return false
	return true


func artist_gi(parent: Node, scene: Node3D) -> LightmapGI:
	var gi := LightmapGI.new()
	var data := LightmapGIData.new()
	data.resource_name = DATA_NAME
	gi.light_data = data
	gi.name = "ArtistLightmap"
	parent.add_child(gi)
	gi.owner = scene
	return gi


func reject_groups(client: Client, gi: LightmapGI) -> void:
	var first := members(client, GROUP, "probe_group")
	var data: LightmapGIData = gi.light_data
	var oversized := []
	oversized.resize(4097)
	oversized.fill([0, 0, 0])
	var messages := [
		group(client, GROUP, "2", NEXT),
		group(client, GROUP, "1", NEXT),
		group(client, GROUP, "08", NEXT),
		group(client, GROUP, "8", [[1, 2]]),
		group(client, GROUP, "8", [["bad", 2, 3]]),
		group(client, GROUP, "8", oversized),
		lighting(client, GROUP, "8", {"type": "probe_group", "positions": NEXT, "sh": [[1], [2]]}),
		lighting(client, GROUP, "8", {"type": "probe_group", "positions": NEXT, "retire": true}),
		group(client, GROUP, "8", NEXT).merged({"session": "different-session"}, true),
		group(client, GROUP, "8", NEXT).merged({"peer": "different-peer"}, true),
		group(client, GROUP, "8", NEXT).merged({"scene": "different-scene"}, true),
		group(client, GROUP, "8", NEXT).merged({"revision126": {"op": "preview"}}, true),
		group(client, GROUP, "8", NEXT).merged({"v": 2}, true),
	]
	var cases := ["duplicate", "stale", "noncanonical revision", "truncated position", "non-numeric position",
		"oversized group", "malformed SH", "ambiguous retire", "wrong session", "wrong peer", "wrong scene",
		"nested unnegotiated preview", "unsupported version"]
	for i in messages.size():
		send(client, messages[i])
		check(members(client, GROUP, "probe_group") == first and gi.light_data == data,
			cases[i] + " keeps the accepted group and bake")
	for gate in ["lights", "probes", "lighting126"]:
		var handler = client._handlers.get(gate)
		if not check(handler != null, "negotiated " + gate + " has a native handler"):
			continue
		client._handlers.erase(gate)
		send(client, group(client, GROUP, "8", NEXT))
		check(members(client, GROUP, "probe_group") == first and gi.light_data == data,
			"without " + gate + " the accepted group and bake are preserved")
		client._handlers[gate] = handler
	send(client, group(client, GROUP, "3", POINTS))
	check(probe_positions(client, GROUP, POINTS) and members(client, GROUP, "probe_group") != first
		and gi.light_data == data, "rejected revisions cannot block the next valid live replacement")


func populate(client: Client) -> void:
	var before_binding := group(client, GROUP, "2", NEXT)
	send(client, before_binding)
	check(members(client, GROUP, "probe_group").is_empty(), "no probes before a trusted sender announcement")
	announce(client, "first")
	var valid := group(client, GROUP, "2", POINTS)
	var sh := []
	sh.resize(27)
	sh.fill(0.125)
	valid.body.sh = [sh, sh, sh]
	valid.body.enabled = true
	valid.body.dering = {"mode": 0, "width": 4}
	send(client, valid)
	check(probe_positions(client, GROUP, POINTS), "authored order and world metres through nested rotated/scaled owners")
	check(Applier.local_probe_bake_status(client.applier.root).contains("Bake or rebake LightmapGI"),
		"receiving positions gives local bake guidance even with source SH")
	send(client, reflection(client, GROUP, "2", [2, 3, 4]))
	var probes := members(client, GROUP, "probe")
	var native: ReflectionProbe = probes[0] as ReflectionProbe if probes.size() == 1 else null
	check(native != null and native.global_position.is_equal_approx(Vector3(-2, 3, 4))
		and native.size == Vector3(6, 4, 8) and native.origin_offset == Vector3(-1, 0, 0)
		and native.box_projection and native.update_mode == ReflectionProbe.UPDATE_ONCE,
		"native reflection box, capture offset and local recapture")
	send(client, group(client, OVERRIDE_GROUP, "2", POINTS))
	send(client, reflection(client, OVERRIDE_REFLECTION, "2", [2, 3, 4]))


func reopen(scene: Node3D, path: String) -> Node3D:
	var packed := PackedScene.new()
	if not check(packed.pack(scene) == OK and ResourceSaver.save(packed, path) == OK,
		"save scene with native lighting and local edits"):
		scene.free()
		return null
	scene.free()
	var loaded := ResourceLoader.load(path, "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	if not check(loaded != null, "load saved scene from disk with the resource cache bypassed"):
		return null
	var restored := loaded.instantiate() as Node3D
	root.add_child(restored)
	return restored


func reconnect(scene: Node3D) -> void:
	var client := connect_fixture(scene)
	var prior := members(client, GROUP, "probe_group")
	var group_override := members(client, OVERRIDE_GROUP, "probe_group")
	var reflection_override := members(client, OVERRIDE_REFLECTION, "probe")
	var gi := scene.find_child("ArtistLightmap", true, false) as LightmapGI
	if not check(gi != null and gi.light_data != null and gi.light_data.resource_name == DATA_NAME
			and prior.size() == 3 and group_override.size() == 3 and reflection_override.size() == 1,
			"reopened scene contains local GI data plus saved group and reflection nodes"):
		return
	var data: LightmapGIData = gi.light_data
	check(Applier.local_probe_bake_status(client.applier.root).contains("Bake or rebake LightmapGI"),
		"dock guidance is available on reopen before negotiation")
	announce(client, "second")
	if not check(begin_snapshot(client), "stage the reconnect snapshot"):
		return
	send(client, group(client, GROUP, "1", NEXT))
	check(members(client, GROUP, "probe_group") == prior and gi.light_data == data,
		"an incomplete reconnect cannot alter the saved scene")
	if not check(send(client, {"t": "sync_end"}), "commit the complete same-scene reconnect"):
		return
	send(client, group(client, GROUP, "1", NEXT))
	send(client, reflection(client, GROUP, "1", [4, 2, 1]))
	send(client, group(client, OVERRIDE_GROUP, "1", NEXT))
	send(client, reflection(client, OVERRIDE_REFLECTION, "1", [4, 2, 1]))
	check(probe_positions(client, GROUP, NEXT), "new session accepts lower revision and rebuilds generated group")
	var replacement := members(client, GROUP, "probe")
	check(replacement.size() == 1 and replacement[0].global_position.is_equal_approx(Vector3(-4, 2, 1)),
		"new session rebuilds generated reflection")
	check(members(client, OVERRIDE_GROUP, "probe_group") == group_override
		and group_override[0].position == Vector3(3, 4, 5),
		"one saved overridden probe protects its whole group through reconnect")
	check(members(client, OVERRIDE_REFLECTION, "probe") == reflection_override
		and is_same(reflection_override[0].get_parent().get_meta("blendity_override", false), true)
		and (reflection_override[0] as ReflectionProbe).intensity == 3.0,
		"saved reflection owner override protects its local capture settings through reconnect")
	check(gi.light_data == data and scene.find_child("ArtistLightmap", true, false) == gi
		and Applier.local_probe_bake_status(client.applier.root).contains("Bake or rebake LightmapGI"),
		"generated replacement preserves the same local GI node, data and dock guidance")
	send(client, group(client, GROUP, "2", []))
	check(members(client, GROUP, "probe_group").is_empty() and gi.light_data == data,
		"empty replacement clears only generated points")
	send(client, group(client, GROUP, "3", NEXT))
	check(probe_positions(client, GROUP, NEXT), "newer replacement can repopulate an empty group")
	send(client, lighting(client, GROUP, "4", {"type": "probe_group", "retire": true}))
	send(client, reflection(client, GROUP, "2", [4, 2, 1], true))
	send(client, group(client, GROUP, "3", NEXT))
	check(members(client, GROUP, "probe_group").is_empty() and members(client, GROUP, "probe").is_empty()
		and gi.light_data == data, "retirement keeps native GI data and stale group replay cannot resurrect probes")


func lighting_scenario(folder: String) -> void:
	var scene := Node3D.new()
	root.add_child(scene)
	var client := connect_fixture(scene)
	if not check(begin_snapshot(client) and send(client, {"t": "sync_end"}), "commit lighting owner snapshot"):
		scene.free()
		return
	var gi := artist_gi(client.applier.root, scene)
	populate(client)
	reject_groups(client, gi)
	var group_override := members(client, OVERRIDE_GROUP, "probe_group")
	var reflection_override := members(client, OVERRIDE_REFLECTION, "probe")
	if not check(group_override.size() == 3 and reflection_override.size() == 1, "seed local lighting overrides"):
		scene.free()
		return
	group_override[0].set_meta("blendity_override", true)
	group_override[0].position = Vector3(3, 4, 5)
	reflection_override[0].get_parent().set_meta("blendity_override", true)
	(reflection_override[0] as ReflectionProbe).intensity = 3.0
	send(client, group(client, OVERRIDE_GROUP, "3", NEXT))
	check(members(client, OVERRIDE_GROUP, "probe_group") == group_override,
		"one overridden probe protects its whole live group")
	client = null
	scene = reopen(scene, folder.path_join("lighting.tscn"))
	if scene != null:
		reconnect(scene)
		scene.free()


func nested_gi_survives_owner_removal(omit_from_snapshot: bool) -> void:
	var scene := Node3D.new()
	root.add_child(scene)
	var client := connect_fixture(scene)
	if not check(begin_snapshot(client) and send(client, {"t": "sync_end"}), "seed nested GI owner"):
		scene.free()
		return
	announce(client, "nested-gi")
	var family := "probe" if omit_from_snapshot else "probe_group"
	if omit_from_snapshot:
		send(client, reflection(client, GROUP, "1", [2, 3, 4]))
	else:
		send(client, group(client, GROUP, "1", POINTS))
	var generated := members(client, GROUP, family)
	if not check(not generated.is_empty(), "seed generated " + family + " holding local GI"):
		scene.free()
		return
	var anchor := Node3D.new()
	anchor.name = "LocalLightmapMount"
	generated[0].add_child(anchor)
	anchor.owner = scene
	anchor.position = Vector3(2, -1, 3)
	anchor.rotation.y = 0.37
	var gi := artist_gi(anchor, scene)
	gi.position = Vector3(1, 2, 4)
	gi.rotation.z = 0.17
	var local_transform: Transform3D = gi.transform
	var world_transform: Transform3D = gi.global_transform
	var data: LightmapGIData = gi.light_data
	var action := "full snapshot omission" if omit_from_snapshot else "explicit owner delete"
	if omit_from_snapshot:
		check(send(client, {"t": "sync", "scene": SCENE, "objects": 0})
				and send(client, {"t": "sync_end"}), "commit snapshot omitting the lighting owner")
	else:
		check(send(client, {"t": "delete", "id": GROUP}), "receive explicit lighting owner deletion")
	var link_root: Node = client.applier.root
	check(client.applier.objects.get(GROUP) == null
		and link_root.find_children("*", "LightmapProbe", true, false).is_empty()
		and link_root.find_children("*", "ReflectionProbe", true, false).is_empty(),
		action + " removes the linked owner and all its generated probes")
	check(is_instance_valid(gi) and is_instance_valid(anchor) and gi.get_parent() == anchor
		and gi.owner == scene and anchor.owner == scene and link_root.is_ancestor_of(gi)
		and gi.light_data == data, action + " preserves the local GI hierarchy, owner and data")
	check(is_instance_valid(gi) and gi.transform.is_equal_approx(local_transform)
		and gi.global_transform.is_equal_approx(world_transform), action + " preserves local and global GI transforms")
	scene.free()


func write_text(path: String, value: String) -> bool:
	var file := FileAccess.open(path, FileAccess.WRITE)
	if file == null:
		return false
	file.store_string(value)
	file.close()
	return true


func fallback(client: Client, path: String, key: int) -> Texture2D:
	send(client, {"t": "material", "key": key, "name": "Project image",
		"maps": {"Base Map": {"path": path}}})
	var material := client.applier.materials.get(key) as StandardMaterial3D
	return material.albedo_texture if material != null else null


func files_scenario(folder: String) -> void:
	var path := folder.path_join("valid.png")
	var corrupt := folder.path_join("corrupt.png")
	var image := Image.create(2, 2, false, Image.FORMAT_RGBA8)
	image.fill(Color.MAGENTA)
	if not check(image.save_png(path) == OK and write_text(corrupt, "invalid PNG"), "create disposable image fixtures"):
		return
	var scene := Node3D.new()
	root.add_child(scene)
	var client := connect_fixture(scene)
	if not check(begin_snapshot(client) and send(client, {"t": "sync_end"}), "commit material fallback receiver"):
		scene.free()
		return
	var texture := fallback(client, path, 1)
	check(texture != null and texture.get_width() == 2 and texture.get_height() == 2,
		"material fallback decodes a canonical existing project image")
	var unsafe := [folder + "/../" + folder.get_file() + "/valid.png", folder + "//valid.png",
		folder + "\\valid.png", folder.path_join("nul.png"), folder.path_join("valid.png."),
		folder.path_join("missing/valid.png"), folder.path_join("missing.png"),
		"res://.godot/valid.png", "user://valid.png", ProjectSettings.globalize_path(path), corrupt]
	for i in unsafe.size():
		check(fallback(client, unsafe[i], i + 2) == null and texture == fallback(client, path, 1),
			"unsafe, absent or corrupt fallback preserves the working image: " + unsafe[i])
	link_scenario(client, folder)
	bake_scenario(scene, folder)
	scene.free()


func link_scenario(client: Client, folder: String) -> void:
	var directory := DirAccess.open(folder)
	var path := ProjectSettings.globalize_path(folder.path_join("valid.png"))
	var alias := ProjectSettings.globalize_path(folder.path_join("linked.png"))
	if not directory.has_method("create_link") or directory.call("create_link", path, alias) != OK:
		print("SKIP native symbolic link creation unavailable")
		return
	check(directory.is_link("linked.png") and fallback(client, folder.path_join("linked.png"), 20) == null,
		"project image fallback rejects a linked final file")
	var subfolder := folder.path_join("child")
	var alias_folder := folder.path_join("alias")
	if not check(DirAccess.make_dir_absolute(subfolder) == OK
			and write_text(subfolder.path_join("not-an-image.png"), "fixture"), "create linked directory target"):
		return
	if directory.call("create_link", ProjectSettings.globalize_path(subfolder),
			ProjectSettings.globalize_path(alias_folder)) == OK:
		check(not Paths.safe_file(alias_folder.path_join("not-an-image.png"), ["png"]),
			"project path refuses a linked parent component")
		DirAccess.remove_absolute(alias_folder)
	else:
		print("SKIP native directory symbolic link creation unavailable")
	DirAccess.remove_absolute(subfolder.path_join("not-an-image.png"))
	DirAccess.remove_absolute(subfolder)


func bake_scenario(scene: Node3D, folder: String) -> void:
	var gi := artist_gi(scene, scene)
	var data: LightmapGIData = gi.light_data
	var bake := Bake.new()
	var destination := folder.path_join("fresh.lmbake")
	var existing := folder.path_join("existing.lmbake")
	if not check(write_text(existing, "artist bake file"), "create disposable existing bake path"):
		return
	check(Paths.safe_file(destination, ["lmbake"]) and not FileAccess.file_exists(destination),
		"fresh native bake name is eligible as a project path")
	check(bake.begin(scene, gi, false, true, "a", existing).route == "live"
		and FileAccess.get_file_as_string(existing) == "artist bake file" and gi.light_data == data,
		"begin refuses an occupied bake destination and keeps native GI data")
	check(bake.begin(scene, gi, false, true, "a", folder + "/../unsafe.lmbake").route == "live"
		and gi.light_data == data, "begin refuses a noncanonical bake destination")
	check(bake.begin(scene, gi, false, true, "a", destination).route == "keep"
		and not FileAccess.file_exists(destination) and gi.light_data == data,
		"fresh destination still requires a staging copy when native data exists")
	var empty := LightmapGI.new()
	scene.add_child(empty)
	check(bake.begin(scene, empty, false, true, "a", destination).route == "live"
		and empty.light_data == null and not FileAccess.file_exists(destination),
		"unavailable lightmapper cannot start or write a bake")
	check(bake.cancel().route == "live" and bake.finish("a").route == "live"
		and not FileAccess.file_exists(destination) and gi.light_data == data,
		"cancel or finish without a staged bake keeps both resources unchanged")


func bake_input_snapshot() -> void:
	var scene := Node3D.new()
	root.add_child(scene)
	var gi := LightmapGI.new()
	gi.name = "StagedLightmap"
	scene.add_child(gi)
	gi.owner = scene
	var mesh := ArrayMesh.new()
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3.ZERO, Vector3.RIGHT, Vector3.UP])
	arrays[Mesh.ARRAY_TEX_UV2] = PackedVector2Array([Vector2(0.2, 0.2), Vector2(0.8, 0.2), Vector2(0.2, 0.8)])
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var material := StandardMaterial3D.new()
	var node := MeshInstance3D.new()
	node.name = "StaticContributor"
	node.mesh = mesh
	node.material_override = material
	node.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	scene.add_child(node)
	node.owner = scene
	var light := OmniLight3D.new()
	scene.add_child(light)
	light.owner = scene
	var paths := [gi.get_path_to(node)]
	var staged := Bake.bake_scene_snapshot(scene, gi, paths)
	check(staged == Bake.bake_scene_snapshot(scene, gi, paths), "unchanged bake inputs produce repeatable snapshots")
	node.position.x = 2.0
	check(staged != Bake.bake_scene_snapshot(scene, gi, paths), "moving the static contributor invalidates its snapshot")
	node.position.x = 0.0
	var original_color: Color = material.albedo_color
	material.albedo_color = Color.CORNFLOWER_BLUE
	check(staged != Bake.bake_scene_snapshot(scene, gi, paths), "editing the same material resource invalidates its snapshot")
	material.albedo_color = original_color
	var original_energy: float = light.light_energy
	light.light_energy = original_energy + 0.5
	check(staged != Bake.bake_scene_snapshot(scene, gi, paths), "editing the same light invalidates its snapshot")
	light.light_energy = original_energy
	check(staged == Bake.bake_scene_snapshot(scene, gi, paths), "restoring all inputs restores the staged snapshot")
	var output := LightmapGIData.new()
	gi.light_data = output
	check(gi.light_data == output and staged == Bake.bake_scene_snapshot(scene, gi, paths),
		"assigning native LightmapGIData alone preserves the bake input snapshot")
	scene.free()


func run() -> void:
	var folder := "res://lighting126-%d-%d" % [OS.get_process_id(), Time.get_ticks_usec()]
	if check(DirAccess.make_dir_absolute(folder) == OK, "create isolated project fixture directory"):
		lighting_scenario(folder)
		nested_gi_survives_owner_removal(false)
		nested_gi_survives_owner_removal(true)
		bake_input_snapshot()
		files_scenario(folder)
		for name in ["lighting.tscn", "valid.png", "corrupt.png", "linked.png", "existing.lmbake"]:
			DirAccess.remove_absolute(folder.path_join(name))
		DirAccess.remove_absolute(folder)
	print("1209 ", checks, " checks, ", failures, " failures")
	quit(int(failures > 0))
