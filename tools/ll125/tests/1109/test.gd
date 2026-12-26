# SPDX-License-Identifier: GPL-2.0-or-later
# Copy this script into the isolated Godot project containing addons/.
extends SceneTree

const Materials = preload("res://addons/blendity_livelink/materials.gd")

var failed := false


class Applier:
	var objects := {}
	var materials := {}
	var tex_by_key := {}

	func _has_role(node: Node, role: String) -> bool:
		return node.name == role


func check(ok: bool, message: String) -> void:
	if not ok:
		push_error(message)
		failed = true


func _initialize() -> void:
	var profile := RenderingServer.get_current_rendering_method()
	var image := Image.create(2, 2, false, Image.FORMAT_RGBA8)
	image.fill(Color8(128, 64, 255, 127))
	var tex := ImageTexture.create_from_image(image)
	var s := {"version": 1, "alpha": 1, "double_sided": true, "emission_strength": 3,
			"maps": {"base_color": {"texture": tex}, "emission": {"texture": tex},
			"metallic": {"texture": tex, "component": 2},
			"roughness": {"texture": tex, "component": 1},
			"occlusion": {"texture": tex}, "normal": {"texture": tex}}}
	var native = Materials.build(s, profile).material
	check(native is StandardMaterial3D, "expected native PBR")
	check(native.metallic_texture_channel == BaseMaterial3D.TEXTURE_CHANNEL_BLUE, "blue")
	check(native.roughness_texture_channel == BaseMaterial3D.TEXTURE_CHANNEL_GREEN, "green")
	check(native.ao_enabled and native.normal_enabled, "AO and normal")
	check(native.cull_mode == BaseMaterial3D.CULL_DISABLED, "two sided")
	check(native.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR, "mask")
	check(native.emission_energy_multiplier == 3 and native.emission_texture == tex, "glow")
	var affine := {"scale": [2, 3], "offset": [0.1, 0.25], "radians": PI / 2}
	var uv := Materials._transform(affine) * Vector2(0.25, 0.75)
	check(uv.is_equal_approx(Vector2(-0.65, 0.25)), "UV transform")
	s.maps.opacity = {"texture": tex, "component": 3}
	s.maps.normal.flip_green = true
	s.maps.detail_color = {"texture": tex}
	s.maps.detail_normal = {"texture": tex}
	s.maps.seam_a = {"texture": tex, "component": 1}
	s.maps.seam_b = {"texture": tex, "component": 2, "uv": 1}
	s.neighbor_color = [0.5, 0, 0]
	check(not Materials.build(s, profile).ok, "ambiguous seam")
	s.seam_side = "b"
	var fallback = Materials.build(s, profile).material
	check(fallback is ShaderMaterial, "expected shader")
	var code: String = fallback.shader.code
	check("tex_seam_b : repeat_enable" in code and "tex_seam_a" not in code, "linear B")
	check("0.5 * p_seam_b.b" in code and "base.a * p_opacity.a" in code, "independent mask")
	check("mix(vec3(1.0), p_detail_color.rgb, 0.0)" in code, "default black detail mask")
	check("UV2.x" in code and "1.0 - p_normal.g" in code, "second UV and green")
	check("ALPHA_SCISSOR_THRESHOLD" in code and "cull_disabled" in code, "shader cutout")
	s.maps.detail_mask = {"texture": tex, "component": 2}
	var layered = Materials.build(s, profile).material
	check("mix(vec3(1.0), p_detail_color.rgb, p_detail_mask.b)" in layered.shader.code, "detail weight")
	s.maps.opacity.srgb = true
	check(not Materials.build(s, profile).ok, "reject sRGB opacity")
	var path := "user://1109-%s.res" % OS.get_process_id()
	check(ResourceSaver.save(fallback, path) == OK, "save")
	var restored = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	check(restored is ShaderMaterial and restored.shader.code == code, "shader reload")
	check(restored.get_shader_parameter("tex_seam_b") is Texture2D, "texture reload")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	var a := MeshInstance3D.new()
	var b := MeshInstance3D.new()
	a.mesh = QuadMesh.new()
	b.mesh = a.mesh
	a.set_surface_override_material(0, native)
	b.set_surface_override_material(0, native)
	var receiver := Materials.new()
	receiver.ll125_features(profile)
	var scene := Applier.new()
	scene.objects[1] = a
	scene.materials[3] = native
	scene.tex_by_key[4] = tex
	var j := {"t": "ll125_material", "id": 1, "surface": 0, "key": 3, "revision": 1,
			"slot": {"version": 1, "alpha": 2, "maps": {"opacity": {"texture": 4}}}}
	var lod := MeshInstance3D.new()
	lod.name = "lod"
	a.add_child(lod)
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3.ZERO, Vector3.RIGHT, Vector3.UP])
	var no_uv := ArrayMesh.new()
	no_uv.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	lod.mesh = no_uv
	lod.set_surface_override_material(0, native)
	check(not receiver._apply(scene, j).is_empty(), "LOD missing UV")
	check(a.get_surface_override_material(0) == native, "atomic rejection")
	arrays[Mesh.ARRAY_TEX_UV] = PackedVector2Array([Vector2.ZERO, Vector2.RIGHT, Vector2.UP])
	var no_tangent := ArrayMesh.new()
	no_tangent.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	lod.mesh = no_tangent
	lod.set_surface_override_material(0, native)
	j.slot.maps.normal = {"texture": 4}
	check(not receiver._apply(scene, j).is_empty(), "LOD missing tangent")
	j.slot.maps.erase("normal")
	lod.mesh = a.mesh
	lod.set_surface_override_material(0, native)
	receiver.ll125_receive(scene, j, PackedByteArray())
	check(lod.get_surface_override_material(0) == a.get_surface_override_material(0), "LOD update")
	var first := a.get_surface_override_material(0)
	check(first is ShaderMaterial and b.get_surface_override_material(0) == native, "isolation")
	a.set_surface_override_material(0, native)
	receiver.ll125_applied(scene, {"t": "deform", "id": 1})
	check(a.get_surface_override_material(0) == first, "deform rebind")
	check(first.has_meta("blendity_material"), "1107 ownership")
	var pair := ArrayMesh.new()
	pair.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	pair.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	a.mesh = pair
	var sibling := StandardMaterial3D.new()
	scene.materials[6] = sibling
	for event in ["object", "material", "texture"]:
		a.set_surface_override_material(0, native)
		a.set_surface_override_material(1, sibling)
		receiver.ll125_applied(scene, {"t": event, "id": 1, "key": 6})
		check(a.get_surface_override_material(0) == first, event + " rebind")
		check(a.get_surface_override_material(1) == sibling, "unrelated surface")
	check(not receiver._apply(scene, j).is_empty(), "duplicate")
	var plural := j.duplicate(true)
	plural.t = "ll125_materials"
	plural.feature = "materials"
	plural.owner = "1"
	for invalid in ["01", "-1", "0", "1.1", "9223372036854775808"]:
		plural.revision = invalid
		check(receiver._apply(scene, plural) == "Invalid material revision", "reject " + invalid)
	plural.revision = "1"
	check(receiver._apply(scene, plural) == "Stale material revision", "cross-alias replay")
	plural.owner = "2"
	check(receiver._apply(scene, plural) == "Material owner mismatch", "wrong owner")
	j.revision = 2
	j.slot.maps.opacity.texture = 5
	check(not receiver._apply(scene, j).is_empty(), "unresolved")
	check(first == a.get_surface_override_material(0), "last good")
	scene.tex_by_key[5] = tex
	check(receiver._apply(scene, j).is_empty(), "retry")
	var local := StandardMaterial3D.new()
	a.set_surface_override_material(0, local)
	j.revision = 3
	check(not receiver._apply(scene, j).is_empty(), "local override")
	check(a.get_surface_override_material(0) == local, "local preserved")
	a.free()
	b.free()
	print("1109 ", profile, " failed=", failed)
	quit(1 if failed else 0)
