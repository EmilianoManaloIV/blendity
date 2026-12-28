# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends EditorScript

const Bake := preload("res://addons/blendity_livelink/bake.gd")


func pair(name: String, extension: String) -> PackedByteArray:
	return FileAccess.get_file_as_bytes("res://Probe1131/" + name + "." + extension)


func _run() -> void:
	var scene := EditorInterface.get_edited_scene_root()
	if scene == null or scene.scene_file_path != "res://Room1131.tscn":
		push_error("Open the saved scratch Room1131 scene.")
		return
	var gi := scene.get_node("LightmapGI") as LightmapGI
	var node := scene.get_node("Probe") as MeshInstance3D
	var job := Bake.new()
	var guard := LightmapGI.new()
	guard.light_data = LightmapGIData.new()
	var protected_result := job.preflight(scene, guard, true, true)
	guard.free()
	var native := job.preflight(scene, gi, FileAccess.file_exists("res://Probe1131/lightmapper.confirmed"), true)
	var page := pair("Room", "bap")
	var binding := pair("Room", "bab")
	var preview := job.preview(node, page, binding, binding, true)
	if preview.route != "preview":
		push_error(str(preview))
		return
	var texture: ImageTexture = preview.material.get_shader_parameter("linear_page")
	var image := texture.get_image()
	if image.get_pixel(0, 0).r != 2 or image.get_pixel(0, 1).g != 1:
		push_error("Linear atlas rows changed")
		return
	var current := binding.duplicate()
	current.encode_s64(28, 14)
	var stale := job.decode(page, binding, current)
	var reasons := PackedStringArray()
	for name in ["Direction", "Mask"]:
		var optional := pair(name, "bab")
		var answer := job.decode(pair(name, "bap"), optional, optional)
		if answer.route != "live":
			push_error("Unexpected optional channel acceptance")
			return
		reasons.append(answer.reason)
	var profiles := {"forward_plus": "Forward+", "mobile": "Mobile", "gl_compatibility": "Compatibility"}
	var profile: String = profiles[RenderingServer.get_current_rendering_method()]
	print("|".join(["BAKE1131", "Godot/" + profile, native.get("reason", native.route),
			protected_result.reason, preview.route, stale.reason, reasons[0], reasons[1]]))
