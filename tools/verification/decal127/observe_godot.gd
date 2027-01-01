# SPDX-License-Identifier: GPL-2.0-or-later
extends "res://scene126_test.gd"


func replay(client: Client, name: String) -> void:
	var wire := FileAccess.open("res://" + name, FileAccess.READ)
	while wire.get_position() < wire.get_length():
		var header: Dictionary = JSON.parse_string(wire.get_line())
		var bytes := wire.get_buffer(int(header.get("bin", 0)))
		check(send(client, header, bytes), "receive " + header.t)
	client.applier.flush()


func signature(obj: MeshInstance3D, overlay: bool) -> Array:
	var mat := obj.get_active_material(0) as StandardMaterial3D
	if not check(mat != null and mat.albedo_texture != null, "texture assigned"):
		return [Vector3.ZERO, null]
	check(mat.transparency == (BaseMaterial3D.TRANSPARENCY_ALPHA if overlay else BaseMaterial3D.TRANSPARENCY_DISABLED), "alpha mode")
	var arrays := obj.mesh.surface_get_arrays(0)
	check(arrays[Mesh.ARRAY_INDEX].size() > 0 and arrays[Mesh.ARRAY_TEX_UV].size() > 0, "geometry and UV")
	var image := mat.albedo_texture.get_image()
	var center := obj.global_transform * obj.mesh.get_aabb().get_center()
	var hash_value := hash(image.get_data())
	print("Observed ", obj.name, " ", center, " ", image.get_size(), " ", hash_value)
	return [center, hash_value]


func check_restored(obj: MeshInstance3D, expected: Dictionary) -> void:
	if expected.is_empty():
		return
	var mat := obj.get_active_material(0) as StandardMaterial3D
	if not check(mat != null, "restored host material"):
		return
	var c: Array = expected.color
	var color := Color(c[0], c[1], c[2], c[3]).linear_to_srgb()
	if expected.has("rgba"):
		if not check(mat.albedo_texture != null, "restored host texture"):
			return
		var image := mat.albedo_texture.get_image()
		var side := int(expected.side)
		var rgba: Array = expected.rgba
		var pixel := Color8(rgba[0], rgba[1], rgba[2], rgba[3])
		if not check(image.get_size() == Vector2i(side, side), "restored host image size"):
			return
		for y in range(side):
			for x in range(side):
				if not check(image.get_pixel(x, y).is_equal_approx(pixel), "restored host pixel"):
					return
	else:
		check(mat.albedo_texture == null, "host composite removed")
	check(mat.albedo_color.is_equal_approx(color), "restored host color")
	check(is_equal_approx(mat.metallic, expected.metallic), "restored host metallic")
	check(is_equal_approx(mat.roughness, expected.roughness), "restored host roughness")
	check(mat.transparency == BaseMaterial3D.TRANSPARENCY_DISABLED, "restored host opacity")


func run() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	var meta: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://capture.json"))
	var overlay := int(meta.overlay)
	var host := int(meta.host)
	replay(client, "place.bin")
	var objects: Dictionary = client.applier.objects
	check(objects.size() == 3, "three visible objects")
	var first := signature(objects[overlay], true)
	var initial := signature(objects[host], false)
	replay(client, "move.bin")
	var second := signature(objects[overlay], true)
	var changed := signature(objects[host], false)
	check(first[0] != second[0], "overlay moved")
	check(changed[1] != null and initial[1] != changed[1], "host composite changed")
	replay(client, "remove.bin")
	check(objects.size() == 2 and not objects.has(overlay) and objects.has(host), "removed while host survives")
	check_restored(objects[host], meta.get("restored", {}))
	var path := "res://Reopened.tscn"
	var saved := PackedScene.new()
	check(saved.pack(holder) == OK and ResourceSaver.save(saved, path) == OK, "saved")
	var restored: Node = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE).instantiate()
	var target := restored.get_node(holder.get_path_to(objects[host])) as MeshInstance3D
	if check(target != null and target.mesh != null, "reopened host"):
		check_restored(target, meta.get("restored", {}))
	restored.queue_free()
	holder.queue_free()
	await process_frame
	print("Godot decals ", checks, " checks ", failures, " failures")
	quit(int(failures > 0))
