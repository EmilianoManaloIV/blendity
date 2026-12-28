# SPDX-License-Identifier: GPL-2.0-or-later
# Surface v1 (ADR 0215). Build a fresh resource before changing an instance.
@tool
extends RefCounted

const COLORS := ["base_color", "emission", "detail_color"]
const NORMALS := ["normal", "detail_normal"]
const SCALARS := ["metallic", "roughness", "occlusion", "opacity", "detail_mask",
		"height", "seam_a", "seam_b"]
const PROFILES := ["forward_plus", "mobile", "gl_compatibility"]
const WHITE := [1, 1, 1]
const BLACK := [0, 0, 0]

var last_error := ""
var _profile := ""
var _owned := {} # Native surface indices for the current mesh.
var _slot_revisions := {} # Source slots survive a GLB rebuild.


static func _number(x, low := -1.0e18, high := 1.0e18) -> bool:
	return (x is int or x is float) and is_finite(x) and x >= low and x <= high


static func _integer(x, low: int, high: int) -> bool:
	return _number(x, low, high) and int(x) == x


static func _vector(v, size: int) -> bool:
	if not v is Array or v.size() != size:
		return false
	for x in v:
		if not _number(x) or (size == 3 and x < 0):
			return false
	return true


static func _validate(s: Dictionary) -> String:
	if not _integer(s.get("version"), 1, 1) or not _integer(s.get("alpha", 0), 0, 2):
		return "Unknown surface version or alpha mode"
	if not s.get("double_sided", false) is bool or not s.get("maps", {}) is Dictionary:
		return "Invalid culling or maps"
	for key in ["opacity", "cutoff", "metallic", "roughness", "height_midlevel"]:
		if not _number(s.get(key, 1), 0, 1):
			return "Invalid factor " + key
	if not _number(s.get("emission_strength", 1), 0):
		return "Invalid emission strength"
	if not _number(s.get("height_metres", 0), 0, 0):
		return "Bake displacement into geometry first"
	for key in ["base_color", "emission"]:
		if not _vector(s.get(key, WHITE), 3):
			return "Invalid colour " + key
	var maps: Dictionary = s.get("maps", {})
	for key in maps:
		if key not in COLORS and key not in NORMALS and key not in SCALARS:
			return "Unknown surface channel"
		if not maps[key] is Dictionary or not maps[key].get("texture") is Texture2D:
			return "Missing texture for " + key
		var m: Dictionary = maps[key]
		if not m.get("srgb", key in COLORS) is bool or m.get("srgb", key in COLORS) != (key in COLORS):
			return "Wrong encoding for " + key
		if not _integer(m.get("component", 0), 0, 3 if key in SCALARS else 0):
			return "Invalid component for " + key
		if not m.get("flip_green", false) is bool or (m.get("flip_green", false) and key not in NORMALS):
			return "Invalid normal convention for " + key
		if not _integer(m.get("uv", 0), 0, 1) or not _number(m.get("radians", 0)):
			return "Invalid UV for " + key
		if not _vector(m.get("scale", [1, 1]), 2) or not _vector(m.get("offset", [0, 0]), 2):
			return "Invalid transform for " + key
	if maps.has("seam_a") or maps.has("seam_b"):
		if s.get("seam_side") not in ["a", "b"] or not maps.has("seam_" + s.seam_side):
			return "Missing active seam side"
		if not _vector(s.get("neighbor_color"), 3):
			return "Seam needs a linear neighbour colour"
	return ""


# Conjugate lower-left scale/rotation/translation by Godot's V inversion.
static func _transform(m: Dictionary) -> Transform2D:
	var scale_xy: Array = m.get("scale", [1, 1])
	var offset: Array = m.get("offset", [0, 0])
	var t := Transform2D(-float(m.get("radians", 0)), Vector2.ZERO)
	t.x *= float(scale_xy[0])
	t.y *= float(scale_xy[1])
	t.origin = Vector2(offset[0], 1.0 - offset[1]) - t.y
	return t


static func build(s: Dictionary, profile := "forward_plus") -> Dictionary:
	var error := _validate(s) if profile in PROFILES else "Unknown Godot renderer"
	if not error.is_empty():
		return {"ok": false, "material": null, "error": error}
	var maps: Dictionary = s.get("maps", {})
	var shared := Transform2D.IDENTITY
	var first := true
	var fallback := false
	for key in maps:
		var m: Dictionary = maps[key]
		if key in ["opacity", "detail_color", "detail_mask", "detail_normal", "seam_a", "seam_b"]:
			fallback = true
		if m.get("uv", 0) or m.get("radians", 0) or m.get("flip_green", false):
			fallback = true
		if not first and shared != _transform(m):
			fallback = true
		first = false
		shared = _transform(m)
	var material: Material
	if fallback:
		material = _shader(s, maps)
	else:
		material = _standard(s, maps, shared)
	material.resource_local_to_scene = true
	return {"ok": true, "material": material, "error": ""}


static func _rgb(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


static func _standard(s: Dictionary, maps: Dictionary, t: Transform2D) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	var base := _rgb(s.get("base_color", WHITE))
	m.albedo_color = Color(base.x, base.y, base.z, s.get("opacity", 1)).linear_to_srgb()
	m.albedo_texture = maps.get("base_color", {}).get("texture")
	m.uv1_scale = Vector3(t.x.x, t.y.y, 1)
	m.uv1_offset = Vector3(t.origin.x, t.origin.y, 0)
	m.metallic = s.get("metallic", 1 if maps.has("metallic") else 0)
	m.roughness = s.get("roughness", 1.0 if maps.has("roughness") else 128.0 / 255.0)
	m.metallic_texture = maps.get("metallic", {}).get("texture")
	m.metallic_texture_channel = int(maps.get("metallic", {}).get("component", 0))
	m.roughness_texture = maps.get("roughness", {}).get("texture")
	m.roughness_texture_channel = int(maps.get("roughness", {}).get("component", 0))
	m.ao_enabled = maps.has("occlusion")
	m.ao_texture = maps.get("occlusion", {}).get("texture")
	m.ao_texture_channel = int(maps.get("occlusion", {}).get("component", 0))
	m.normal_enabled = maps.has("normal")
	m.normal_texture = maps.get("normal", {}).get("texture")
	var e := _rgb(s.get("emission", WHITE if maps.has("emission") else BLACK))
	m.emission_enabled = e != Vector3.ZERO
	m.emission = Color(e.x, e.y, e.z).linear_to_srgb()
	m.emission_texture = maps.get("emission", {}).get("texture")
	m.emission_operator = BaseMaterial3D.EMISSION_OP_MULTIPLY
	m.emission_energy_multiplier = s.get("emission_strength", 1)
	m.cull_mode = BaseMaterial3D.CULL_DISABLED if s.get("double_sided", false) else BaseMaterial3D.CULL_BACK
	match int(s.get("alpha", 0)):
		1:
			m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
			m.alpha_scissor_threshold = s.get("cutoff", 0.5)
		2:
			m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	return m


# Only validated channel names and fixed expressions enter shader source.
# Texture values and transforms stay uniforms, including on Compatibility.
static func _shader(s: Dictionary, maps: Dictionary) -> ShaderMaterial:
	var shader := Shader.new()
	var code := "shader_type spatial;\n"
	if s.get("double_sided", false):
		code += "render_mode cull_disabled;\n"
	code += """
uniform vec3 tint;
uniform vec3 glow;
uniform float metal;
uniform float rough;
uniform float coverage;
uniform float threshold;
uniform vec3 adjacent;

vec3 layer_normals(vec3 base_n, vec3 detail_n, float weight) {
    vec3 d = mix(vec3(0.0, 0.0, 1.0), detail_n, weight);
    return normalize(vec3(base_n.xy + d.xy, base_n.z * d.z));
}

vec3 decode_rgb(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

vec3 encode_rgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}
"""
	var params := {
		"tint": _rgb(s.get("base_color", WHITE)),
		"glow": _rgb(s.get("emission", WHITE if maps.has("emission") else BLACK))
				* float(s.get("emission_strength", 1)),
		"metal": float(s.get("metallic", 1 if maps.has("metallic") else 0)),
		"rough": float(s.get("roughness", 1.0 if maps.has("roughness") else 128.0 / 255.0)),
		"coverage": float(s.get("opacity", 1)),
		"threshold": float(s.get("cutoff", 0.5)),
		"adjacent": _rgb(s.get("neighbor_color", BLACK)) if maps.has("seam_a") or maps.has("seam_b") else Vector3.ZERO,
	}
	var body := "void fragment() {\n"
	var values := {}
	for key in COLORS + NORMALS + SCALARS:
		if not maps.has(key) or key == "height":
			continue
		if key in ["seam_a", "seam_b"] and key != "seam_" + s.seam_side:
			continue
		var entry: Dictionary = maps[key]
		var uv := "UV2" if entry.get("uv", 0) else "UV"
		var hint := "source_color, " if key in COLORS else ""
		code += "uniform sampler2D tex_%s : %srepeat_enable;\n" % [key, hint]
		code += "uniform vec4 axes_%s;\nuniform vec2 shift_%s;\n" % [key, key]
		var t := _transform(entry)
		params["tex_" + key] = entry.texture
		params["axes_" + key] = Vector4(t.x.x, t.x.y, t.y.x, t.y.y)
		params["shift_" + key] = t.origin
		body += ("vec4 p_{k} = texture(tex_{k}, axes_{k}.xy * {uv}.x + axes_{k}.zw * {uv}.y + shift_{k});\n").format({"k": key, "uv": uv})
		var sample_name := "p_" + str(key)
		if key in SCALARS:
			values[key] = sample_name + "." + "rgba"[int(entry.get("component", 0))]
		elif key in NORMALS:
			if entry.get("flip_green", false):
				body += "%s.g = 1.0 - %s.g;\n" % [sample_name, sample_name]
			values[key] = "normalize(" + sample_name + ".rgb * 2.0 - 1.0)"
		else:
			values[key] = sample_name
			body += "if (OUTPUT_IS_SRGB) { %s.rgb = decode_rgb(%s.rgb); }\n" % [sample_name, sample_name]
	body += "vec4 base = %s;\nALBEDO = base.rgb * tint;\n" % values.get("base_color", "vec4(1.0)")
	var mask: String = values.get("detail_mask", "0.0")
	if values.has("detail_color"):
		body += "ALBEDO = ALBEDO * mix(vec3(1.0), p_detail_color.rgb, %s);\n" % mask
	for side in ["seam_a", "seam_b"]:
		if values.has(side):
			body += "ALBEDO = mix(ALBEDO, adjacent, 0.5 * %s);\n" % values[side]
	if values.has("normal") or values.has("detail_normal"):
		var n: String = values.get("normal", "vec3(0.0, 0.0, 1.0)")
		if values.has("detail_normal"):
			n = "layer_normals(%s, %s, %s)" % [n, values.detail_normal, mask]
		body += "NORMAL_MAP = (%s) * 0.5 + 0.5;\n" % n
	body += "METALLIC = metal * %s;\n" % values.get("metallic", "1.0")
	body += "ROUGHNESS = rough * %s;\n" % values.get("roughness", "1.0")
	body += "AO = %s;\n" % values.get("occlusion", "1.0")
	body += "EMISSION = glow * %s.rgb;\n" % values.get("emission", "vec4(1.0)")
	body += "if (OUTPUT_IS_SRGB) { ALBEDO = encode_rgb(ALBEDO); EMISSION = encode_rgb(EMISSION); }\n"
	if s.get("alpha", 0) != 0:
		body += "ALPHA = coverage * base.a * %s;\n" % values.get("opacity", "1.0")
		if s.alpha == 1:
			body += "ALPHA_SCISSOR_THRESHOLD = threshold;\n"
	shader.code = code + body + "}\n"
	var m := ShaderMaterial.new()
	m.shader = shader
	for key in params:
		m.set_shader_parameter(key, params[key])
	return m


func ll125_features(renderer: String) -> Dictionary:
	_profile = renderer
	return {"materials": 1} if renderer in PROFILES else {}


func ll125_reset() -> void:
	_owned.clear()
	_slot_revisions.clear()
	last_error = ""


func ll125_receive(applier, j: Dictionary, bin: PackedByteArray) -> bool:
	if j.get("t") not in ["ll125_material", "ll125_materials"]:
		return false
	last_error = _apply(applier, j) if bin.is_empty() else "Unexpected material bytes"
	if not last_error.is_empty():
		push_warning("Blendity material: " + last_error)
	return last_error.is_empty()


func _apply(applier, j: Dictionary) -> String:
	if j.get("t") == "ll125_materials" and j.get("feature") != "materials":
		return "Missing materials feature"
	for field in ["id", "surface", "key"]:
		if not _integer(j.get(field), 0 if field == "surface" else 1, 2147483647):
			return "Invalid material " + field
	var id := int(j.id)
	if j.has("owner") and j.owner != str(id):
		return "Material owner mismatch"
	var revision := 0
	var raw = j.get("revision")
	if raw is String and raw.length() <= 19 and raw.is_valid_int() and str(int(raw)) == raw:
		revision = int(raw)
	elif _integer(raw, 1, 9007199254740991):
		revision = int(raw)
	if revision <= 0:
		return "Invalid material revision"
	var source_slot := int(j.surface)
	var key := int(j.key)
	var node = applier.objects.get(id)
	if not is_instance_valid(node) or not node is MeshInstance3D or node.mesh == null:
		return "Missing mesh instance"
	# The sender writes the renderer slot. GLB omits slots without faces,
	# so indexing the native mesh directly can target a different material.
	var index := source_slot
	if node.has_meta("blendity_surface_slots"):
		var mapping = node.get_meta("blendity_surface_slots")
		if not mapping is PackedInt32Array or mapping.size() != node.mesh.get_surface_count():
			return "Invalid surface slots for owner %d" % id
		index = mapping.find(source_slot)
		if index >= 0 and mapping.rfind(source_slot) != index:
			return "Ambiguous slot %d for owner %d" % [source_slot, id]
	if index < 0 or index >= node.mesh.get_surface_count():
		return "Missing surface for owner %d slot %d" % [id, source_slot]
	if not applier.materials.has(key):
		return "Missing legacy material %d for owner %d slot %d" % [key, id, source_slot]
	var owned: Dictionary = _owned.get(id, {})
	var previous: Dictionary = owned.get(index, {})
	var revisions: Dictionary = _slot_revisions.get(id, {})
	if revision <= revisions.get(source_slot, 0):
		return "Stale material revision"
	var current: Material = node.get_surface_override_material(index)
	if current == null or (current != applier.materials[key] and (current != previous.get("material") or previous.get("key") != key)):
		return "Preserved local material override"
	if not j.get("slot") is Dictionary or not j.slot.get("maps", {}) is Dictionary:
		return "Missing material slot"
	var slot: Dictionary = j.slot.duplicate()
	var maps := {}
	var required := 0
	for channel in slot.get("maps", {}):
		var entry = slot.maps[channel]
		if not entry is Dictionary or not _integer(entry.get("texture"), 1, 2147483647):
			return "Invalid texture reference"
		required |= Mesh.ARRAY_FORMAT_TEX_UV2 if entry.get("uv", 0) else Mesh.ARRAY_FORMAT_TEX_UV
		if channel in NORMALS:
			required |= Mesh.ARRAY_FORMAT_TANGENT
		maps[channel] = entry.duplicate()
		maps[channel].texture = applier.tex_by_key.get(int(entry.texture))
	var reason := _preflight(applier, node, index, current, required)
	if not reason.is_empty():
		return reason
	slot.maps = maps
	var result := build(slot, _profile)
	if not result.ok:
		return result.error
	result.material.resource_name = applier.materials[key].resource_name
	result.material.set_meta("blendity_material", true)
	_assign(applier, node, index, current, result.material)
	owned[index] = {"key": key, "revision": revision, "material": result.material, "required": required}
	_owned[id] = owned
	revisions[source_slot] = revision
	_slot_revisions[id] = revisions
	return ""


static func _preflight(applier, node: MeshInstance3D, index: int, current: Material, required: int) -> String:
	if not _compatible(node, index, required):
		return "Missing requested texture coordinates or tangents"
	for child in node.get_children():
		var lod_index := _matching_lod(applier, node, child, index, current)
		if lod_index >= 0 and not _compatible(child, lod_index, required):
			return "Missing requested LOD texture coordinates or tangents"
	return ""


static func _compatible(node: MeshInstance3D, index: int, required: int) -> bool:
	if not node.mesh is ArrayMesh:
		return true
	var flags: int = node.mesh.surface_get_format(index)
	return (flags & required) == required


static func _matching_lod(applier, node: MeshInstance3D, child: Node, index: int, old: Material) -> int:
	if not child is MeshInstance3D or child.mesh == null or not applier._has_role(child, "lod"):
		return -1
	# Legacy scenes without slot metadata used surface order at both levels.
	var slot: int = applier._surface_slot(node, index) if node.has_meta("blendity_surface_slots") else index
	for lod_index in child.mesh.get_surface_count():
		var candidate: int = applier._surface_slot(child, lod_index) if child.has_meta("blendity_surface_slots") else lod_index
		if candidate == slot and child.get_surface_override_material(lod_index) == old:
			return lod_index
	return -1


static func _assign(applier, node: MeshInstance3D, index: int, old: Material, material: Material) -> void:
	node.set_surface_override_material(index, material)
	for child in node.get_children():
		var lod_index := _matching_lod(applier, node, child, index, old)
		if lod_index >= 0:
			child.set_surface_override_material(lod_index, material)


# Deformation rebuilds the mesh and restores legacy materials without a new
# material revision. Rebind only surfaces still carrying the expected legacy key.
func ll125_applied(applier, j: Dictionary) -> void:
	if j.get("t") in ["material", "texture"]:
		# Legacy texture arrival can rebuild multiple material keys, each
		# of which reassigns every surface of its affected instances.
		for owner_id in _owned:
			_rebind(applier, owner_id)
		return
	if j.get("t") not in ["object", "deform", "mesh", "delete"]:
		return
	var id := int(j.get("id", 0))
	if j.t == "delete":
		_slot_revisions.erase(id)
	if j.t in ["delete", "mesh"]:
		_owned.erase(id)
		return
	if not _owned.has(id):
		return
	_rebind(applier, id)


func _rebind(applier, id: int) -> void:
	var node = applier.objects.get(id)
	if not is_instance_valid(node) or not node is MeshInstance3D or node.mesh == null:
		return
	for index in _owned[id]:
		var entry: Dictionary = _owned[id][index]
		var legacy: Material = applier.materials.get(entry.key)
		if entry.material == null or legacy == null or index >= node.mesh.get_surface_count():
			continue
		if node.get_surface_override_material(index) == legacy:
			last_error = _preflight(applier, node, index, legacy, entry.required)
			if last_error.is_empty():
				_assign(applier, node, index, legacy, entry.material)
			else:
				push_warning("Blendity material: " + last_error)
