# SPDX-License-Identifier: GPL-2.0-or-later
# Copy into the scratch project beside addons/. Run with a rendering device --script res://test_bake.gd.
extends SceneTree

const Bake := preload("res://addons/blendity_livelink/bake.gd")
const PAGE := "424150310100000002000000000000000000000000000000000000000000000000000000000000000000000000000000000000400000000000000000000000000000803f00000000"

var failed := false


func check(condition: bool, label: String) -> void:
	if not condition:
		push_error(label)
		failed = true


func _initialize() -> void:
	var job := Bake.new()
	var page := PAGE.hex_decode()
	var binding := "BAB1".to_ascii_buffer()
	binding.resize(56)
	binding.encode_s64(4, 0x0f75d26558ca5ea1)
	binding.encode_s64(12, 11)
	binding.encode_s64(20, 12)
	binding.encode_s64(28, 13)
	binding.encode_float(36, 16)
	binding.encode_float(40, 1)
	binding.encode_float(44, 1)
	binding.encode_float(48, 0)
	binding.encode_float(52, 0)
	var scene := Node3D.new()
	var gi := LightmapGI.new()
	scene.add_child(gi)
	gi.owner = scene
	var node := MeshInstance3D.new()
	scene.add_child(node)
	node.owner = scene
	node.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3.UP, Vector3.RIGHT, Vector3.ZERO])
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	node.mesh = mesh
	check(job.preview(node, page, binding, binding, false).route == "live", "missing UV2")
	mesh.clear_surfaces()
	arrays[Mesh.ARRAY_TEX_UV2] = PackedVector2Array([Vector2.ZERO, Vector2.ONE, Vector2.DOWN])
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	check(job.preflight(scene, gi, false).route == "live", "no facilities")
	gi.light_data = LightmapGIData.new()
	check(job.preflight(scene, gi, true).route == "keep", "native override")
	gi.light_data = null
	check(job.begin(scene, gi, true, false, "a").route == "live", "confirmation")
	job.cancel()
	check(job.finish("a").route == "live", "cancelled job")
	var decoded := job.decode(page, binding, binding)
	binding[12] += 1
	check(job.material_for(node, decoded, binding, true).route == "live", "in-place revision change")
	binding[12] -= 1
	var body := AnimatableBody3D.new()
	body.add_child(node.duplicate())
	check(job.preview(body.get_child(0), page, binding, binding, false).route == "live", "moving body")
	body.free()
	check(job.begin(scene, gi, true, true, "a", "user://old.lmbake", true).route == "live", "unsafe destination")
	node.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
	check(job.preview(node, page, binding, binding, false).route == "live", "dynamic mesh")
	node.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	var stale := binding.duplicate()
	stale[12] += 1
	check(job.decode(page, binding, stale).route == "live", "stale binding")
	check(job.decode(page, binding, binding, func(): return true).route == "live", "cancel")
	var bad := page.duplicate()
	bad[48] ^= 1
	check(job.decode(bad, binding, binding).route == "live", "hash")
	bad = page.duplicate()
	bad[12] = 1
	check(job.decode(bad, binding, binding).reason.contains("Direction"), "direction")
	var result := job.preview(node, page, binding, binding, true)
	check(result.route == "preview" and node.material_override == null, "preview only")
	if result.route == "preview":
		node.material_override = result.material
		check(job.preview(node, page, binding, binding, true).route == "live", "override")
		var camera := Camera3D.new()
		scene.add_child(camera)
		camera.owner = scene
		camera.position = Vector3(0.5, 0.5, 1)
		var lamp := DirectionalLight3D.new()
		scene.add_child(lamp)
		lamp.owner = scene
		lamp.light_energy = 8
		var packed := PackedScene.new()
		var path := "user://preview1111.scn"
		if "--stage-export" in OS.get_cmdline_user_args():
			path = "res://preview1111.scn"
			if FileAccess.file_exists(path):
				push_error("Choose a fresh scratch project for the export fixture.")
				scene.free()
				quit(1)
				return
		check(packed.pack(scene) == OK and ResourceSaver.save(packed, path) == OK, "save")
		var reopened := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
		if reopened:
			var copy := reopened.instantiate()
			var material: ShaderMaterial = copy.get_child(1).material_override
			check(material.get_shader_parameter("top_left_uv2"), "UV2 convention")
			var texture: ImageTexture = material.get_shader_parameter("linear_page")
			var image := texture.get_image()
			check(image.get_pixel(0, 0).r == 2 and image.get_pixel(0, 1).g == 1, "linear HDR rows")
			copy.free()
		else:
			check(false, "reopen")
	scene.free()
	print("1111 failed" if failed else "1111 passed")
	quit(1 if failed else 0)
