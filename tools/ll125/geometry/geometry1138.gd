extends RefCounted

# Constant, linear test textures only.
static func _sample(tex: Texture2D, channel: int, factor: float) -> float:
	if not tex:
		return factor
	var image := tex.get_image()
	if not image or image.is_compressed() or channel < 0 or channel > 3:
		return -1.0
	return image.get_pixel(0, 0)[channel] * factor


static func _read(node: MeshInstance3D) -> Dictionary:
	var mesh := node.mesh
	var xf := node.global_transform
	var d := {"path": str(node.get_path()), "mesh": str(mesh.get_instance_id()),
		"world": [], "materials": [], "slots": [], "p": [], "n": [], "t": [], "uv0": [], "uv2": []}
	for i in 3:
		d.world.append_array([xf.basis.x[i], xf.basis.y[i], xf.basis.z[i], xf.origin[i]])
	for s in mesh.get_surface_count():
		var mat := node.get_active_material(s)
		d.materials.append(mat.resource_name if mat else "")
		if node.name == "b" and mat is StandardMaterial3D:
			var rough := _sample(mat.roughness_texture, mat.roughness_texture_channel, mat.roughness)
			if s == 1:
				d.localRoughness = rough
			elif s == 0:
				d.paint = {"roughness": rough,
					"metallic": _sample(mat.metallic_texture, mat.metallic_texture_channel, mat.metallic),
					"opacity": _sample(mat.albedo_texture, 3, mat.albedo_color.a)}
				if mat.ao_enabled and mat.ao_texture:
					d.paint.occlusion = _sample(mat.ao_texture, mat.ao_texture_channel, 1.0)
		var arr := mesh.surface_get_arrays(s)
		var indices = arr[Mesh.ARRAY_INDEX]
		if indices == null or indices.is_empty():
			indices = range(arr[Mesh.ARRAY_VERTEX].size())
		for j in indices.size():
			var i: int = indices[j]
			if j % 3 == 0:
				d.slots.append(s)
			var p: Vector3 = arr[Mesh.ARRAY_VERTEX][i]
			d.p.append_array([p.x, p.y, p.z])
			if arr[Mesh.ARRAY_NORMAL] != null:
				var n: Vector3 = arr[Mesh.ARRAY_NORMAL][i]
				d.n.append_array([n.x, n.y, n.z])
			if arr[Mesh.ARRAY_TANGENT] != null:
				for k in 4:
					d.t.append(arr[Mesh.ARRAY_TANGENT][i * 4 + k])
			for layer in [Mesh.ARRAY_TEX_UV, Mesh.ARRAY_TEX_UV2]:
				if arr[layer] != null:
					var uv: Vector2 = arr[layer][i]
					d["uv0" if layer == Mesh.ARRAY_TEX_UV else "uv2"].append_array([uv.x, uv.y])
	if mesh.resource_name in ["LOD0", "LOD1"]:
		d.level = int(mesh.resource_name.right(1))
	if node.name == "skin" and node.skin:
		# The surface buffers contain rest positions. Read deformed vertices separately.
		d.p = []
		var baked := node.bake_mesh_from_current_skeleton_pose()
		if baked:
			for p in baked.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]:
				d.p.append_array([p.x, p.y, p.z])
		var skeleton := node.get_node_or_null(node.skeleton) as Skeleton3D
		if skeleton:
			var ids := [-1, -1]
			for bind in node.skin.get_bind_count():
				var bone := node.skin.get_bind_bone(bind)
				if bone < 0:
					bone = skeleton.find_bone(node.skin.get_bind_name(bind))
				if bone < 0:
					continue
				var index := ["root", "tip"].find(String(skeleton.get_bone_name(bone)))
				if index >= 0:
					ids[index] = bind
				if index == 1:
					var delta := skeleton.get_bone_global_pose(bone) * node.skin.get_bind_pose(bind)
					d.tip = [delta.origin.x, delta.origin.y, delta.origin.z]
			var buffers := mesh.surface_get_arrays(0)
			if not ids.has(-1) and buffers[Mesh.ARRAY_BONES] != null:
				d.weights = []
				var count: int = buffers[Mesh.ARRAY_VERTEX].size()
				var stride := int(float(buffers[Mesh.ARRAY_BONES].size()) / count)
				for vertex in count:
					for id in ids:
						var total := 0.0
						for k in range(vertex * stride, (vertex + 1) * stride):
							if buffers[Mesh.ARRAY_BONES][k] == id:
								total += buffers[Mesh.ARRAY_WEIGHTS][k]
						d.weights.append(total)
	return d


static func capture(root: Node, path: String = "") -> Error:
	if path.is_empty():
		path = OS.get_environment("LL1138_OUT")
	if path.is_empty() or FileAccess.file_exists(path):
		return ERR_INVALID_PARAMETER
	var result := {"engine": "Godot"}
	for key in ["a", "b", "modifier", "lod", "skin"]:
		var nodes := root.find_children(key, "MeshInstance3D", true, false)
		if nodes.size() > 1:
			return ERR_ALREADY_EXISTS
		if nodes.size() == 1:
			result[key] = _read(nodes[0])
	var file := FileAccess.open(path, FileAccess.WRITE)
	if not file:
		return FileAccess.get_open_error()
	file.store_string(JSON.stringify(result, "", true, true))
	file.flush()
	return file.get_error()
