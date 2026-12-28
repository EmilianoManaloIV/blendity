# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends EditorPlugin

const Client = preload("res://addons/blendity_livelink/link_client.gd")
var mode := OS.get_environment("ROOM126_MODE")
var client
var trial := OS.get_environment("ROOM126_DIR")
var scene: Node
var stage := 0
var request := {}
var connection: StreamPeerTCP
var last_messages := -1
var quiet := 0
var family := {}
var commits := 0


func _enter_tree() -> void:
	if mode == "offline":
		set_process(true)
		return
	client = Client.new()
	client.auto_connect = false
	client.undo_manager = get_undo_redo()
	set_process(true)


func _exit_tree() -> void:
	if client != null:
		client.hold()


func publish(file: String, data: Dictionary) -> void:
	var path := trial.path_join(file)
	var stream := FileAccess.open(path + ".tmp", FileAccess.WRITE)
	stream.store_string(JSON.stringify(data, "", true, true))
	stream.close()
	if DirAccess.rename_absolute(path + ".tmp", path) != OK:
		get_tree().quit(2)


func observe_root(child: Node) -> void:
	# A committed snapshot replaces the whole root, including its message counters.
	if child.has_meta("blendity_scene"):
		commits += 1


func _process(_delta: float) -> void:
	if FileAccess.file_exists(trial.path_join("abort")):
		get_tree().quit(2)
		return
	if scene == null:
		scene = EditorInterface.get_edited_scene_root()
		if scene == null:
			return
		if scene.scene_file_path != "res://trial.tscn":
			get_tree().quit(2)
			return
		if mode == "offline":
			set_process(false)
			publish("offline.json", reopened())
			get_tree().quit()
			return
		scene.child_entered_tree.connect(observe_root)
		client.change_scene(scene)
		publish("ready", {"pid": OS.get_process_id()})
		return
	if scene != EditorInterface.get_edited_scene_root():
		get_tree().quit(2)
		return
	if request.is_empty():
		var path := trial.path_join("connect%d.json" % stage)
		if not FileAccess.file_exists(path):
			return
		request = JSON.parse_string(FileAccess.get_file_as_string(path))
		if request.run != OS.get_environment("ROOM126_TOKEN") or not client.connect_to(int(request.port)):
			get_tree().quit(2)
		commits = 0
		connection = client.peer
		return
	client.poll()
	if client.peer == null or client.peer != connection:
		print(client.status)
		get_tree().quit(2)
		return
	if not client.connected() or not client._synced or client._stage != null:
		quiet = 0
		return
	for field in ["session", "peer", "scene"]:
		if not client.binding.get(field, ""):
			quiet = 0
			return
	var app = client.applier
	if stage < 2 and app.counts.get("delete", 0) > 0:
		print("Stairs deleted before capture. Increase --frames in a fresh trial.")
		get_tree().quit(2)
		return
	if app.objects.has(12):
		remember(app.objects[12])
	if last_messages != client.messages:
		last_messages = client.messages
		quiet = 0
	quiet += 1
	if client.bulk.worker != null or quiet < 3 or (stage == 2 and app.objects.has(12)):
		return
	var report := snapshot(app)
	if report.is_empty():
		return
	publish("%d.json" % stage, report)
	stage += 1
	quiet = 0
	if stage == 1:
		client.hold()
		request = {}
	elif stage == 3:
		set_process(false)
		client.hold()
		if mode == "save" and EditorInterface.save_scene() != OK:
			push_error("Could not save trial.tscn")
			get_tree().quit(2)
			return
		get_tree().quit()


func remember(node: Node) -> void:
	family[node.get_instance_id()] = true
	for child in node.get_children(true):
		remember(child)


func walk(node: Node, rows: Array) -> void:
	for child in node.get_children(true):
		rows.append({"instance": str(child.get_instance_id()), "parent": str(node.get_instance_id()),
			"pair": child.get_meta("blendity_pair126", {}),
			"owned": child.owner == scene, "id": child.get_meta("blendity_id", 0),
			"kind": child.get_class(), "name": str(child.name)})
		walk(child, rows)


func pixels(tex: Texture2D) -> Dictionary:
	if tex == null:
		return {}
	var image := tex.get_image()
	image.clear_mipmaps()
	image.convert(Image.FORMAT_RGBA8)
	return {"width": image.get_width(), "height": image.get_height(), "rgba": image.get_data().hex_encode()}


func channel(native, source: PackedVector2Array) -> Array:
	var result := native_uv(native)
	return [result, source.size(), source.is_empty() if native == null else native == source]


# An offline scene has only native arrays. Keep decoder attestations live-only.
func native_uv(native) -> Array:
	var points := []
	if native != null:
		for uv in native:
			points.append([uv.x, uv.y])
	return points


func surfaces(app, key: int, node: MeshInstance3D) -> Array:
	var result := []
	var mapping: PackedInt32Array = node.get_meta("blendity_surface_slots", PackedInt32Array())
	if mapping.size() != node.mesh.get_surface_count():
		return []
	var decoder = app.meshes.get(key) if app != null else null
	if app != null and (decoder == null or mapping != decoder.slots):
		return []
	for index in mapping.size():
		var slot := mapping[index]
		var mat := node.get_active_material(index) as StandardMaterial3D
		if mat == null or not mat.get_meta("blendity_material", false):
			return []
		if app != null:
			if slot < 0 or slot >= app.slots[key].size():
				return []
			var material_key := int(app.slots[key][slot])
			if app.materials.get(material_key) != mat:
				var handler = client._handlers.get("materials")
				if handler == null:
					return []
				var entry: Dictionary = handler._owned.get(key, {}).get(index, {})
				if entry.get("material") != mat or entry.get("key") != material_key:
					return []
		if node.mesh.surface_get_primitive_type(index) != Mesh.PRIMITIVE_TRIANGLES:
			return []
		var arrays := node.mesh.surface_get_arrays(index)
		var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var positions := []
		for point in vertices:
			positions.append([point.x, point.y, point.z])
		var uv = arrays[Mesh.ARRAY_TEX_UV]
		var uv2 = arrays[Mesh.ARRAY_TEX_UV2]
		result.append({"material_id": mat.get_meta("blendity_material126", ""), "slot": slot,
			"name": mat.resource_name, "positions": positions, "indices": Array(arrays[Mesh.ARRAY_INDEX]),
			"uv": native_uv(uv) if app == null else channel(uv, decoder.uvs[index]),
			"uv2": native_uv(uv2) if app == null else channel(uv2, decoder.uv2s[index]),
			"base": pixels(mat.albedo_texture), "normal": pixels(mat.normal_texture) if mat.normal_enabled else {},
			"rough": pixels(mat.roughness_texture)})
	return result


func snapshot(app) -> Dictionary:
	var rows := []
	walk(scene, rows)
	var links := {}
	for key in app.objects:
		links[str(key)] = str(app.objects[key].get_instance_id())
	var meshes := {}
	for key in [10, 20, 30]:
		var node := app.objects.get(key) as MeshInstance3D
		if node == null or node.mesh == null or not node.is_visible_in_tree() or node.mesh != app.managed_meshes.get(key):
			return {}
		var data := surfaces(app, key, node)
		if data.is_empty():
			return {}
		for surface in data:
			if surface.name in ["Room Walls", "Room Walls Copy"]:
				if surface.base.is_empty() or surface.normal.is_empty() or surface.rough.is_empty():
					return {}
			if stage > 0 and surface.name == "Office Ceiling" and surface.base.is_empty():
				return {}
			if stage == 2 and key == 10 and surface.name == "Stair Finish":
				return {}
		meshes[str(key)] = data
	var tracked := []
	var remaining := []
	for instance in family:
		tracked.append(str(instance))
		if is_instance_id_valid(instance):
			remaining.append(str(instance))
	return {"stage": stage, "request": request, "pid": OS.get_process_id(), "editor": Engine.is_editor_hint(),
		"scene": str(scene.get_instance_id()), "root": str(app.root.get_instance_id()),
		"title": app.root.get_meta("blendity_scene", ""), "binding": client.binding,
		"port": client.peer.get_connected_port(), "counts": app.counts, "commits": commits, "links": links,
		"nodes": rows, "meshes": meshes, "family": tracked, "remaining": remaining}


func reopened() -> Dictionary:
	var root := scene.get_node_or_null("Blendity Live Link")
	if root == null or not root.get_meta("blendity_link", false):
		return {}
	var rows := []
	walk(scene, rows)
	var links := {}
	var meshes := {}
	for row in rows:
		if row.id == 0:
			continue
		var key := str(row.id)
		links[key] = row.instance
		if row.kind == "MeshInstance3D":
			var node := instance_from_id(int(row.instance)) as MeshInstance3D
			if node.mesh == null or not node.is_visible_in_tree():
				return {}
			meshes[key] = surfaces(null, int(row.id), node)
	return {"run": OS.get_environment("ROOM126_TOKEN"), "pid": OS.get_process_id(),
		"editor": Engine.is_editor_hint(), "offline": client == null, "scene": str(scene.get_instance_id()),
		"root": str(root.get_instance_id()), "title": root.get_meta("blendity_scene", ""),
		"links": links, "nodes": rows, "meshes": meshes}
