# SPDX-License-Identifier: GPL-2.0-or-later
# Run as --script in a scratch Godot project with the addon under res://addons/.
# Exercise both physical light settings in separate project launches.
extends SceneTree

const Lighting := preload("res://addons/blendity_livelink/lighting.gd")
const PHYSICAL := "rendering/lights_and_shadows/use_physical_light_units"
var failures := 0
var completed := 0


class Receiver:
	var root := Node3D.new()
	var target := Node3D.new()

	func _init() -> void:
		root.add_child(target)
		target.owner = root
		target.position = Vector3(4, 0, 3)

	func _alive(id: int) -> Node3D:
		return target if id == 42 else null

	func _own(node: Node) -> void:
		node.owner = root


func _initialize() -> void:
	_sun_and_area()
	_local_lights()
	_invalid_lights()
	_probes()
	_replacement()
	_worlds()
	print("1110 groups completed ", completed, "/6, failures ", failures)
	quit(0 if completed == 6 and failures == 0 else 1)


func _check(ok: bool, label: String) -> void:
	if not ok:
		push_error(label)
		failures += 1


func _record(kind: int, unit: int, intensity: float) -> Dictionary:
	return {
		"ordinal": 0, "position": [1, 2, 3], "forward": [0, 0, 1], "up": [0, 1, 0],
		"kind": kind, "unit": unit, "assumed_unit": 0, "intensity": intensity,
		"color": [1, 0.5, 0.25], "kelvin": 0, "range_m": 17, "inner_deg": 0,
		"outer_deg": 40, "width_m": 2, "height_m": 1, "mode": 0, "shadows": 1,
		"shadow_strength": 0.7, "shadow_radius_m": 0, "shadow_angle_deg": 0,
	}


func _sun_and_area() -> void:
	var sun := Lighting.convert(_record(0, 1, 1000))
	# Lambertian 2 square metre panel at 50 nits emits 100 pi lumens.
	var panel := Lighting.convert(_record(3, 4, 50))
	var flux := Lighting.convert(_record(3, 3, 100 * PI))
	var key := sun.node as DirectionalLight3D
	var area := panel.node as SpotLight3D
	var equivalent := flux.node as SpotLight3D
	_check(key != null and area != null and equivalent != null, "Sun and area nodes")
	_check(key.get_parent() == null and key.position == Vector3(1, 2, 3), "Detached sun")
	_check(-key.basis.z == Vector3.BACK, "Sun faces source +Z")
	_check(key.light_color.srgb_to_linear().is_equal_approx(Color(1, 0.5, 0.25)), "Linear tint")
	_check(key.shadow_enabled and is_equal_approx(key.shadow_opacity, 0.7), "Shadow strength")
	_check(panel.status == "preview" and panel.warning.to_lower().contains("area"), "Area warning")
	_check(area.spot_range == 17 and area.spot_angle > 80, "Wide area approximation")
	if ProjectSettings.get_setting(PHYSICAL, false):
		_check(is_equal_approx(key.get_param(Light3D.PARAM_INTENSITY), 1000), "Sun lux")
		for light in [area, equivalent]:
			_check(is_equal_approx(light.get_param(Light3D.PARAM_INTENSITY), 100 * PI), "Flux")
	else:
		_check(sun.warning.to_lower().contains("physical"), "Nonphysical warning")
		_check(is_equal_approx(key.light_energy / area.light_energy, 10), "Relative axial energy")
		_check(is_equal_approx(area.light_energy, equivalent.light_energy), "Equivalent panels")
	key.free()
	area.free()
	equivalent.free()
	completed += 1


func _local_lights() -> void:
	var record := _record(2, 0, 100)
	record.assumed_unit = 2
	record.inner_deg = 20
	record.mode = 2
	var result := Lighting.convert(record)
	var spot := result.node as SpotLight3D
	_check(spot.spot_angle == 20 and spot.spot_range == 17, "Half cone and range")
	_check(spot.light_bake_mode == Light3D.BAKE_STATIC, "Baked spot")
	_check(result.warning.to_lower().contains("assum"), "Legacy assumption disclosed")
	var bulb := _record(1, 2, 100)
	bulb.shadows = 0
	bulb.mode = 1
	var omni := Lighting.convert(bulb).node as OmniLight3D
	_check(not omni.shadow_enabled and omni.omni_range == 17, "Shadowless bulb")
	_check(omni.light_bake_mode == Light3D.BAKE_DYNAMIC, "Mixed bulb")
	if ProjectSettings.get_setting(PHYSICAL, false):
		_check(is_equal_approx(spot.get_param(Light3D.PARAM_INTENSITY), 100 * PI), "Spot candela")
		_check(is_equal_approx(omni.get_param(Light3D.PARAM_INTENSITY), 400 * PI), "Bulb candela")
	spot.free()
	omni.free()
	completed += 1


func _invalid_lights() -> void:
	for patch in [
		{"intensity": NAN}, {"range_m": INF}, {"range_m": 0}, {"unit": 1},
		{"unit": 0}, {"assumed_unit": 2}, {"kind": 2.5}, {"outer_deg": 180},
		{"inner_deg": 50}, {"shadow_strength": 1.1}, {"color": [1, -1, 0]},
		{"up": [0, 0, 1]}, {"position": []}, {"mode": 3}, {"kelvin": 999},
	]:
		var record := _record(2, 2, 100)
		record.merge(patch, true)
		var result := Lighting.convert(record)
		_check(result.status == "failed" and result.node == null, str("Reject ", patch))
		if result.node != null:
			result.node.free()
	completed += 1


func _probes() -> void:
	var body := {
		"type": "probe", "owner": "42", "revision": "1", "kind": 1, "capture": null,
		"position": [1, 2, 3], "forward": [0, 0, 1], "up": [0, 1, 0],
		"center": [1, 2, 2], "size_m": [2, 3, 4], "projection": true, "intensity": 2,
	}
	var result := Lighting.convert(body)
	var probe := result.node as ReflectionProbe
	_check(probe.size == Vector3(2, 3, 4) and probe.box_projection, "Local reflection box")
	_check(probe.position + probe.origin_offset == Vector3(1, 2, 3), "Capture eye")
	_check(probe.update_mode == ReflectionProbe.UPDATE_ONCE, "One local capture")
	_check(result.status == "preview" and result.warning.contains("recapture"), "No imported bake")
	probe.free()
	body.kind = 0
	result = Lighting.convert(body)
	_check(result.status == "skipped" and result.node == null and result.warning != "", "No fake SH")
	completed += 1


func _send(link: Lighting, receiver: Receiver, revision: int, body: Dictionary) -> void:
	var envelope := {
		"t": "ll125_lights", "feature": "lights", "v": 1, "version": 1, "peer": "godot-a",
		"scene": "room", "session": "s1", "owner": "0" if body.type == "environment" else "42",
		"revision": str(revision), "body": body,
	}
	link.ll125_receive(receiver, JSON.parse_string(JSON.stringify(envelope)), PackedByteArray())


func _replacement() -> void:
	var link := Lighting.new()
	var receiver := Receiver.new()
	var target := receiver.target
	var local := OmniLight3D.new()
	target.add_child(local)
	var legacy := OmniLight3D.new()
	legacy.set_meta("blendity_part", true)
	target.add_child(legacy)
	var sun := _record(0, 1, 1000)
	_send(link, receiver, 2, {"type": "lights", "lights": [sun]})
	var managed := target.get_child(1) as DirectionalLight3D
	_check(target.get_child_count() == 2 and not is_instance_valid(legacy), "Replace legacy only")
	_check(managed.owner == receiver.root and managed.position == Vector3(-3, 2, 0), "Local pose")
	var bad := _record(2, 1, 100)
	bad.ordinal = 1
	_send(link, receiver, 3, {"type": "lights", "lights": [sun, bad]})
	_send(link, receiver, 1, {"type": "lights", "lights": []})
	_check(is_instance_valid(managed) and target.get_child_count() == 2, "Atomic failure and replay")
	for overridden in [target, managed]:
		overridden.set_meta("blendity_override", true)
		var fallback := OmniLight3D.new()
		fallback.set_meta("blendity_part", true)
		target.add_child(fallback)
		link.ll125_applied(receiver, {"t": "light", "id": 42})
		_check(is_instance_valid(managed) and not is_instance_valid(fallback), "Override excludes legacy duplicate")
		_check(target.get_child_count() == 2 and is_instance_valid(local), "Unrelated light preserved")
		overridden.remove_meta("blendity_override")
	target.scale = Vector3.ZERO
	_send(link, receiver, 4, {"type": "lights", "lights": []})
	_check(not is_instance_valid(managed), "Clear on zero scale")
	target.transform = Transform3D.IDENTITY
	_send(link, receiver, 3, {"type": "lights", "lights": [sun]})
	_check(target.get_child_count() == 1, "Clear rejects stale owner list")
	link.ll125_reset()
	_send(link, receiver, 1, {"type": "lights", "lights": [sun]})
	_check(target.get_child_count() == 2, "Reconnect resets revisions")
	_send(link, receiver, 2, {"type": "lights", "lights": []})
	_check(target.get_child_count() == 1 and target.get_child(0) == local, "Reconnect clears managed")
	receiver.root.free()
	completed += 1


func _worlds() -> void:
	var link := Lighting.new()
	var receiver := Receiver.new()
	var unrelated := WorldEnvironment.new()
	unrelated.environment = Environment.new()
	receiver.root.add_child(unrelated)
	var world := WorldEnvironment.new()
	world.name = "Blendity World"
	world.environment = unrelated.environment
	receiver.root.add_child(world)
	var original := world.environment
	var body := {
		"type": "environment", "mode": 2, "rotation_deg": 90, "strength": 2, "hdri_asset": "42",
	}
	world.set_meta("blendity_world", true)
	var ldr := ImageTexture.create_from_image(Image.create(4, 2, false, Image.FORMAT_RGBA8))
	_check(not Lighting.apply_panorama(world, body, ldr), "LDR is not decoded HDR")
	_send(link, receiver, 1, body)
	_check(world.environment == original, "Missing HDR preserves sky")
	var image := Image.create(4, 2, false, Image.FORMAT_RGBAF)
	image.fill(Color(4, 1, 1))
	var hdr := ImageTexture.create_from_image(image)
	world.remove_meta("blendity_world")
	link.hdr_assets["42"] = hdr
	_send(link, receiver, 1, body)
	_check(world.environment == original, "Matching name alone does not grant ownership")
	world.set_meta("blendity_world", true)
	_send(link, receiver, 1, body)
	_check(world.environment != original and unrelated.environment == original, "Isolate shared world")
	_check(original.sky == null, "Local sky unchanged")
	var material := world.environment.sky.sky_material as PanoramaSkyMaterial
	_check(material.panorama == hdr and material.energy_multiplier == 2, "Retry decoded HDR")
	_check(is_equal_approx(world.environment.sky_rotation.y, PI / 2), "HDR azimuth")
	receiver.root.free()
	completed += 1
