# SPDX-License-Identifier: GPL-2.0-or-later
## Scratch campaign only. Inspect applied resources, never the incoming message cache.
extends RefCounted

var control: MeshInstance3D
var victim := ""


func install(parent: Node3D) -> void:
	control = MeshInstance3D.new()
	control.name = "LocalReadbackControl"
	control.position = Vector3(-9.75, 1.5, 2.25)
	control.mesh = BoxMesh.new()
	var local_material := StandardMaterial3D.new()
	local_material.albedo_color = Color(0.27, 0.41, 0.73)
	control.material_override = local_material
	parent.add_child(control)


func _local(row: Dictionary, parent: Node) -> void:
	if not is_instance_valid(control) or control.get_parent() != parent or not control.is_inside_tree():
		return
	if not control.mesh is BoxMesh or not control.material_override is StandardMaterial3D:
		return
	var color: Color = (control.material_override as StandardMaterial3D).albedo_color
	var observed := [str(control.get_path()), str(control.get_instance_id()),
		str(control.global_transform), str((control.mesh as BoxMesh).size), color.to_html(), control.visible]
	row.native.control = observed
	row.local = JSON.stringify(observed).sha256_text()


func _surface_data(box: MeshInstance3D, row: Dictionary) -> void:
	var mesh := box.mesh
	if not mesh is ArrayMesh or mesh.get_surface_count() == 0:
		return
	var m: Dictionary = row.measurements
	m.box_id = str(box.get_meta("blendity_id"))
	row.native.mesh_instance = str(mesh.get_instance_id())
	row.native.surfaces = mesh.get_surface_count()
	var material := box.get_active_material(0)
	if material is BaseMaterial3D:
		var c: Color = material.albedo_color
		row.native.albedo_srgb = [c.r, c.g, c.b, c.a]
		var linear := c.srgb_to_linear()
		m.rgb = [linear.r, linear.g, linear.b]
	var points := []
	var chart := []
	var indices := []
	for surface in range(mesh.get_surface_count()):
		var arrays := mesh.surface_get_arrays(surface)
		if arrays.size() != Mesh.ARRAY_MAX:
			return
		var vertices = arrays[Mesh.ARRAY_VERTEX]
		if not vertices is PackedVector3Array or vertices.is_empty():
			return
		for p in vertices:
			points.append([p.x, p.y, p.z])
		var uv = arrays[Mesh.ARRAY_TEX_UV2]
		if uv != null:
			if not uv is PackedVector2Array or uv.size() != vertices.size():
				return
			for pair in uv:
				chart.append([pair.x, pair.y])
		elif mesh.surface_get_format(surface) & Mesh.ARRAY_FORMAT_TEX_UV2:
			return
		var triangles = arrays[Mesh.ARRAY_INDEX]
		indices.append(Array(triangles) if triangles != null else [])
	row.native.indices = indices
	m.positions = points
	m.uv2 = chart


func _group(root: Node, folder: String, row: Dictionary) -> void:
	var applied = root.get_meta("blendity_volume_groups", {})
	if not applied is Dictionary:
		return
	row.native.groups = {}
	for key in applied:
		row.native.groups[key] = applied[key].get("enabled")
	var path := folder + "source1.json"
	if not FileAccess.file_exists(path):
		return
	var source = JSON.parse_string(FileAccess.get_file_as_string(path))
	if not source is Dictionary or not source.get("measurements") is Dictionary:
		return
	# Only select the group. Return the actual key and value from Godot metadata.
	var selector = source.measurements.get("group_id")
	for key in applied:
		if key == selector and applied[key].get("enabled") is bool:
			row.measurements.group_id = key
			row.measurements.enabled = applied[key].enabled


func observe(client, folder: String, row: Dictionary) -> void:
	row.measurements = {}
	row.native = {"received":client.messages, "synced":client._synced,
		"staging":client._stage != null, "binding":client.binding.duplicate()}
	row.seq = Engine.get_process_frames()
	row.peer = client.binding.peer
	row.binding = client.binding.scene
	row.profile = client._renderer()
	_local(row, client.scene_parent)
	var applier = client.applier
	if not client.connected() or not client._synced or client._stage != null:
		return
	_group(applier.root, folder, row)
	var m: Dictionary = row.measurements
	var names := {}
	for id in applier.objects:
		var node = applier.objects[id]
		if not is_instance_valid(node) or not node.is_inside_tree() or node.is_queued_for_deletion():
			continue
		if node.get_meta("blendity_id", -1) != id:
			continue
		var label := str(node.name)
		if label.begins_with("LL1130"):
			if names.has(label):
				row.native.ambiguous = label
				return
			names[label] = node
	var box = names.get("LL1130Box")
	if box is MeshInstance3D:
		var p: Vector3 = box.global_position
		row.native.world = [p.x, p.y, p.z]
		m.x = absf(p.x)
		_surface_data(box, row)
	for label in ["LL1130Camera", "LL1130Light"]:
		if not names.has(label):
			continue
		for child in names[label].get_children():
			if not child.get_meta("blendity_part", false) or child.is_queued_for_deletion():
				continue
			if label == "LL1130Camera" and child is Camera3D:
				row.native.camera_mode = child.keep_aspect
				if child.keep_aspect == Camera3D.KEEP_HEIGHT:
					m.fov = child.fov
			if label == "LL1130Light" and child is Light3D:
				m.intensity = child.light_energy
	if names.has("LL1130Delete"):
		victim = str(names.LL1130Delete.get_meta("blendity_id"))
		m.victim_id = victim
	elif not victim.is_empty() and not applier.objects.has(int(victim)):
		for child in applier.root.find_children("*", "Node3D", true, false):
			if str(child.get_meta("blendity_id", -1)) == victim or child.name == "LL1130Delete":
				return
		m.victim_id = null
