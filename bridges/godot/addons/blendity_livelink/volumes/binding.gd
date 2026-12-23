# SPDX-License-Identifier: GPL-2.0-or-later
extends Resource
## Project-owned allowlist entry. Copy the approved effective VG1 fields into
## the resource at authoring time. Never construct this from a received packet.
@export var enabled := true
@export var group_id := ""
@export var profile_id := ""
@export_enum("post_processing", "environment", "water", "audio", "damage", "healing",
	"navigation", "streaming") var purpose := "environment"
@export var key := ""
@export var fields := {}
@export var environment: Environment
@export var bus := ""
@export var scene: PackedScene


func matches(group: Dictionary) -> bool:
	if not enabled or group.get("enabled") != true or group.get("group") != group_id:
		return false
	if not group.get("profiles") is Array or group.profiles.count(profile_id) != 1:
		return false
	if not group.get("effects") is Array or key.is_empty():
		return false
	var found := false
	for effect in group.effects:
		if not effect is Dictionary or effect.get("id") != profile_id:
			continue
		if found or effect.get("version") != 1 or effect.get("purpose") != purpose:
			return false
		if effect.get("key") != key or not effect.get("fields") is Dictionary:
			return false
		if effect.fields.size() != fields.size():
			return false
		for name in fields:
			if not _same_field(fields[name], effect.fields.get(name)):
				return false
		found = true
	return found


func _same_field(expected: Variant, actual: Variant) -> bool:
	if not expected is Dictionary or not actual is Dictionary:
		return false
	if expected.size() != 2 or actual.size() != 2 or expected.get("type") != actual.get("type"):
		return false
	var a: Variant = expected.get("value")
	var b: Variant = actual.get("value")
	match expected.get("type"):
		"number", "int":
			if not (a is float or a is int) or not (b is float or b is int):
				return false
			if expected.type == "int" and (a < -2147483648 or a > 2147483647 or a != floorf(a)):
				return false
			return is_finite(a) and a == b
		"bool":
			return a is bool and b is bool and a == b
		"string":
			return a is String and b is String and a == b
	return false


func _number(name: String, low: float, high: float) -> bool:
	var field: Variant = fields.get(name)
	return field is Dictionary and field.type == "number" and field.value >= low and field.value <= high


# Called only after exact matching. Native operations use local values exclusively.
func supports(group: Dictionary, target: Node) -> bool:
	match purpose:
		"environment", "post_processing", "water":
			if not target is Camera3D or environment == null or group.get("cameras") != true:
				return false
			if purpose == "water":
				return (_number("surface", -1e9, 1e9) and fields.get("camera", {}).get("value") == true
					and fields.camera.type == "bool")
			return true
		"audio":
			return (group.get("listeners") == true and not bus.is_empty()
				and AudioServer.get_bus_index(bus) >= 0 and _number("gain", 0, 1))
	if group.get("actors") != true:
		return false
	match purpose:
		"damage", "healing":
			return _number("rate", 0, 1e6) and _number("interval", 0.001, 86400)
		"navigation":
			return (target is NavigationRegion3D and _number("cost", 0.001, 1e6)
				and fields.get("exclude", {}).get("type") == "bool")
		"streaming":
			return target != null and scene != null and scene.can_instantiate()
	return false
