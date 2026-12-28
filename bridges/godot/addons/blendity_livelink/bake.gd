# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const PREVIEW := preload("atlas_preview.gdshader")
const ResourcePaths := preload("resource_paths.gd")

var _stage: Node
var _gi: LightmapGI
var _revision := ""
var _destination := ""
var _inputs := {}


func ll125_features(_renderer: String) -> Dictionary:
	# Inspection is not automatic atlas composition.
	return {}


func ll125_reset() -> void:
	cancel()


func _live(reason: String) -> Dictionary:
	return {"route": "live", "reason": reason}


func _binding_valid(binding: PackedByteArray) -> bool:
	if binding.size() != 56 or binding.slice(0, 4) != "BAB1".to_ascii_buffer():
		return false
	for offset in [4, 12, 20, 28]:
		if binding.decode_s64(offset) == 0:
			return false
	var density := binding.decode_float(36)
	if not is_finite(density) or density <= 0:
		return false
	for offset in [40, 44]:
		var size := binding.decode_float(offset)
		var start := binding.decode_float(offset + 8)
		var end := PackedFloat32Array([start + size])[0]
		if not (start >= 0 and end > start and end <= 1 and size <= PackedFloat32Array([1.0 - start])[0]):
			return false
	return true


# CPU worker entry. expected comes from the current owner's independent manifest.
func decode(page: PackedByteArray, binding: PackedByteArray, expected: PackedByteArray,
		stop := Callable()) -> Dictionary:
	if not _binding_valid(binding) or binding != expected:
		return _live("Invalid or stale binding. Refresh this owner's lighting.")
	if page.size() < 48 or page.slice(0, 4) != "BAP1".to_ascii_buffer():
		return _live("Request a complete BAP1 page.")
	var width := page.decode_u32(4)
	var height := page.decode_u32(8)
	var flags := page.decode_u32(12)
	if flags not in [0, 4] or page.slice(16, 48).count(0) != 32:
		return _live("Request color only. Direction and shadow masks are unsupported.")
	if width < 1 or height < 1 or width > 2048 or height > 2048 or page.size() != 48 + width * height * 12:
		return _live("Check page length and rebake within 2048 per side.")
	# Signed representation of FNV-1a offset basis. Godot ints wrap at 64 bits.
	var digest := -3750763034362895579
	for i in page.size():
		if i % 16384 == 0 and stop.is_valid() and stop.call():
			return _live("Cancelled. Discard the pending page.")
		digest = (digest ^ page[i]) * 1099511628211
		if i >= 48 and i % 4 == 0:
			var sample_value := page.decode_float(i)
			if sample_value < 0 or not is_finite(sample_value):
				return _live("Invalid linear color. Rebake the page.")
	if digest != binding.decode_s64(4):
		return _live("Page hash mismatch. Resend the completed page.")
	var image := Image.create_from_data(width, height, false, Image.FORMAT_RGBF, page.slice(48))
	return {"route": "decoded", "image": image, "binding": binding.duplicate(), "direct": flags == 4}


func _mesh_error(node: MeshInstance3D) -> String:
	if not is_instance_valid(node) or node.gi_mode != GeometryInstance3D.GI_MODE_STATIC:
		return "Choose a static GI contributor."
	var ancestor: Node = node
	while ancestor:
		if ancestor is RigidBody3D or ancestor is CharacterBody3D or ancestor is AnimatableBody3D:
			return "Exclude moving bodies from static baking."
		ancestor = ancestor.get_parent()
	var mesh := node.mesh as ArrayMesh
	if mesh == null or mesh.get_surface_count() == 0 or node.skin or mesh.get_blend_shape_count():
		return "Use an undeformed static ArrayMesh."
	for surface in mesh.get_surface_count():
		if mesh.surface_get_primitive_type(surface) != Mesh.PRIMITIVE_TRIANGLES:
			return "Triangulate before baking."
		if mesh.surface_get_format(surface) & Mesh.ARRAY_FORMAT_BONES:
			return "Exclude skinned surfaces from static baking."
		var arrays := mesh.surface_get_arrays(surface)
		var uv = arrays[Mesh.ARRAY_TEX_UV2]
		if not uv is PackedVector2Array or uv.size() != arrays[Mesh.ARRAY_VERTEX].size():
			return "Generate lightmap UV2 on every surface."
		for point: Vector2 in uv:
			if not point.is_finite() or point != point.clamp(Vector2.ZERO, Vector2.ONE):
				return "Repair out-of-range UV2."
		var indices = arrays[Mesh.ARRAY_INDEX]
		var count: int = uv.size() if indices == null else indices.size()
		if count < 3 or count % 3:
			return "Repair incomplete triangles."
		for i in range(0, count, 3):
			var a: Vector2 = uv[i if indices == null else indices[i]]
			var b: Vector2 = uv[i + 1 if indices == null else indices[i + 1]]
			var c: Vector2 = uv[i + 2 if indices == null else indices[i + 2]]
			if (b - a).cross(c - a) == 0:
				return "Unwrap collapsed UV2 triangles."
	return ""


# Main thread. Caller stages the returned material only on a disposable copy.
func material_for(node: MeshInstance3D, decoded: Dictionary, current: PackedByteArray,
		top_left_uv2: bool, shared_page: ImageTexture = null) -> Dictionary:
	if decoded.get("route") != "decoded" or decoded.binding != current:
		return _live("Refresh the preview after a binding change.")
	var problem := _mesh_error(node)
	if problem != "":
		return _live(problem)
	if node.material_override or node.material_overlay:
		return _live("Keep local overrides. Use a separate preview copy.")
	var material := ShaderMaterial.new()
	material.shader = PREVIEW
	if shared_page == null:
		shared_page = ImageTexture.create_from_image(decoded.image)
	material.set_shader_parameter("linear_page", shared_page)
	material.set_shader_parameter("atlas_st", Vector4(current.decode_float(40),
			current.decode_float(44), current.decode_float(48), current.decode_float(52)))
	material.set_shader_parameter("top_left_uv2", top_left_uv2)
	material.resource_name = "Blendity irradiance preview" if decoded.direct else "Blendity indirect preview"
	return {"route": "preview", "material": material, "direct": decoded.direct}


# Synchronous convenience for small offline fixtures only.
func preview(node: MeshInstance3D, page: PackedByteArray, binding: PackedByteArray,
		expected: PackedByteArray, top_left_uv2: bool) -> Dictionary:
	var result := decode(page, binding, expected)
	if result.route != "decoded":
		return result
	return material_for(node, result, expected, top_left_uv2)


func _contributors(root: Node, gi: LightmapGI) -> Dictionary:
	if not is_instance_valid(root) or not is_instance_valid(gi) or gi.get_parent() != root:
		return _live("Place LightmapGI directly under the staged root.")
	if root.find_children("*", "LightmapGI", true, false).size() != 1:
		return _live("Isolate one LightmapGI on the staged copy.")
	var paths := []
	for node: MeshInstance3D in root.find_children("*", "MeshInstance3D", true, false):
		if node.gi_mode != GeometryInstance3D.GI_MODE_STATIC:
			continue
		var problem := _mesh_error(node)
		if problem != "":
			return _live(str(node.name) + ": " + problem)
		if not node.owner or not node.is_visible_in_tree():
			return _live("Save and show each static contributor in the staged scene.")
		paths.append(gi.get_path_to(node))
	if paths.is_empty():
		return _live("Enable static GI on at least one mesh.")
	return {"route": "eligible", "paths": paths, "meshes": paths.size()}


static func _resource_signature(resource: Resource, resources: Dictionary) -> int:
	if resource == null:
		return 0
	var id := resource.get_instance_id()
	if resources.has(id):
		return id
	# Reserve the resource before following references to handle shared or cyclic resources.
	resources[id] = {}
	var signature := _stored_inputs(resource, resources)
	if resource is Mesh:
		var surfaces := []
		for i in resource.get_surface_count():
			surfaces.append([hash(resource.surface_get_arrays(i)),
					_resource_signature(resource.surface_get_material(i), resources)])
		signature["surfaces"] = surfaces
	resources[id] = signature
	return id


static func _stored_inputs(object: Object, resources: Dictionary) -> Dictionary:
	var values := {}
	for property in object.get_property_list():
		if not (property.usage & PROPERTY_USAGE_STORAGE):
			continue
		var name: String = property.name
		if name in ["script", "light_data", "resource_name", "editor_description", "_surfaces"] or name.begins_with("metadata/"):
			continue
		var value: Variant = object.get(name)
		if value is Image:
			# ImageTexture can expose a new Image instance on each read.
			values[name] = [value.get_size(), value.get_format(), value.has_mipmaps(), hash(value.get_data())]
		elif value is Resource:
			values[name] = _resource_signature(value, resources)
		elif value is Array or value is Dictionary or typeof(value) >= TYPE_PACKED_BYTE_ARRAY:
			# Retain a value signature, as the editor may change a stored array in place.
			values[name] = hash(value)
		else:
			values[name] = value
	if object is Node3D:
		values["world_transform"] = object.global_transform
		values["visible_in_tree"] = object.is_visible_in_tree()
	return values


# Called only when staging and checking. The LightmapGI data assignment is an expected bake output.
static func bake_scene_snapshot(root: Node, gi: LightmapGI, contributor_paths: Array) -> Dictionary:
	var resources := {}
	var lighting := {}
	var contributors := {}
	for path in contributor_paths:
		var node := gi.get_node(path) as MeshInstance3D
		var values := _stored_inputs(node, resources)
		var materials := []
		for surface in node.mesh.get_surface_count():
			materials.append(_resource_signature(node.get_active_material(surface), resources))
		values["active_materials"] = materials
		contributors[path] = [node.get_instance_id(), values]
	for node in root.find_children("*", "", true, false):
		if node is Light3D or node is LightmapProbe or node is ReflectionProbe or node is WorldEnvironment:
			lighting[root.get_path_to(node)] = [node.get_instance_id(), _stored_inputs(node, resources)]
	return {"gi": _stored_inputs(gi, resources), "contributors": contributors, "lighting": lighting, "resources": resources}


func preflight(root: Node, gi: LightmapGI, facilities_available: bool,
		static_charts_verified := false) -> Dictionary:
	if is_instance_valid(gi) and gi.light_data:
		return {"route": "keep", "reason": "Preserve native data. Stage a fresh copy."}
	if not facilities_available or not Engine.is_editor_hint() or RenderingServer.get_rendering_device() == null:
		return _live("Use an editor with a supported rendering device and lightmapper.")
	if not is_instance_valid(root) or not root.is_inside_tree() or root.scene_file_path.is_empty():
		return _live("Save the staged scene first.")
	if not static_charts_verified:
		return _live("Verify stationary transforms and non-overlapping padded UV2 charts first.")
	return _contributors(root, gi)


func begin(root: Node, gi: LightmapGI, facilities_available: bool, confirmed: bool,
		revision: String, destination := "", static_charts_verified := false) -> Dictionary:
	if _revision != "" or not confirmed or revision.is_empty():
		return _live("Finish any pending job and confirm a versioned staging copy.")
	if not ResourcePaths.safe_file(destination, ["lmbake"]) or FileAccess.file_exists(destination):
		return _live("Choose a fresh .lmbake path in the staging project.")
	var result := preflight(root, gi, facilities_available, static_charts_verified)
	if result.route != "eligible":
		return result
	_inputs = bake_scene_snapshot(root, gi, result.paths)
	_stage = root
	_gi = gi
	_revision = revision
	_destination = destination
	return {"route": "pending", "meshes": result.meshes, "destination": destination,
			"reason": "Select LightmapGI and Bake Lightmaps to a new file. Monitor or cancel in Godot."}


func cancel() -> Dictionary:
	_stage = null
	_gi = null
	_revision = ""
	_destination = ""
	_inputs = {}
	return _live("Stop any active bake in Godot and discard the staging copy.")


func finish(current_revision: String) -> Dictionary:
	var root := _stage
	var gi := _gi
	var revision := _revision
	var destination := _destination
	var inputs := _inputs
	cancel()
	if revision.is_empty() or revision != current_revision:
		return _live("Discard the stale bake and stage the current scene.")
	var result := _contributors(root, gi)
	if result.route != "eligible":
		return result
	if bake_scene_snapshot(root, gi, result.paths) != inputs:
		return _live("Stale bake. Mesh, material, lighting, probe or LightmapGI inputs changed after staging. Stage a fresh copy.")
	var data := gi.light_data
	if not data or data.resource_path != destination or not ResourcePaths.safe_file(destination, ["lmbake"]) \
			or not FileAccess.file_exists(destination):
		return _live("Complete the bake to a new project resource before accepting.")
	if not data.has_method("get_lightmap_textures") or not data.has_method("get_user_count"):
		return _live("Use a Godot version exposing native lightmap textures and users.")
	var textures: Array = data.call("get_lightmap_textures")
	if textures.is_empty() or textures.has(null):
		return _live("Missing lightmap textures. Reimport the staged bake.")
	if data.call("get_user_count") != result.paths.size():
		return _live("Bake only the staged static contributors.")
	var users := []
	for i in range(data.call("get_user_count")):
		users.append(data.call("get_user_path", i))
	for path in result.paths:
		if not users.has(path):
			return _live("Rebake with all static contributors visible.")
	return {"route": "native", "data": data, "reason": "Save and verify the staged scene before adoption."}
