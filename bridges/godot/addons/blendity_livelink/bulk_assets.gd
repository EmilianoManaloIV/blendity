# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const Glb := preload("link_glb.gd")
const Materials := preload("materials.gd")
const CHANNELS := ["base_color", "emission", "detail_color", "normal", "detail_normal",
	"metallic", "roughness", "occlusion", "opacity", "detail_mask", "height", "seam_a", "seam_b"]
var entries := {}
var owners := {}
var instances := {}


static func identifier(value) -> bool:
	return value is String and value.length() <= 19 and value.is_valid_int() and int(value) > 0 and str(int(value)) == value


static func matrix(node: Node3D, root: Node) -> PackedFloat32Array:
	var t := Transform3D.IDENTITY
	while node != root:
		if not node is Node3D or node.top_level or not node.visible:
			return PackedFloat32Array()
		t = node.transform * t
		node = node.get_parent() as Node3D
	if not t.is_finite() or t.basis.determinant() == 0:
		return PackedFloat32Array()
	var out := PackedFloat32Array()
	for col in [t.basis.x, t.basis.y, t.basis.z, t.origin]:
		out.append_array([col.x, col.y, col.z, 0.0])
	# Convert both world and local bases from glTF back to Blendity.
	for i in [1, 2, 4, 8, 12]:
		if out[i] != 0:
			out[i] = -out[i]
	out[15] = 1
	return out


static func snapshot(node: MeshInstance3D) -> Dictionary:
	var surfaces := []
	for i in node.get_surface_override_material_count():
		surfaces.append(node.get_surface_override_material(i))
	return {"mesh":node.mesh, "override":node.material_override, "materials":surfaces}


static func matches(node: MeshInstance3D, state: Dictionary) -> bool:
	if not is_instance_valid(node) or node.is_queued_for_deletion() or node.mesh != state.mesh:
		return false
	if node.material_override != state.override or node.get_surface_override_material_count() != state.materials.size():
		return false
	for index in state.materials.size():
		if node.get_surface_override_material(index) != state.materials[index]:
			return false
	return true


static func eligible(applier, id: int) -> MeshInstance3D:
	var node := applier._alive(id) as MeshInstance3D
	if node == null or node.skin != null or not node.mesh is ArrayMesh or node.material_overlay:
		return null
	if not applier.static_owners.has(id) or not applier.meshes.has(id) or applier.meshes[id].static_key.is_empty():
		return null
	if node.get_meta("blendity_override", false) or node.owner != applier.owner_node or not node.scene_file_path.is_empty():
		return null
	for mat in snapshot(node).materials:
		if mat != null and not applier._managed_material(mat):
			return null
	return node


static func _texture(data: PackedByteArray) -> Dictionary:
	var nl := data.find(10)
	if nl < 0 or nl > 32:
		return {}
	var parts := data.slice(0, nl).get_string_from_ascii().split(" ")
	if parts.size() != 3 or not identifier(parts[0]) or not identifier(parts[1]) or parts[2] not in ["0", "1"]:
		return {}
	var width := int(parts[0])
	var height := int(parts[1])
	if width > 4096 or height > 4096 or width * height * 4 != data.size() - nl - 1:
		return {}
	var img := Image.create_from_data(width, height, false, Image.FORMAT_RGBA8, data.slice(nl + 1))
	return {"texture":ImageTexture.create_from_image(img), "srgb":parts[2] == "1"}


static func _create(item: Dictionary, applier) -> Dictionary:
	var text = item.get("hex")
	if not text is String or text.is_empty() or text.length() % 2 or text.length() > 57344:
		return {}
	var data: PackedByteArray = text.hex_decode()
	if data.hex_encode() != text:
		return {}
	var result := {"bytes":data.size(), "kind":item.get("kind")}
	match result.kind:
		"geometry":
			var source := Glb.new()
			if not source.read(data) or source.static_key.is_empty():
				return {}
			result.source = source
			result.mesh = applier.mesh_assets.acquire(source, data)
		"texture":
			var texture := _texture(data)
			if texture.is_empty():
				return {}
			result.merge(texture)
		"material":
			var spec = JSON.parse_string(data.get_string_from_utf8())
			if not spec is Dictionary or not spec.get("channels") is Array or not spec.get("ll125_surface") is Dictionary:
				return {}
			result.spec = spec
		_:
			return {}
	return result


static func _material(key: String, cache: Dictionary) -> Material:
	var ids := key.split("/")
	var template: Dictionary = cache.get(ids[0], {})
	if not template.has("spec") or template.spec.channels.size() != ids.size() - 1:
		return null
	var slot: Dictionary = template.spec.ll125_surface.duplicate(true)
	var maps = slot.get("maps")
	if not maps is Array or maps.size() != CHANNELS.size():
		return null
	slot.base_color = slot.get("base")
	slot.maps = {}
	for i in template.spec.channels.size():
		var c = template.spec.channels[i]
		if not Materials._integer(c, 0, CHANNELS.size() - 1) or not maps[int(c)] is Dictionary:
			return null
		var name: String = CHANNELS[int(c)]
		var record: Dictionary = cache.get(ids[i + 1], {})
		var desc: Dictionary = maps[int(c)]
		if not record.has("texture") or record.srgb != desc.get("srgb") or slot.maps.has(name):
			return null
		desc.texture = record.texture
		slot.maps[name] = desc
	var built := Materials.build(slot, RenderingServer.get_current_rendering_method())
	if not built.ok:
		return null
	built.material.set_meta("blendity_material", true)
	return built.material


func _assignment(applier, id: int, body: Dictionary, cache: Dictionary, materials: Dictionary) -> Dictionary:
	var node := eligible(applier, id)
	if node == null or node.material_override or body.ids.is_empty() or not body.get("triggers") is bool:
		return {}
	var world := matrix(node, applier.root)
	if world.size() != 16 or not body.get("world") is Array or body.world.size() != 16:
		return {}
	for i in 16:
		if not Materials._number(body.world[i]) or not is_equal_approx(world[i], body.world[i]):
			return {}
	var geo: Dictionary = cache.get(body.ids[0], {})
	var current = applier.meshes[id]
	if not geo.has("source") or geo.source.positions != current.positions or geo.source.vertex_of != current.vertex_of:
		return {}
	if geo.source.gltf_tris != current.gltf_tris or geo.source.slots != current.slots:
		return {}
	var ordered := [body.ids[0]]
	if body.material_keys.is_empty() or body.material_keys.size() > 8:
		return {}
	for key in body.material_keys:
		if not key is String or key.is_empty():
			return {}
		ordered.append_array(Array(key.split("/")))
		if not materials.has(key):
			materials[key] = _material(key, cache)
		if materials[key] == null:
			return {}
	if ordered != body.ids:
		return {}
	var surfaces := []
	for slot in geo.source.slots:
		if slot >= body.material_keys.size():
			return {}
		surfaces.append(materials[body.material_keys[slot]])
	var before := snapshot(node)
	var base := before
	if owners.has(id) and owners[id].node == node and matches(node, owners[id].after):
		base = owners[id].base
	elif node.mesh != applier.managed_meshes.get(id):
		return {}
	var after := {"mesh":geo.mesh, "override":null, "materials":surfaces}
	return {"node":node, "base":base, "before":before, "after":after, "ids":body.ids, "keys":body.material_keys}


func prepare(applier, j: Dictionary, previews: Dictionary) -> Dictionary:
	var id := int(j.owner)
	var body: Dictionary = j.body
	if previews.has(id) or not body.get("remove") is bool:
		return {}
	for field in ["create","retire","ids","material_keys"]:
		if not body.get(field) is Array:
			return {}
	var cache := entries.duplicate()
	var assigned := owners.duplicate()
	var materials := instances.duplicate()
	var rows := []
	for entry in body.create:
		if not entry is Dictionary or not identifier(entry.get("id")) or cache.has(entry.id) or not body.ids.has(entry.id):
			return {}
		cache[entry.id] = _create(entry, applier)
		if cache[entry.id].is_empty():
			return {}
	if body.remove:
		if not body.ids.is_empty() or not body.material_keys.is_empty() or not assigned.has(id):
			return {}
		var old: Dictionary = assigned[id]
		if is_instance_valid(old.node) and matches(old.node, old.after):
			rows.append({"node":old.node,"before":old.after,"after":old.base})
		assigned.erase(id)
	else:
		var row := _assignment(applier, id, body, cache, materials)
		if row.is_empty():
			return {}
		assigned[id] = row
		rows.append(row)
	for retired in body.retire:
		if not cache.erase(retired):
			return {}
	var used := {}
	for owner in assigned.values():
		for handle in owner.ids:
			if not cache.has(handle):
				return {}
		for key in owner.keys:
			used[key] = materials[key]
	var total := 0
	for resource in cache.values():
		total += resource.bytes
	if total > 67108864 or cache.size() > 32768:
		return {}
	return {"rows":rows,"owners":assigned,"entries":cache,"materials":used}


func commit(change: Dictionary) -> void:
	entries = change.entries
	owners = change.owners
	instances = change.materials
