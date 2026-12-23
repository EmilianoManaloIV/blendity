# SPDX-License-Identifier: GPL-2.0-or-later
extends Node

const Runtime = preload("res://addons/blendity_livelink/volumes/runtime.gd")
var actor: CharacterBody3D
var marker: MeshInstance3D
var bound := false
var occupied := false
var report := {"target": "godot", "events": [], "meshes": [], "lights": [], "groups": []}


func _ready() -> void:
	if OS.has_environment("BLENDITY_NONCE"):
		_run.call_deferred()


func _enter(group: String, body: Node) -> void:
	if actor != body or group != report.group:
		return
	occupied = true
	if bound:
		report.events.append("enter")
		marker.show()


func _exit(group: String, body: Node) -> void:
	if actor != body or group != report.group:
		return
	occupied = false
	if bound:
		report.events.append("exit")
		marker.hide()


func _vertices(mesh: Mesh) -> int:
	var count := 0
	for i in mesh.get_surface_count():
		count += mesh.surface_get_arrays(i)[Mesh.ARRAY_VERTEX].size()
	return count


func _inspect(node: Node) -> void:
	if node is Light3D and node.is_visible_in_tree():
		report.lights.append("%s:%s:%.4f" % [node.name, node.get_class(), node.light_energy])
	if node is MeshInstance3D and node.has_meta("blendity_id"):
		var mesh: Mesh = node.mesh
		var levels := [_vertices(mesh)]
		for child in node.get_children():
			if child is MeshInstance3D and child.get_meta("blendity_part", "") == "lod":
				levels.append(_vertices(child.mesh))
		var materials := []
		for i in mesh.get_surface_count():
			var mat: Material = node.get_active_material(i)
			materials.append("%s:%s" % [mat.get_class(), mat.resource_name])
		report.meshes.append({"id": str(node.get_meta("blendity_id")), "lods": levels,
			"geometry": "%s:%d" % [mesh.resource_name, mesh.get_surface_count()],
			"materials": materials, "lighting": "%d:%s" % [node.gi_mode, node.material_override != null]})
	if node is LightmapGI and node.light_data:
		report.lights.append("LightmapGI:" + node.light_data.resource_path)


func _settle() -> void:
	for i in 8:
		await get_tree().physics_frame


func _run() -> void:
	var scene := get_tree().current_scene
	actor = scene.find_child("OfflineActor", true, false)
	marker = scene.find_child("OfflineEffect", true, false)
	var inside: Vector3 = scene.find_child("OfflineInside", true, false).global_position
	var outside := actor.global_position
	var runtime: Node
	for node in scene.find_children("*", "", true, false):
		if node.get_script() == Runtime:
			runtime = node
	var groups: Dictionary = runtime.get_parent().get_meta("blendity_volume_groups")
	for key in groups:
		if groups[key].enabled:
			report.groups.append(str(key))
	report.group = str(marker.get_meta("offline_group", ""))
	report.nonce = OS.get_environment("BLENDITY_NONCE")
	runtime.connect("group_entered", _enter)
	runtime.connect("group_exited", _exit)
	await _settle()
	if not marker.visible and not occupied:
		report.events.append("outside")
	actor.global_position = inside
	await _settle()
	if occupied and not marker.visible:
		report.events.append("unbound")
	actor.global_position = outside
	await _settle()
	if not occupied and not marker.visible:
		report.events.append("reset")
	bound = true
	actor.global_position = inside
	await _settle()
	if occupied and marker.is_visible_in_tree():
		report.events.append("visible")
	var ray := PhysicsRayQueryParameters3D.create(inside, inside + Vector3.DOWN * 5, 0xffffffff, [actor.get_rid()])
	var hit := actor.get_world_3d().direct_space_state.intersect_ray(ray)
	var floor_node: Node = hit.get("collider")
	while floor_node and not floor_node.has_meta("blendity_id"):
		floor_node = floor_node.get_parent()
	report.floor = floor_node != null
	for node in scene.find_children("*", "", true, false):
		_inspect(node)
	await RenderingServer.frame_post_draw
	var image := get_viewport().get_texture().get_image()
	image.convert(Image.FORMAT_RGBA8)
	if image.save_png(OS.get_environment("BLENDITY_FRAME")) != OK:
		get_tree().quit(2)
		return
	actor.global_position = outside
	await _settle()
	if not marker.visible and not occupied:
		report.events.append("restored")
	var output := FileAccess.open(OS.get_environment("BLENDITY_OBSERVATION"), FileAccess.WRITE)
	output.store_string(JSON.stringify(report))
	output.close()
	get_tree().quit()
