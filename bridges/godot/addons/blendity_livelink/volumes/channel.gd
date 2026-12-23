# SPDX-License-Identifier: GPL-2.0-or-later
extends RefCounted
## One local binding. No peer field selects a camera, bus, resource or callable.
const Depth = preload("depth.gd")
var actor: Node
var layers := {}
var _key: String
var _camera: Camera3D
var _bus: String
var _original: Environment
var _copy: Environment
var _base_db := 0.0
var _applied_db := 0.0
var _active := false


func _init(root: Node, key: String, camera: Camera3D, bus: String) -> void:
	actor = root
	_key = key
	_camera = camera
	_bus = bus


static func id_before(a: String, b: String) -> bool:
	return a.length() < b.length() if a.length() != b.length() else a < b


func _below(a: String, b: String) -> bool:
	if layers[a].priority == layers[b].priority:
		return id_before(b, a)
	return layers[a].priority < layers[b].priority


func _number(value: Variant, low: float, high: float) -> bool:
	return (value is float or value is int) and value >= low and value <= high


func _target(group: Dictionary) -> float:
	var visual := _bus.is_empty()
	if group.get("cameras" if visual else "listeners") != true or not group.get("effects") is Array:
		return -1
	for effect in group.effects:
		if not effect is Dictionary or effect.get("key") != _key or effect.get("version") != 1:
			continue
		if effect.get("purpose") != ("environment" if visual else "audio"):
			continue
		if not effect.get("fields") is Dictionary:
			continue
		var field: Variant = effect.fields.get("fog_density" if visual else "gain")
		if field is Dictionary and field.get("type") == "number":
			if _number(field.get("value"), 0, 1000 if visual else 1):
				return field.value
	return -1


func update(occupied: Dictionary, groups: Dictionary, delta: float) -> bool:
	var visual := _bus.is_empty()
	var index := -1 if visual else AudioServer.get_bus_index(_bus)
	if (not is_instance_valid(actor) or not actor.is_inside_tree()
			or (visual and (not is_instance_valid(_camera) or not _camera.is_inside_tree()))
			or (not visual and index < 0)):
		restore()
		return false
	if _active and ((_camera and _camera.environment != _copy)
			or (not visual and not is_equal_approx(AudioServer.get_bus_volume_db(index), _applied_db))):
		# Project replaced our output. Relinquish it without overwriting the edit.
		return false
	var seen := {}
	for contact in occupied:
		if contact[1] != actor.get_instance_id():
			continue
		var id: String = contact[0]
		var group: Dictionary = groups[id].data
		var target := _target(group)
		if (target < 0 or not _number(group.get("weight"), 0, 1)
				or not _number(group.get("transition"), 0, 86400)
				or not _number(group.get("distance"), 0, 1e9)
				or not _number(group.get("priority"), -2147483648, 2147483647)):
			continue
		var weight: float = group.weight
		if group.distance > 0:
			var point: Vector3 = _camera.global_position if visual else occupied[contact][0].body.global_position
			weight *= Depth.weight(point, groups[id].sensors, group.distance)
		if not layers.has(id):
			layers[id] = {"progress": 0.0, "value": target, "priority": group.priority,
				"transition": group.transition}
		layers[id].weight = weight
		seen[id] = true
	for id in layers.keys():
		var layer: Dictionary = layers[id]
		var step: float = delta / layer.transition if layer.transition > 0 else 1
		layer.progress = move_toward(layer.progress, 1 if seen.has(id) else 0, step)
		if layer.progress == 0:
			layers.erase(id)
	# Retain progress at a spatial boundary without taking ownership of an output.
	if not layers.values().any(func(layer): return layer.weight * layer.progress > 0):
		restore()
		return true
	if not _active:
		if visual:
			_original = _camera.environment
			var source := _original if _original else _camera.get_world_3d().environment
			_copy = source.duplicate() if source else Environment.new()
			_camera.environment = _copy
		else:
			_base_db = AudioServer.get_bus_volume_db(index)
		_active = true
	var value := 1.0
	if visual:
		var baseline := _original if _original else _camera.get_world_3d().environment
		value = baseline.fog_density if baseline and baseline.fog_enabled else 0.0
	var order := layers.keys()
	order.sort_custom(_below)
	for id in order:
		var layer: Dictionary = layers[id]
		value = lerpf(value, layer.value, layer.progress * layer.weight)
	if visual:
		_copy.fog_enabled = value > 0
		_copy.fog_density = value
	else:
		_applied_db = _base_db + linear_to_db(maxf(value, 0.00001))
		AudioServer.set_bus_volume_db(index, _applied_db)
	return true


func restore() -> void:
	if not _active:
		return
	if _bus.is_empty():
		if is_instance_valid(_camera) and _camera.environment == _copy:
			_camera.environment = _original
		_copy = null
	else:
		var index := AudioServer.get_bus_index(_bus)
		if index >= 0 and is_equal_approx(AudioServer.get_bus_volume_db(index), _applied_db):
			AudioServer.set_bus_volume_db(index, _base_db)
	_active = false
