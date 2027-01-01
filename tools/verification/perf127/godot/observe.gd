# SPDX-License-Identifier: GPL-2.0-or-later
extends Node3D

const Client := preload("res://addons/blendity_livelink/link_client.gd")
const Sync := preload("res://addons/blendity_livelink/project_sync.gd")
const ROOM := [10, 11, 12, 13, 14, 15, 20, 21, 22, 23]
var client := Client.new()
var folder := OS.get_environment("PROBE_DIR")
var run_id := OS.get_environment("PROBE_RUN")
var pair := OS.get_environment("PROBE_PAIR")
var deadline := OS.get_environment("PROBE_MS").to_int()
var files := {}
var session := ""
var stage := -1
var request := {}
var last_revision := "0"
var last_x := -1.5
var quiet_since := 0
var messages := -1


func fail(reason: String) -> void:
	push_error(reason)
	set_process(false)
	get_tree().quit(1)


func publish(name_: String, data: Dictionary) -> void:
	var path := folder.path_join(name_ + ".json")
	var output := FileAccess.open(path + ".part", FileAccess.WRITE)
	if output == null or FileAccess.file_exists(path):
		fail("Duplicate or unwritable receiver event")
		return
	data.run = run_id
	output.store_string(JSON.stringify(data))
	output.close()
	if DirAccess.rename_absolute(path + ".part", path) != OK:
		fail("Receiver event rename failed")


func _ready() -> void:
	var cache := OS.get_environment("PROBE_CACHE")
	if cache.is_empty() or not ProjectSettings.globalize_path("user://").replace("\\", "/").begins_with(cache + "/"):
		fail("Godot user data is not isolated")
		return
	if get_window().size != Vector2i(960, 540) or DisplayServer.get_name() == "headless" or RenderingServer.get_current_rendering_method() != "gl_compatibility":
		fail("Windowed compatibility renderer required")
		return
	var manifest = JSON.parse_string(FileAccess.get_file_as_string(folder.path_join("manifest.json")))
	if not manifest is Dictionary or manifest.is_empty():
		fail("No bridge manifest")
		return
	for file in manifest:
		files[file] = FileAccess.get_sha256("res://addons/blendity_livelink/" + file)
		if files[file] != manifest[file]:
			fail("Unexpected bridge file")
			return
	ProjectSettings.set_setting(Sync.PAIR, pair)
	client.auto_connect = false
	client.change_scene(self)
	if not client.connect_to(OS.get_environment("PROBE_PORT").to_int()):
		fail("Relay connection failed")
		return
	RenderingServer.frame_post_draw.connect(observe)


func _process(_delta: float) -> void:
	if FileAccess.file_exists(folder.path_join("stop.json")):
		client.hold()
		get_tree().quit()
		return
	if Time.get_ticks_msec() >= deadline:
		fail("Receiver slot expired")
		return
	client.poll()
	if client.peer == null:
		fail("Lost relay connection")
		return
	if not client._synced or client.project.mode.is_empty():
		return
	if session.is_empty():
		session = client.binding.session
		var info := Engine.get_version_info()
		var version := "%d.%d.%d.%s.%s" % [info.major, info.minor, info.patch, info.status, info.build]
		publish("paired", {"pid": OS.get_process_id(), "files": files, "version": version,
			"user_dir": OS.get_user_data_dir(), "scope_digest": pair.sha256_text()})
	if client.binding.get("session") != session or client.project.pair != pair:
		fail("Receiver changed session")
		return
	if messages != client.messages:
		messages = client.messages
		quiet_since = Time.get_ticks_msec()
	if not request.is_empty() or stage > 10:
		return
	var step := "before" if stage < 0 else ("after" if stage == 10 else "edit%d" % (stage + 1))
	var path := folder.path_join("request-" + step + ".json")
	if FileAccess.file_exists(path):
		request = JSON.parse_string(FileAccess.get_file_as_string(path))
		if request.get("step") != step:
			fail("Out-of-order observation")


# Read every emitted corner for source vertex zero. The export mirrors X
# (src/scene/export.cpp to_out). Never use the input target as an observation.
func corner(a) -> float:
	var wall: MeshInstance3D = a.objects[10]
	var glb = a.meshes.get(10)
	if glb == null or wall.mesh != a.managed_meshes.get(10) or wall.mesh.get_surface_count() != glb.vertex_of.size():
		return NAN
	var measured := NAN
	for surface in glb.vertex_of.size():
		var points: PackedVector3Array = wall.mesh.surface_get_arrays(surface)[Mesh.ARRAY_VERTEX]
		var indices: PackedInt32Array = glb.vertex_of[surface]
		if points.size() != indices.size():
			return NAN
		for i in indices.size():
			if indices[i] != 0:
				continue
			if not $Camera.is_position_in_frustum(wall.to_global(points[i])):
				return NAN
			if not is_nan(measured) and not is_equal_approx(measured, -points[i].x):
				return NAN
			measured = -points[i].x
	return measured


func inventory(a) -> Dictionary:
	var result := {"meshes": [], "materials": [], "textures": []}
	for id in ROOM:
		var n = a.objects.get(id)
		if not n is MeshInstance3D or not Sync.owned(a, id) or not n.is_visible_in_tree() or n.mesh == null:
			return {}
		if n.mesh.get_surface_count() != 1 or (n.layers & $Camera.cull_mask) == 0:
			return {}
		var material: Material = n.get_active_material(0)
		if not material is StandardMaterial3D:
			return {}
		result.meshes.append(str(n.mesh.get_instance_id()))
		result.materials.append(str(material.get_instance_id()))
		if id in [10, 20] and material.albedo_texture == null:
			return {}
		for slot in BaseMaterial3D.TEXTURE_MAX:
			var texture: Texture2D = material.get_texture(slot)
			if texture != null:
				result.textures.append(str(texture.get_instance_id()))
	var world := a.root.get_node_or_null(a.WORLD_NAME) as WorldEnvironment
	if world != null and world.environment != null and world.environment.sky != null:
		var sky := world.environment.sky.sky_material as PanoramaSkyMaterial
		if sky != null and sky.panorama != null:
			result.textures.append(str(sky.panorama.get_instance_id()))
	return result


# Read the committed catalog only. Never create a folder to prove it exists.
func recovery(a) -> Dictionary:
	var catalog = client.catalog
	if not catalog.current(client) or not catalog.pending.is_empty():
		return {}
	var entries: Dictionary = a.root.get_meta(catalog.FILES, {})
	var payloads := {}
	for file in entries:
		var entry: Dictionary = entries[file]
		if entry.native != catalog.native_scene.sha256_text() or entry.kind not in catalog.TYPES:
			return {}
		var prefix := "Recovery/" if entry.has("replaced") else ""
		payloads[prefix + entry.kind + "/" + file] = {"size": entry["size"], "digest": entry.digest}
	if payloads.is_empty():
		return {}
	var scope: String = catalog.destination + "/" + pair + "/" + catalog.native_scene
	return {"scope": scope.sha256_text().left(32), "files": payloads}


func observe() -> void:
	if request.is_empty() or session.is_empty() or not client.connected() or client._stage != null:
		return
	if not client.project.display.active.is_empty() or client.bulk.worker != null or not $Camera.current:
		return
	if DisplayServer.window_get_mode() == DisplayServer.WINDOW_MODE_MINIMIZED or not get_window().visible:
		return
	var a = client.applier
	var row := inventory(a)
	if row.is_empty():
		return
	var x := corner(a)
	if not is_finite(x):
		return
	var lane: Dictionary = a.root.get_meta(Sync.RECORDS, {}).get("10", {}).get("streams", {}).get("mesh", {})
	if not lane.is_empty() and lane.get("op") != "final":
		return
	var revision: String = lane.get("revision", "0")
	if request.has("token"):
		if not request.has("armed"):
			if revision != last_revision or not is_equal_approx(x, last_x):
				fail("Unrequested edit before arm")
				return
			publish("armed-" + request.step, {"token": request.token, "revision": revision})
			request.armed = true
			return
		if not Sync.newer(revision, last_revision) or is_equal_approx(x, last_x):
			return
		row.token = request.token
	else:
		if Time.get_ticks_msec() - quiet_since < 500 or client.stream.pending_bytes() or client.peer.get_available_bytes():
			return
		if stage == 10 and revision != last_revision:
			fail("Unexpected final revision")
			return
		row.catalog = recovery(a)
		if row.catalog.is_empty():
			return
	row.merge({"frame": Engine.get_frames_drawn(), "x": x, "revision": revision, "step": request.step})
	publish(request.step, row)
	last_revision = revision
	last_x = x
	stage += 1
	request = {}
