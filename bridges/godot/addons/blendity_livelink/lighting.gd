# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const PHYSICAL := "rendering/lights_and_shadows/use_physical_light_units"
const MARK := &"blendity_lighting"
const LIMIT := 64
const PROBE_LIMIT := 4096
var _latest := {}
var _pending_sky := 0
var hdr_assets := {}  # Session-owned decimal asset ID -> decoded ImageTexture.


static func _number(value: Variant, lo := 0.0, hi := 3.4e38) -> bool:
	return (value is float or value is int) and value >= lo and value <= hi


static func _code(value: Variant, maximum: int) -> bool:
	return _number(value, 0, maximum) and value == int(value)


static func _vector(value: Variant) -> Vector3:
	if value is Array and value.size() == 3:
		for v in value:
			if not _number(v, -3.4e38):
				return Vector3.INF
		return Vector3(value[0], value[1], value[2])
	return Vector3.INF


static func _result(node: Node3D, warning := "", status := "failed") -> Dictionary:
	if node != null:
		status = "native" if warning.is_empty() else "preview"
	return {"node": node, "warning": warning, "status": status}


static func _revision(value: Variant) -> int:
	if _number(value, 1, 9007199254740991) and value == int(value):
		return int(value)
	if value is String and value.is_valid_int() and str(int(value)) == value:
		return maxi(0, int(value))
	return 0


static func _probe(r: Dictionary, eye: Vector3) -> Dictionary:
	if not _code(r.get("kind"), 1) or not _revision(r.get("revision")):
		return _result(null, "Invalid probe kind or revision.")
	if r.kind == 0:
		return _result(null, "Irradiance volume unavailable. Bake LightmapGI locally.", "skipped")
	var size := _vector(r.get("size_m"))
	var center := _godot_position(_vector(r.get("center", r.position)))
	eye = _godot_position(eye)
	var offset := eye - center
	if not size.is_finite() or size[size.min_axis_index()] < 0.01 or not center.is_finite():
		return _result(null, "Invalid reflection box or size below Godot minimum.")
	if not _number(r.get("intensity", 1)) or not r.get("projection", false) is bool:
		return _result(null, "Invalid reflection settings.")
	var probe := ReflectionProbe.new()
	probe.position = center
	probe.size = size
	probe.intensity = r.get("intensity", 1)
	probe.box_projection = r.get("projection", false)
	probe.update_mode = ReflectionProbe.UPDATE_ONCE
	var warning := "Local reflection recapture only. Source samples and capture settings are not imported."
	if absf(offset.x) * 2 < size.x and absf(offset.y) * 2 < size.y and absf(offset.z) * 2 < size.z:
		probe.origin_offset = offset
	else:
		warning += " Capture eye outside box, using center."
	return _result(probe, warning)


static func _godot_position(position: Vector3) -> Vector3:
	return Vector3(-position.x, position.y, position.z)


static func _valid_light(r: Dictionary) -> bool:
	if not _code(r.get("kind"), 4) or not _code(r.get("unit"), 4):
		return false
	if not _code(r.get("assumed_unit", 0), 4) or not _number(r.get("intensity")):
		return false
	if (r.unit == 0) == (r.get("assumed_unit", 0) == 0):
		return false
	for field in ["range_m", "width_m", "height_m"]:
		if not _number(r.get(field, 1)) or r.get(field, 1) <= 0:
			return false
	var inner: Variant = r.get("inner_deg", 0)
	var outer: Variant = r.get("outer_deg", 30)
	if not _number(inner) or not _number(outer) or outer <= 0 or outer >= 180 or inner > outer:
		return false
	var kelvin: Variant = r.get("kelvin", 0)
	return (kelvin == 0 or _number(kelvin, 1000, 40000)) and _code(r.get("mode", 0), 2) \
		and _code(r.get("shadows", 2), 2) and _number(r.get("shadow_strength", 1), 0, 1) \
		and _number(r.get("shadow_radius_m", 0)) and _number(r.get("shadow_angle_deg", 0), 0, 90)


# Godot RD divides omni lumens by 4 pi and spot lumens by pi, irrespective of cone.
# Keep the axial value for a Lambertian area, using an almost hemispherical spot.
static func _light(r: Dictionary) -> Dictionary:
	var rgb := _vector(r.get("color", [1, 1, 1]))
	if not _valid_light(r) or not rgb.is_finite() or rgb[rgb.min_axis_index()] < 0:
		return _result(null, "Invalid light parameters.")
	var kind := int(r.kind)
	var unit := int(r.unit if r.unit else r.assumed_unit)
	if not unit in [[1], [2, 3], [2], [3, 4], [3, 4]][kind]:
		return _result(null, "Incompatible intensity unit.")
	var notes := PackedStringArray()
	var axial := float(r.intensity)
	if r.unit == 0:
		notes.append("Assumed legacy intensity unit. Verify exposure.")
	if kind == 1 and unit == 3:
		axial /= 4 * PI
	if kind >= 3:
		var area: float = float(r.get("width_m", 1)) * r.get("height_m", 1)
		if kind == 4:
			area *= PI / 4
		axial = axial * area if unit == 4 else axial / PI
		notes.append("Area approximated by wide spot. Check edges and shadows.")
	var power: float = axial * [1.0, 4 * PI, PI, PI, PI][kind]
	if not _number(power):
		return _result(null, "Intensity exceeds Godot range.")
	var light: Light3D
	if kind == 0:
		light = DirectionalLight3D.new()
	elif kind == 1:
		light = OmniLight3D.new()
		light.omni_range = r.get("range_m", 10)
	else:
		light = SpotLight3D.new()
		light.spot_range = r.get("range_m", 10)
		light.spot_angle = 89.0 if kind >= 3 else r.get("outer_deg", 30) * 0.5
		if kind == 2 and r.get("inner_deg", 0) > 0:
			notes.append("Godot spot falloff replaces the inner cone. Check penumbra.")
	light.light_color = Color(rgb.x, rgb.y, rgb.z).linear_to_srgb()
	if ProjectSettings.get_setting(PHYSICAL, false):
		light.set_param(Light3D.PARAM_INTENSITY, power)
		if r.get("kelvin", 0) > 0:
			light.light_temperature = r.kelvin
	else:
		light.light_energy = axial / PI
		notes.append("Physical units off. Preview uses RD energy without temperature. Verify exposure.")
	var shadows := int(r.get("shadows", 2))
	light.shadow_enabled = shadows != 0
	light.shadow_opacity = r.get("shadow_strength", 1)
	if shadows == 2:
		if kind == 0:
			light.light_angular_distance = r.get("shadow_angle_deg", 0)
		else:
			light.light_size = r.get("shadow_radius_m", 0)
		notes.append("Soft shadows depend on renderer and filter settings.")
	light.light_bake_mode = [Light3D.BAKE_DISABLED, Light3D.BAKE_DYNAMIC, Light3D.BAKE_STATIC][int(r.get("mode", 0))]
	if r.get("mode", 0) != 0:
		notes.append("Bake mode only. Verify direct light inclusion before applying a bake.")
	return _result(light, " ".join(notes))


static func convert(r: Dictionary) -> Dictionary:
	return _convert_record(r)


static func _convert_record(r: Dictionary) -> Dictionary:
	var origin := _vector(r.get("position"))
	var f := _vector(r.get("forward"))
	var u := _vector(r.get("up"))
	if not origin.is_finite() or not f.is_finite() or not u.is_finite() \
			or absf(f.length_squared() - 1) > 0.0001 or absf(u.length_squared() - 1) > 0.0001 \
			or absf(f.dot(u)) > 0.0001:
		return _result(null, "Invalid world frame.")
	if r.get("type") == "probe":
		return _probe(r, origin)
	var result := _light(r)
	if result.node != null:
		result.node.transform = Transform3D(Basis.looking_at(f, u), origin)
	return result


static func panorama(texture: Texture2D, strength: float) -> Sky:
	if texture == null or not _number(strength) or texture.get_width() != texture.get_height() * 2:
		return null
	var material := PanoramaSkyMaterial.new()
	material.panorama = texture
	material.energy_multiplier = strength
	var sky := Sky.new()
	sky.sky_material = material
	return sky


func ll125_features(_renderer: String) -> Dictionary:
	return {"lights": 1, "probes": 1, "environment": 1, "lighting126": 1}


func ll125_reset() -> void:
	_latest.clear()
	_pending_sky = 0
	hdr_assets.clear()


# Only claim the bridge's own direct children, never a local light or camera.
static func _retire(parent: Node, family: String, legacy: bool) -> void:
	for child in parent.get_children():
		var owned: bool = not family.is_empty() and child.get_meta(MARK, "") == family
		if legacy and child is Light3D and is_same(child.get_meta("blendity_part", false), true):
			owned = true
		if owned and not child.get_meta("blendity_override", false):
			parent.remove_child(child)
			child.free()


func ll125_applied(applier, j: Dictionary) -> void:
	if j.get("t") == "light":
		var parent: Node3D = applier._alive(int(j.get("id", 0)))
		if parent == null:
			return
		# Legacy apply runs first. Keep the overridden set and discard its new fallback.
		for child in parent.get_children():
			if child.get_meta(MARK, "") != "lights":
				continue
			if parent.get_meta("blendity_override", false) or child.get_meta("blendity_override", false):
				_retire(parent, "", true)
				return
		_retire(parent, "lights", false)


static func _stage(records: Array, family: String) -> Variant:
	var nodes: Array[Node3D] = []
	var messages := PackedStringArray()
	for record in records:
		var valid := record is Dictionary
		if valid and family == "lights":
			valid = record.get("ordinal") == nodes.size() and not record.has("type")
		var result := _convert_record(record) if valid else _result(null, "Invalid emitter list.")
		if result.warning != "" and not messages.has(result.warning):
			messages.append(result.warning)
		if result.node == null:
			for n in nodes:
				n.free()
			push_warning("Blendity: " + " ".join(messages))
			return null
		nodes.append(result.node)
	if not messages.is_empty():
		push_warning("Blendity: " + " ".join(messages))
	return nodes


static func _group_positions(body: Dictionary) -> Variant:
	if body.has("retire"):
		return PackedVector3Array() if body.size() == 2 and is_same(body.retire, true) else null
	var positions: Variant = body.get("positions")
	var samples: Variant = body.get("sh", [])
	var enabled: Variant = body.get("enabled", true)
	if not positions is Array or positions.size() > PROBE_LIMIT or not enabled is bool:
		return null
	if not samples is Array or (not samples.is_empty() and samples.size() != positions.size()):
		return null
	if body.has("dering"):
		var dering: Variant = body.dering
		if not dering is Dictionary or not _code(dering.get("mode"), 2) or not _number(dering.get("width"), 3, 16):
			return null
	for row in samples:
		if not row is Array or row.size() != 27:
			return null
		for coefficient in row:
			if not _number(coefficient, -3.402823466e38, 3.402823466e38):
				return null
	var points := PackedVector3Array()
	for entry in positions:
		var point := _vector(entry)
		if not point.is_finite():
			return null
		if enabled:
			points.append(_godot_position(point))
	return points


static func _apply_group(applier, parent: Node3D, body: Dictionary) -> bool:
	var points: Variant = _group_positions(body)
	if points == null:
		return false
	var local := PackedVector3Array()
	if not points.is_empty():
		var inverse := _owner_inverse(applier.root, parent)
		if not inverse.is_finite():
			return false
		for point: Vector3 in points:
			var placement := inverse * point
			if not placement.is_finite():
				return false
			local.append(placement)
	var had_probes := false
	for child in parent.get_children():
		if child.get_meta(MARK, "") == "probe_group":
			had_probes = true
	_retire(parent, "probe_group", false)
	for i in local.size():
		var probe := LightmapProbe.new()
		probe.name = "Blendity LightmapProbe %d" % (i + 1)
		probe.position = local[i]
		probe.set_meta(MARK, "probe_group")
		parent.add_child(probe, true)
		applier._own(probe)
	if had_probes or not local.is_empty():
		applier.mark_local_probe_bake()
	return true


# Accumulate local transforms through the link root even in a detached snapshot.
static func _owner_inverse(root: Node, parent: Node3D) -> Transform3D:
	var frame := parent.transform
	var ancestor := parent.get_parent()
	while ancestor is Node3D and ancestor != root:
		frame = ancestor.transform * frame
		ancestor = ancestor.get_parent()
	var determinant := frame.basis.determinant()
	if ancestor != root or not frame.is_finite() or not is_finite(determinant) or absf(determinant) < 1e-10:
		return Transform3D(Basis.IDENTITY, Vector3.INF)
	return frame.affine_inverse()


# The caller supplies a session-resolved HDR image. Never load a peer path or
# interpret a legacy PNG texture ID as an HDR resource.
static func apply_panorama(world: WorldEnvironment, r: Dictionary, texture: ImageTexture) -> bool:
	if world == null or world.environment == null or texture == null or r.get("mode") != 2:
		return false
	if not texture.get_format() in [Image.FORMAT_RGBH, Image.FORMAT_RGBAH, Image.FORMAT_RGBF, Image.FORMAT_RGBAF, Image.FORMAT_RGBE9995]:
		return false
	if not _number(r.get("strength")) or not _number(r.get("rotation_deg"), -3.4e38):
		return false
	var sky := panorama(texture, r.strength)
	if sky == null:
		return false
	var env := world.environment.duplicate() as Environment
	env.background_mode = Environment.BG_SKY
	env.background_energy_multiplier = 1.0
	env.sky = sky
	env.sky_rotation = Vector3(0, deg_to_rad(r.rotation_deg), 0)
	world.environment = env
	return true


# Mode 0 has no solar disc or HDR asset. Godot has no separate global
# reflection multiplier for this sky, so accept only the neutral setting.
static func _apply_gradient(applier, world: WorldEnvironment, body: Dictionary) -> bool:
	if world == null or world.environment == null or not is_same(world.get_meta("blendity_world", false), true) \
			or world.get_meta("blendity_override", false) or body.get("hdri_asset") != "0" \
			or body.get("reflection_intensity") != 1 or body.get("rotation_deg") != 0 \
			or not _number(body.get("strength")):
		return false
	for field in ["sky", "equator", "ground"]:
		var rgb := _vector(body.get(field))
		if not rgb.is_finite() or rgb[rgb.min_axis_index()] < 0:
			return false
	# Keep the linked fog and look. Never mutate the previous shared sky.
	var env := world.environment.duplicate() as Environment
	env.sky = null
	env.sky_rotation = Vector3.ZERO
	env.background_mode = Environment.BG_SKY
	env.background_energy_multiplier = body.strength
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	applier._set_sky(env, "gradient", body)
	world.environment = env
	return true


func ll125_receive(applier, j: Dictionary, bin: PackedByteArray) -> bool:
	if not bin.is_empty():
		return false
	if j.get("t") != "ll125_lights" or j.get("feature") != "lights" or j.get("v") != 1:
		return false
	if not j.get("body") is Dictionary:
		return false
	var body: Dictionary = j.body
	var family: Variant = body.get("type")
	var id := _revision(j.get("owner"))
	var rev := _revision(j.get("revision"))
	if family not in ["environment", "lights", "probe", "probe_group"]:
		return false
	if family == "probe_group" and (j.get("owner") != str(id) or j.get("revision") != str(rev)):
		return false
	var key := str(family, "/", id)
	if rev <= _latest.get(key, 0):
		return false
	if family == "environment" and j.get("owner") == "0":
		if rev < _pending_sky or not _code(body.get("mode"), 3):
			return false
		var world := applier.root.get_node_or_null("Blendity World") as WorldEnvironment
		if body.mode != 2:
			_latest[key] = rev
			return body.mode == 0 and _apply_gradient(applier, world, body)
		_pending_sky = rev
		var asset: Variant = body.get("hdri_asset")
		if world == null or not world.get_meta("blendity_world", false) \
				or world.get_meta("blendity_override", false) or not asset is String \
				or asset == "0" or not apply_panorama(world, body, hdr_assets.get(asset)):
			push_warning("Blendity: HDR panorama unavailable. Keep current sky or assign locally.")
		else:
			_latest[key] = rev
			push_warning("Blendity: HDR preview. Verify orientation and reflection intensity locally.")
			return true
		return false
	if family == "environment" or id == 0:
		return false
	if family == "probe":
		if _revision(body.get("owner")) != id or _revision(body.get("revision")) != rev:
			return false
		if body.get("kind") != 1:
			if body.get("kind") == 0 and not body.has("retire"):
				push_warning("Blendity: Irradiance volume unavailable. Bake LightmapGI locally.")
			return false
	var parent: Node3D = applier._alive(id)
	if parent == null or parent.get_meta("blendity_override", false):
		return false
	for child in parent.get_children():
		var managed_probe: bool = family in ["probe", "probe_group"] and child.get_meta(MARK, "") == family
		if not child.get_meta("blendity_override", false) and not (managed_probe and child.get_child_count() > 0):
			continue
		if child.get_meta(MARK, "") == family:
			return false
		if family == "lights" and child is Light3D and is_same(child.get_meta("blendity_part", false), true):
			return false
	if family == "probe_group":
		if not _apply_group(applier, parent, body):
			return false
		_latest[key] = rev
		return true
	if family == "probe" and body.has("retire"):
		if is_same(body.retire, true):
			_retire(parent, family, false)
			_latest[key] = rev
			return true
		return false
	var records: Variant = body.get("lights") if family == "lights" else [body]
	if not records is Array or records.size() > LIMIT:
		push_warning("Blendity: malformed or oversized lighting list. Reduce to 64 emitters per owner.")
		return false
	if records.is_empty():
		_retire(parent, family, true)
		_latest[key] = rev
		return true
	var inverse := _owner_inverse(applier.root, parent)
	if not inverse.is_finite():
		return false
	var nodes: Variant = _stage(records, family)
	if nodes == null:
		return false
	for node in nodes:
		node.transform = inverse * node.transform
		if not node.transform.is_finite():
			for staged in nodes:
				staged.free()
			return false
	_retire(parent, family, family == "lights")
	for node in nodes:
		node.set_meta(MARK, family)
		parent.add_child(node, true)
		applier._own(node)
	_latest[key] = rev
	return true
