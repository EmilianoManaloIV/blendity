# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch project only. Stage dependencies as described in NATIVE.md.
extends SceneTree

const Decoder = preload("res://link_glb.gd")
const Assets = preload("res://mesh_assets.gd")
const Probe = preload("res://geometry1138.gd")

var panels: Array[MeshInstance3D] = []


func _initialize() -> void:
	call_deferred("_measure")


func _finish(status: int) -> void:
	# Keep overrides alive while the dummy renderer releases both instances.
	var retained: Array[Material] = []
	for panel in panels:
		for slot in panel.get_surface_override_material_count():
			retained.append(panel.get_active_material(slot))
		panel.free()
	panels.clear()
	print("released panels with ", retained.size(), " materials held")
	quit(status)


func _measure() -> void:
	var explicit := OS.get_cmdline_user_args().has("explicit")
	var cache := Assets.new()
	var glb := FileAccess.get_file_as_bytes("res://frames.glb" if explicit else "res://panel.glb")
	for key in ["a", "b"]:
		var decoder := Decoder.new()
		if not decoder.read(glb):
			_finish(2)
			return
		var panel := MeshInstance3D.new()
		panel.name = key
		root.add_child(panel)
		panels.append(panel)
		panel.mesh = cache.acquire(decoder, glb, [])
		if not panel.mesh or panel.mesh.get_surface_count() != 2:
			_finish(3)
			return
		if key == "b":
			panel.position.x = -3
		for slot in 2:
			var material := StandardMaterial3D.new()
			material.resource_name = "paint" if slot == 0 else ("trim" if key == "a" else "local")
			material.roughness = .4 if slot == 0 else .75
			material.metallic = .8
			material.albedo_color = Color(1, 1, 1, .6)
			panel.set_surface_override_material(slot, material)
	var status := Probe.capture(root, "res://base2.json" if explicit else "res://baseline.json")
	print("baseline ", status)
	if status != OK:
		_finish(status)
		return
	var a := panels[0]
	a.transform = Transform3D(Vector3(0, -2, 0), Vector3(1, 0, 0), Vector3.BACK, Vector3(-1, 2, 3))
	var accent := StandardMaterial3D.new()
	accent.resource_name = "accent"
	a.set_surface_override_material(0, accent)
	status = Probe.capture(root, "res://edit2.json" if explicit else "res://edited.json")
	print("edited ", status)
	if explicit:
		await process_frame
	_finish(status)
