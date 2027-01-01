# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const Assets := preload("bulk_assets.gd")
const Bake := preload("bake.gd")
var owners := {}
var pages := {}
var confirmed := {}


# BAB1 stores unsigned page hashes. Avoid converting through a JSON float.
static func _decimal(bits: int) -> String:
	if bits >= 0:
		return str(bits)
	var half := (bits >> 1) & 0x7fffffffffffffff
	return str(half / 5) + str(2 * (half % 5) + (bits & 1))


static func _placement(world: PackedFloat32Array) -> int:
	if world.size() != 16:
		return 0
	var hash_value := -7046029254386353131 + 0x632be59bd9b4e019
	var data := world.to_byte_array()
	for i in 16:
		hash_value = (hash_value ^ data.decode_u32(i * 4)) * 1099511628211
		hash_value ^= (hash_value >> 29) & 0x7ffffffff
	return hash_value if hash_value else 1


static func _word(digest: int, value: int) -> int:
	for i in 8:
		digest = (digest ^ ((value >> (i * 8)) & 255)) * 1099511628211
	return digest


# BAP1 page IDs can exceed signed int64. Parse modulo 2^64 and round-trip.
static func _content(parts: Dictionary, body: Dictionary, cancel: Semaphore) -> String:
	var digest := -3750763034362895579
	for group in ["pages", "bindings", "corners"]:
		digest = _word(digest, parts[group].size())
		var previous := ""
		for token in parts[group]:
			if token.length() > 20 or token.is_empty() or (token.length() < previous.length() or
					(token.length() == previous.length() and token <= previous)):
				return ""
			previous = token
			var key := 0
			for i in token.length():
				key = key * 10 + token.unicode_at(i) - 48
			if key == 0 or _decimal(key) != token:
				return ""
			var bytes: PackedByteArray = parts[group][token]
			digest = _word(_word(digest, key), bytes.size())
			if group != "pages":
				for i in bytes.size():
					if i % 65536 == 0 and cancel.try_wait():
						return ""
					digest = (digest ^ bytes[i]) * 1099511628211
	for group in ["clears", "directLights"]:
		var seen := {}
		digest = _word(digest, body[group].size())
		for token in body[group]:
			if not Assets.identifier(token) or seen.has(token):
				return ""
			seen[token] = true
			digest = _word(digest, int(token))
	return _decimal(digest)


# Worker only. Do not read scene nodes or upload textures here.
func decode(body: Dictionary, bytes: PackedByteArray, offset: int, cancel: Semaphore) -> Dictionary:
	var parts := {"pages":{}, "bindings":{}, "corners":{}}
	for group in parts:
		var field := "id" if group == "pages" else "owner"
		if not body.get(group) is Array or body[group].size() > 4096:
			return {}
		for entry in body[group]:
			if not entry is Dictionary or not entry.get(field) is String or parts[group].has(entry[field]):
				return {}
			var size = entry.get("size")
			if not (size is int or size is float) or not (size >= 1 and size <= bytes.size() - offset and size == int(size)):
				return {}
			if group != "pages" and not Assets.identifier(entry[field]):
				return {}
			parts[group][entry[field]] = bytes.slice(offset, offset + int(size))
			offset += int(size)
	if offset != bytes.size() or not body.get("clears") is Array or not body.get("directLights") is Array:
		return {}
	for owner in parts.corners:
		if not parts.bindings.has(owner):
			return {}
	if body.has("bake127"):
		if parts.bindings.size() != parts.corners.size():
			return {}
		if parts.bindings.is_empty() and (body.clears.is_empty() or not body.directLights.is_empty()):
			return {}
		var identity := _content(parts, body, cancel)
		if identity.is_empty() or identity != body.bake127:
			return {}
		parts.content = identity
	var decoded := {}
	var bake := Bake.new()
	for owner in parts.bindings:
		var binding: PackedByteArray = parts.bindings[owner]
		if not bake._binding_valid(binding):
			return {}
		var key := _decimal(binding.decode_s64(4))
		if decoded.has(key):
			continue
		if parts.pages.has(key):
			var result := bake.decode(parts.pages[key], binding, binding, cancel.try_wait)
			if result.route != "decoded":
				return {}
			decoded[key] = result
		elif not body.has("bake127") and pages.has(key):
			decoded[key] = pages[key].duplicate()
		else:
			return {}
	for key in parts.pages:
		if not decoded.has(key):
			return {}
	parts.pages = decoded
	parts.clears = body.clears
	parts.direct = body.directLights
	return parts


# Exporter mirrors X and groups triangles by material. Index by source IDs,
# then verify each local position and loop before copying the sender UVs.
static func _chart(source, data: PackedByteArray) -> ArrayMesh:
	if data.is_empty() or data.size() % 84 != 0 or data.size() > 8400000:
		return null
	var triangles := {}
	var loops := {}
	for at in range(0, data.size(), 84):
		var ids := []
		var corners := {}
		for i in 3:
			var k: int = at + i * 28
			var id := data.decode_u32(k)
			var loop := data.decode_u32(k + 4)
			var point := Vector3(-data.decode_float(k + 8), data.decode_float(k + 12), data.decode_float(k + 16))
			var uv := Vector2(data.decode_float(k + 20), data.decode_float(k + 24))
			if corners.has(id) or not point.is_finite() or not uv.is_finite() or uv != uv.clamp(Vector2.ZERO, Vector2.ONE):
				return null
			if loops.has(loop) and loops[loop] != id:
				return null
			loops[loop] = id
			ids.append(id)
			corners[id] = [point, uv]
		ids.sort()
		if triangles.has(ids):
			return null
		triangles[ids] = corners
	var mesh := ArrayMesh.new()
	for s in source.positions.size():
		var points := PackedVector3Array()
		var uv2 := PackedVector2Array()
		var indices: PackedInt32Array = source.indices[s]
		for at in range(0, indices.size(), 3):
			var ids := []
			for i in 3:
				ids.append(source.vertex_of[s][indices[at + i]])
			ids.sort()
			if not triangles.has(ids):
				return null
			var corners: Dictionary = triangles[ids]
			triangles.erase(ids)
			for i in 3:
				var v := indices[at + i]
				var corner: Array = corners[source.vertex_of[s][v]]
				if corner[0] != source.positions[s][v]:
					return null
				points.append(corner[0])
				uv2.append(corner[1])
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = points
		arrays[Mesh.ARRAY_TEX_UV2] = uv2
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh if triangles.is_empty() else null


func _row(applier, id: int, binding: PackedByteArray, parts: Dictionary, assets: Dictionary) -> Dictionary:
	var node := Assets.eligible(applier, id)
	if node == null:
		return {}
	var world := Assets.matrix(node, applier.root)
	if _placement(world) != binding.decode_s64(20):
		return {}
	var before := Assets.snapshot(node)
	var base := before
	var prior: Dictionary = owners.get(id, {})
	if not prior.is_empty():
		if prior.node != node or not Assets.matches(node, prior.after):
			return {}
		base = prior.base
	elif node.material_override or (node.mesh != applier.managed_meshes.get(id) and node.mesh != assets.get(id, {}).get("after", {}).get("mesh")):
		return {}
	var geometry := binding.decode_s64(12)
	var known: Dictionary = confirmed.get(id, {})
	var stream: PackedByteArray = parts.corners.get(str(id), PackedByteArray())
	if stream.is_empty():
		if known.get("instance") != node.get_instance_id() or known.get("geometry") != geometry:
			return {}
		stream = known.corners
	elif known.get("geometry") == geometry and known.corners != stream:
		return {}
	# A light change can detach the old picture without invalidating the
	# sender's confirmed chart. Recheck its triangles against the current GLB.
	var chart: ArrayMesh
	if not parts.has("content") and prior.get("geometry") == geometry:
		chart = prior.after.mesh
	else:
		chart = _chart(applier.meshes[id], stream)
	if chart == null:
		return {}
	var page := _decimal(binding.decode_s64(4))
	var shared: Dictionary = parts.pages[page]
	var decoded: Dictionary = shared.duplicate()
	decoded.binding = binding
	if decoded.direct != (not parts.direct.is_empty()):
		return {}
	var copy := MeshInstance3D.new()
	copy.mesh = chart
	copy.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	if not shared.has("texture"):
		shared.texture = ImageTexture.create_from_image(shared.image)
	var result := Bake.new().material_for(copy, decoded, binding, false, shared.texture)
	copy.free()
	if result.route != "preview":
		return {}
	result.material.set_meta("blendity_atlas_preview", true)
	var after := {"mesh":chart, "override":result.material, "materials":base.materials}
	return {"node":node, "corners":stream, "page":page, "geometry":geometry, "lighting":binding.decode_s64(28),
		"before":before, "base":base, "after":after}


func prepare(applier, parts: Dictionary, assets: Dictionary) -> Dictionary:
	var next := owners.duplicate()
	var cache := confirmed.duplicate()
	var rows := []
	for token in parts.clears:
		if not Assets.identifier(token) or parts.bindings.has(token):
			return {}
		var id := int(token)
		cache.erase(id)
		if not next.has(id):
			continue
		var old: Dictionary = next[id]
		if is_instance_valid(old.node) and Assets.matches(old.node, old.after):
			rows.append({"node":old.node, "before":old.after, "after":old.base})
		elif is_instance_valid(old.node):
			return {}
		next.erase(id)
	if not parts.bindings.is_empty() and applier.owner_node != null:
		for gi in applier.owner_node.find_children("*", "LightmapGI", true, false):
			if gi.light_data != null:
				return {}
	for token in parts.direct:
		if not Assets.identifier(token) or applier._alive(int(token)) == null:
			return {}
	for token in parts.bindings:
		var id := int(token)
		var row := _row(applier, id, parts.bindings[token], parts, assets)
		if row.is_empty():
			return {}
		cache[id] = {"corners":row.corners, "geometry":row.geometry, "instance":row.node.get_instance_id(),
			"page":row.page, "lighting":row.lighting}
		next[id] = row
		rows.append(row)
	if parts.has("content") and cache.size() != parts.bindings.size():
		return {}
	var used := {}
	var lighting := 0
	var total := 0
	for row in cache.values():
		if lighting != 0 and row.lighting != lighting:
			return {}
		lighting = row.lighting
		total += row.corners.size()
		if not used.has(row.page):
			used[row.page] = parts.pages.get(row.page, pages.get(row.page))
			total += used[row.page].image.get_data_size()
		if total > 67108864:
			return {}
	return {"rows":rows, "owners":next, "pages":used, "confirmed":cache}


func commit(change: Dictionary) -> void:
	owners = change.owners
	pages = change.pages
	confirmed = change.confirmed
