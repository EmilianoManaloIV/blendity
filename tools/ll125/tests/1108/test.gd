# SPDX-License-Identifier: GPL-2.0-or-later
# Copy this directory and link_glb.gd + mesh_assets.gd to an empty scratch
# project. Run godot --headless --path <scratch>. Also run the exported
# project with --headless. Require the final PASS line and exit 0.
extends Node

const Decoder = preload("res://link_glb.gd")
const Assets = preload("res://mesh_assets.gd")
const UV0 = [0,0, 1,0, 0,1, 1,0, 0,0, 1,1]
const UV2 = [.125,.125, .375,.125, .125,.375, .875,.625, .875,.875, .625,.625]
var failures := 0
var checks := 0


func check(ok: bool, label: String) -> bool:
	checks += 1
	if not ok:
		failures += 1
		push_error(label)
	return ok


# Two triangles sharing a point, with a different UV island on either side.
func payload(case_name := "") -> PackedByteArray:
	var xyz := [0,0,0, 1,0,0, 0,1,0, 0,0,0, -1,0,0, 0,-1,0]
	if case_name == "changed":
		xyz[3] = 2
	var tangents := [1,0,0,1, 1,0,0,1, 1,0,0,1, 1,0,0,-1, 1,0,0,-1, 1,0,0,-1]
	if case_name == "bad_sign":
		tangents[23] = 0
	var charts := UV2.duplicate()
	if case_name == "nan":
		charts[11] = NAN
	var blocks := [
		PackedFloat32Array(xyz).to_byte_array(),
		PackedFloat32Array([0,0,1, 0,0,1, 0,0,1, 0,0,1, 0,0,1, 0,0,1]).to_byte_array(),
		PackedFloat32Array(UV0).to_byte_array(),
		PackedFloat32Array([0,1,2,0.75 if case_name == "fractional" else 0,3,4]).to_byte_array(),
		PackedInt32Array([0,1,2,3,4,5]).to_byte_array(),
		PackedFloat32Array(charts).to_byte_array(),
		PackedFloat32Array(tangents).to_byte_array(),
	]
	var attrs := {"POSITION":0, "NORMAL":1, "TEXCOORD_0":2, "_VERT":3}
	if case_name != "legacy":
		attrs["TEXCOORD_1"] = 5
		attrs["TANGENT"] = 6
	if case_name in ["panel", "explicit_panel", "collapsed"]:
		# j1138's two split islands. Opposite U directions and opposite W.
		blocks[0] = PackedFloat32Array([0,0,0, -1,0,0, -1,1,0, 0,0,0, -1,1,0, 0,1,0]).to_byte_array()
		blocks[2] = PackedFloat32Array([0,1, 1,1, 1,0, 1,1, 0,0, 1,0]).to_byte_array()
		blocks[3] = PackedFloat32Array([0,1,2,0,2,3]).to_byte_array()
		blocks[4] = PackedInt32Array([0,2,1,3,5,4]).to_byte_array()
		blocks[6] = PackedFloat32Array([-1,0,0,1, -1,0,0,1, -1,0,0,1, 1,0,0,-1, 1,0,0,-1, 1,0,0,-1]).to_byte_array()
		if case_name != "explicit_panel":
			attrs.erase("TANGENT")
		if case_name == "collapsed":
			blocks[2].fill(0)
	var primitive := {"attributes":attrs, "indices":4}
	if case_name == "animated":
		primitive["targets"] = [{"POSITION":1}]
	var views := []
	var accessors := []
	var data := PackedByteArray()
	for i in blocks.size():
		views.append({"buffer":0, "byteOffset":data.size(), "byteLength":blocks[i].size()})
		accessors.append({"bufferView":i, "count":6, "componentType":5125 if i == 4 else 5126,
			"type":["VEC3","VEC3","VEC2","SCALAR","SCALAR","VEC2","VEC4"][i]})
		data.append_array(blocks[i])
	match case_name:
		"short": accessors[5].count = 5
		"overrun": views[5].byteLength -= 4
		"wrong_type": accessors[6].type = "VEC3"
	var json := JSON.stringify({"asset":{"version":"2.0"}, "meshes":[{"primitives":[primitive]}],
		"buffers":[{"byteLength":data.size()}], "bufferViews":views, "accessors":accessors}).to_utf8_buffer()
	while json.size() % 4:
		json.append(32)
	var result := PackedInt32Array([0x46546c67, 2, 28 + json.size() + data.size(),
		json.size(), 0x4e4f534a]).to_byte_array()
	result.append_array(json)
	result.append_array(PackedInt32Array([data.size(), 0x004e4942]).to_byte_array())
	result.append_array(data)
	return result


func check_surface(mesh: ArrayMesh, z: float) -> bool:
	if not check(mesh != null and mesh.get_surface_count() == 1, "one surface"):
		return false
	var a := mesh.surface_get_arrays(0)
	check(a[Mesh.ARRAY_INDEX] == PackedInt32Array([0,2,1,3,5,4]), "clockwise triangles")
	if not check(a[Mesh.ARRAY_TEX_UV2] != null and a[Mesh.ARRAY_TANGENT] != null, "optional channels"):
		return false
	for i in 6:
		check(a[Mesh.ARRAY_TEX_UV][i] == Vector2(UV0[2*i], UV0[2*i+1]), "UV0 corner %d" % i)
		check(a[Mesh.ARRAY_TEX_UV2][i] == Vector2(UV2[2*i], UV2[2*i+1]), "UV2 corner %d" % i)
		check(a[Mesh.ARRAY_TANGENT][4*i+3] == (1 if i < 3 else -1), "sign %d" % i)
	for i in [0,3]:
		check(a[Mesh.ARRAY_VERTEX][i] == Vector3(0,0,z), "split corner %d" % i)
	return true


func check_mirrored_frames() -> bool:
	var missing := Decoder.new()
	var authored := Decoder.new()
	if not check(missing.read(payload("panel")) and authored.read(payload("explicit_panel")), "panel pair"):
		return false
	check(missing._surface_frame(0) == authored.tangents[0], "exact derived directions and signs")
	var a := missing.build().surface_get_arrays(0)
	var b := authored.build().surface_get_arrays(0)
	for channel in [Mesh.ARRAY_TANGENT, Mesh.ARRAY_TEX_UV, Mesh.ARRAY_TEX_UV2, Mesh.ARRAY_INDEX]:
		check(a[channel] != null and a[channel] == b[channel], "exact packed channel %d" % channel)
	check(missing.tangents[0].is_empty(), "render frame kept out of source")
	var rotated := PackedFloat32Array([0,0,0, 0,0,1, 0,1,1, 0,1,0]).to_byte_array()
	check(missing.deform(rotated) and authored.deform(rotated), "rotate mirrored panel")
	check(missing._surface_frame(0) == authored.tangents[0], "regenerate on deformed plane")
	var collapsed := Decoder.new()
	if not check(collapsed.read(payload("collapsed")), "degenerate panel"):
		return false
	check(collapsed._surface_frame(0).is_empty() and collapsed.tangents[0].is_empty(), "no frame on zero UV area")
	return true


func check_updates() -> bool:
	var source := Decoder.new()
	if not check(source.read(payload()), "valid mesh"):
		return false
	check(check_surface(source.build(), 0), "surface check completed")
	for invalid in ["short", "overrun", "wrong_type", "nan", "bad_sign", "fractional"]:
		check(not Decoder.new().read(payload(invalid)), "reject " + invalid)
	var old := Decoder.new()
	if check(old.read(payload("legacy")), "old peer"):
		check(old.uv2s[0].is_empty() and old.tangents[0].is_empty(), "no invented source channels")
		check(old.build().surface_get_arrays(0)[Mesh.ARRAY_TEX_UV2] == null, "no lightmap UV")
	var pose := PackedFloat32Array([0,0,2, 1,0,0, 0,1,0, -1,0,0, 0,-1,0]).to_byte_array()
	check(source.deform(pose), "deform split point")
	check(check_surface(source.build(), 2), "surface check completed")
	pose.encode_float(8, 4)
	check(not source.deform(pose.slice(0,48)), "reject missing vertex")
	check(check_surface(source.build(), 2), "surface check completed")
	pose.encode_float(56, NAN)
	check(not source.deform(pose), "reject invalid pose")
	check(check_surface(source.build(), 2), "surface check completed")
	# A quarter turn about Y puts the old tangent on the new normal.
	var rotated := PackedFloat32Array([0,0,0, 0,0,-1, 0,1,0, 0,0,1, 0,-1,0])
	check(source.deform(rotated.to_byte_array()), "rotate both triangles")
	var frame: PackedFloat32Array = source.tangents[0]
	for i in 6:
		var normal: Vector3 = source.normals[0][i]
		var tangent := Vector3(frame[4*i], frame[4*i+1], frame[4*i+2])
		check(normal.is_equal_approx(Vector3.RIGHT), "rotated normal %d" % i)
		check(tangent.is_normalized(), "unit tangent %d" % i)
		check(is_zero_approx(tangent.dot(normal)), "orthogonal tangent %d" % i)
		check(frame[4*i+3] == (1 if i < 3 else -1), "rotated sign %d" % i)
	return true


func acquire(cache, kind := "") -> ArrayMesh:
	var glb := payload(kind)
	var source := Decoder.new()
	if not check(source.read(glb), "decode " + kind):
		return null
	return cache.acquire(source, glb, ["Lift"] if kind == "animated" else [])


func check_instances() -> bool:
	var cache := Assets.new()
	var first := acquire(cache)
	var second := acquire(cache)
	if not check(first != null and first == second, "static instance sharing"):
		return false
	check(first != acquire(cache, "changed"), "different geometry")
	check(first != acquire(Assets.new()), "independent receivers")
	var animated := acquire(cache, "animated")
	check(animated != null and animated.get_blend_shape_count() == 1 and animated != acquire(cache, "animated"),
		"independent morphs")
	cache.clear()
	check(first != acquire(cache), "independent sessions")
	var scene := Node3D.new()
	for i in 2:
		var node := MeshInstance3D.new()
		node.name = "Copy%d" % i
		scene.add_child(node)
		node.owner = scene
		node.mesh = first if i == 0 else second
		node.position.x = i
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color.RED if i == 0 else Color.BLUE
		node.set_surface_override_material(0, mat)
		var rig := Skeleton3D.new()
		rig.name = "Rig"
		node.add_child(rig)
		rig.owner = scene
		node.skeleton = NodePath("Rig")
		var body := StaticBody3D.new()
		body.name = "Body"
		node.add_child(body)
		body.owner = scene
		var shape := CollisionShape3D.new()
		shape.name = "Collider"
		body.add_child(shape)
		shape.owner = scene
		shape.shape = BoxShape3D.new()
		var lod := MeshInstance3D.new()
		lod.name = "LOD"
		node.add_child(lod)
		lod.owner = scene
		lod.mesh = first
		lod.visibility_range_begin = 10 + i
	var packed := PackedScene.new()
	var file := "user://instances.tscn"
	var saved := packed.pack(scene) == OK and ResourceSaver.save(packed, file) == OK
	scene.free()
	if not check(saved, "save instances"):
		return false
	var reopened := ResourceLoader.load(file, "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	if not check(reopened != null, "reload without cache"):
		return false
	var loaded := reopened.instantiate()
	var a: MeshInstance3D = loaded.get_node("Copy0")
	var b: MeshInstance3D = loaded.get_node("Copy1")
	check(a.mesh == b.mesh and a.position != b.position, "shared mesh and separate transforms")
	check(check_surface(a.mesh, 0), "surface check completed")
	for node in [a,b]:
		var expected := Color.RED if node == a else Color.BLUE
		check(node.get_surface_override_material(0).albedo_color == expected, "material override")
		check(node.get_node(node.skeleton) == node.get_node("Rig"), "own skeleton")
		check(node.get_node("Body/Collider").shape is BoxShape3D, "collision retained")
		var lod: MeshInstance3D = node.get_node("LOD")
		check(lod.mesh == node.mesh and lod.visibility_range_begin == 10 + node.position.x, "LOD retained")
	loaded.free()
	return true


func check_staged() -> bool:
	var cache := Assets.new()
	var applier := {"meshes":{}, "objects":{}, "skins":{3:true}}
	var instances := Node3D.new()
	add_child(instances)
	for i in range(1,5):
		if i == 4:
			cache.ll125_reset()
		var source := Decoder.new()
		if not check(source.read(payload()), "stage mesh"):
			return false
		var node := MeshInstance3D.new()
		instances.add_child(node)
		node.mesh = source.build()
		var mat := StandardMaterial3D.new()
		node.set_surface_override_material(0, mat)
		applier.meshes[i] = source
		applier.objects[i] = node
		cache.ll125_applied(applier, {"t":"mesh", "id":i})
		check(node.get_surface_override_material(0) == mat, "retain local override")
	check(applier.objects[1].mesh == applier.objects[2].mesh, "staged sharing")
	check(applier.objects[1].mesh != applier.objects[3].mesh, "staged skin excluded")
	check(applier.objects[1].mesh != applier.objects[4].mesh, "staged reset")
	instances.free()
	return true


func _ready() -> void:
	check(check_mirrored_frames(), "mirror checks completed")
	check(check_updates(), "update checks completed")
	check(check_instances(), "instance checks completed")
	check(check_staged(), "staged checks completed")
	print("1108 %s (%d checks, %d failed)" % ["PASS" if failures == 0 else "FAIL", checks, failures])
	get_tree().quit(0 if failures == 0 else 1)
