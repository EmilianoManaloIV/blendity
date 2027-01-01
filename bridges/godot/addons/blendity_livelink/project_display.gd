# SPDX-License-Identifier: GPL-2.0-or-later
# One unowned display per edited instance. Neither the saved mesh nor its
# physics, material resources or slot metadata are changed by previews.
extends RefCounted

const Glb := preload("link_glb.gd")
const MAPS := {"Base Map":"albedo_texture", "Emission Map":"emission_texture",
	"Normal Map":"normal_texture", "Metallic Map":"metallic_texture", "Roughness Map":"roughness_texture"}
var active := {}
var import_status := ""


func _set_visible(node: MeshInstance3D, value: bool) -> void:
	RenderingServer.instance_set_visible(node.get_instance(), value)


func clear(id: int) -> void:
	var proxy = active.get(id)
	active.erase(id)
	if is_instance_valid(proxy):
		var node = proxy.get_parent()
		if node is MeshInstance3D and node.is_inside_tree():
			_set_visible(node, node.is_visible_in_tree())
		proxy.free()


func reset() -> void:
	import_status = ""
	for id in active.keys():
		clear(id)


func _show(id: int, n: MeshInstance3D, mesh: Mesh, surfaces: Array) -> void:
	clear(id)
	var proxy := MeshInstance3D.new()
	proxy.mesh = mesh
	proxy.layers = n.layers
	proxy.gi_mode = GeometryInstance3D.GI_MODE_DISABLED
	proxy.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	for index in surfaces.size():
		proxy.set_surface_override_material(index, surfaces[index])
	n.add_child(proxy, false, Node.INTERNAL_MODE_BACK)
	_set_visible(n, false)
	active[id] = proxy


func _mesh(a, id: int, n: MeshInstance3D, j: Dictionary, bin: PackedByteArray) -> bool:
	var r: Dictionary = j.revision126
	if j.get("id") != id or r.component != "mesh" or r.asset != "" or j.has("skin") or j.has("shapes") or j.has("binding") or j.has("lightmap"):
		return false
	if r.op == "preview" and not a.geometry.allows_preview(a, n, j):
		return false
	if not a.ac.integer(j.get("verts"), 1, 2147483647):
		return false
	var g := Glb.new()
	if not g.read(bin) or g.has_joints or not g.targets.is_empty():
		return false
	for surface in g.vertex_of:
		for vertex in surface:
			if vertex >= j.verts:
				return false
	var keys: PackedInt32Array = a.slots.get(id, PackedInt32Array())
	var surfaces := []
	for slot in g.slots:
		if slot >= keys.size() and not (keys.is_empty() and slot == 0):
			return false
		surfaces.append(a.materials.get(keys[slot]) if not keys.is_empty() else null)
	if j.has("history127") and is_same(j.get("prepare127"), true):
		return r.op == "preview" and not g.static_key.is_empty()
	if r.op == "final":
		if not a._on_mesh(j, bin, g):
			return false
		clear(id)
		return true
	if n.material_override != null or n.material_overlay != null or not a._local_choices(n).is_empty():
		return false
	var mesh := g.build()
	if mesh == null or mesh.get_surface_count() != surfaces.size():
		return false
	_show(id, n, mesh, surfaces)
	return true


static func _route(a, id: int, j: Dictionary) -> Dictionary:
	# Resolve from live bindings. A reused session key or a shared map
	# cannot be authorized by a formerly associated material message.
	var route := {}
	var r: Dictionary = j.revision126
	for owner in a.slots:
		for key in a.slots[owner]:
			var msg: Dictionary = a.material_msgs.get(key, {})
			var maps: Dictionary = msg.get("maps", {})
			for label in maps:
				var entry = maps[label]
				if not entry is Dictionary or entry.get("texture") != j.key:
					continue
				var token = msg.get("material126")
				if owner != id or label not in MAPS or not token is String or token.is_empty() or r.asset != "material_" + token:
					return {}
				if r.component != "map_%d_%s_%s" % [token.length(), token, label.replace(" ", "_")]:
					return {}
				if not j.get("non_color") is bool or entry.get("non_color") != j.non_color:
					return {}
				if not route.is_empty() and route.key != key:
					return {}
				route = {"key":key, "label":label, "token":token, "data":j.non_color}
	return route


func _texture(a, id: int, n: MeshInstance3D, j: Dictionary, bin: PackedByteArray) -> bool:
	if j.get("format") != "png" or not a.ac.integer(j.get("key"), 1, 2147483647) or bin.size() < 24:
		return false
	var route := _route(a, id, j)
	if route.is_empty() or not a.materials.get(route.key) is StandardMaterial3D:
		return false
	if j.has("import_mode") and j.has("importMode"):
		return false
	var mode = j.get("import_mode", j.get("importMode", "automatic"))
	if j.has("import_mode") and j.revision126.op != "final":
		return false
	if mode not in ["automatic", "enforce", "export_only"]:
		return false
	var header := StreamPeerBuffer.new()
	header.big_endian = true
	header.data_array = bin.slice(16, 24)
	var w := header.get_u32()
	var h := header.get_u32()
	if w != j.get("width") or h != j.get("height") or w < 1 or h < 1 or w > 16384 or h > 16384 or w * h > 67108864:
		return false
	var image := Image.new()
	if image.load_png_from_buffer(bin) != OK or image.get_width() != w or image.get_height() != h:
		return false
	# I4 has already encoded the resolved format, compression and dimensions.
	# These are in-memory textures. Never rewrite a native resource or .import.
	var target: StandardMaterial3D = a.materials[route.key]
	var current = target.get(MAPS[route.label])
	var key := int(j.key)
	var previous = a.tex_by_key.get(key)
	var managed: bool = a.texture_routes.get(key) == route and previous != null
	if mode == "export_only":
		clear(id)
		import_status = "PNG received for export only. Godot material unchanged."
		return true
	var local_choice: bool = current != previous if managed else current != null
	if mode == "automatic" and local_choice:
		clear(id)
		import_status = "Kept the local Godot texture override."
		return true
	if image.generate_mipmaps() != OK:
		return false
	var texture := ImageTexture.create_from_image(image)
	if texture == null:
		return false
	texture.resource_name = str(j.get("name", ""))
	if j.revision126.op == "final":
		clear(id)
		a.texture_routes[int(j.key)] = route
		a.tex_by_key[int(j.key)] = texture
		target.set(MAPS[route.label], texture)
		import_status = "PNG %d x %d, %d bytes transferred. Godot ImageTexture." % [texture.get_width(), texture.get_height(), bin.size()]
		# The importer always enables a new normal map. A later false is local.
		if route.label == "Normal Map" and (not managed or mode == "enforce"):
			target.normal_enabled = true
		return true
	if n.mesh == null or n.material_override != null or n.material_overlay != null:
		return false
	var surfaces := []
	var matched := false
	for index in n.mesh.get_surface_count():
		var material := n.get_surface_override_material(index)
		var slot: int = a._surface_slot(n, index)
		if slot >= 0 and slot < a.slots[id].size() and a.slots[id][slot] == route.key:
			if not material is StandardMaterial3D or material != a.materials.get(route.key):
				return false
			material = material.duplicate()
			material.set(MAPS[route.label], texture)
			if route.label == "Normal Map":
				material.set("normal_enabled", true)
			matched = true
		surfaces.append(material)
	if matched:
		_show(id, n, n.mesh, surfaces)
	return matched


func receive(a, id: int, j: Dictionary, bin: PackedByteArray) -> bool:
	var n = a.objects.get(id)
	if not n is MeshInstance3D or n.get_meta("blendity_override", false):
		return false
	if j.get("t") == "mesh":
		return _mesh(a, id, n, j, bin)
	if j.get("t") == "texture":
		return _texture(a, id, n, j, bin)
	return false
