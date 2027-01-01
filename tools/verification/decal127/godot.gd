# SPDX-License-Identifier: GPL-2.0-or-later
extends "res://scene126_test.gd"


func replay(client: Client, name: String) -> void:
	var wire := FileAccess.open("res://" + name, FileAccess.READ)
	while wire.get_position() < wire.get_length():
		var header: Dictionary = JSON.parse_string(wire.get_line())
		var bytes := wire.get_buffer(int(header.get("bin", 0)))
		check(send(client, header, bytes), "receive " + header.t)


func inspect_mesh(obj: MeshInstance3D, overlay: bool, side: int, moved := false) -> void:
	var mat := obj.get_active_material(0) as StandardMaterial3D
	if not check(mat != null and mat.albedo_texture != null, "texture assigned"):
		return
	check(mat.transparency == (BaseMaterial3D.TRANSPARENCY_ALPHA if overlay else BaseMaterial3D.TRANSPARENCY_DISABLED), "alpha mode")
	var arrays := obj.mesh.surface_get_arrays(0)
	check(arrays[Mesh.ARRAY_INDEX].size() == 12 and arrays[Mesh.ARRAY_TEX_UV].size() == 6, "bent surface")
	check(overlay or arrays[Mesh.ARRAY_TEX_UV2].size() == 6, "host lightmap UV")
	var image := mat.albedo_texture.get_image()

	check(image.get_width() == side, "image size")
	if side == 16:
		check(image.get_pixel(12 if moved else 3, 4).r > 0.9, "asymmetric mark")
		check(is_equal_approx(image.get_pixel(7, 6).a, 128.0 / 255 if overlay else 1.0), "edge alpha")
		check(image.get_pixel(12, 4).a == 0 if overlay else image.get_pixel(3 if moved else 12, 4).r < 0.2, "clear corner")
	else:
		check(image.get_pixel(3, 4).r < 0.2, "original unchanged")


func run() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	replay(client, "place.bin")
	var objects: Dictionary = client.applier.objects
	inspect_mesh(objects[1], true, 16)
	inspect_mesh(objects[2], false, 16)
	inspect_mesh(objects[3], false, 8)
	var initial: Vector3 = objects[1].mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX][0]
	replay(client, "move.bin")
	await process_frame
	var updated: Vector3 = objects[1].mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX][0]
	check(is_equal_approx(initial.distance_to(updated), .25), "movement")
	inspect_mesh(objects[2], false, 16, true)
	inspect_mesh(objects[3], false, 8)
	replay(client, "remove.bin")
	check(not objects.has(1), "removed")
	inspect_mesh(objects[2], false, 8)
	inspect_mesh(objects[3], false, 8)
	var path := "res://Decal.tscn"
	var saved := PackedScene.new()
	check(saved.pack(holder) == OK and ResourceSaver.save(saved, path) == OK, "saved")
	var restored: Node = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE).instantiate()
	for key in [2, 3]:
		var target := restored.get_node(holder.get_path_to(objects[key])) as MeshInstance3D
		inspect_mesh(target, false, 8)
	restored.queue_free()
	holder.queue_free()
	await process_frame
	print("Godot decals ", checks, " checks ", failures, " failures")
	quit(int(failures > 0))
