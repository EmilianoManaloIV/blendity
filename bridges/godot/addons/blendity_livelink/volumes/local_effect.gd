# SPDX-License-Identifier: GPL-2.0-or-later
extends RefCounted
## One registration per actor and profile. Output state never lives on a shared Resource.
const Binding = preload("binding.gd")
const Channel = preload("channel.gd")

var actor: Node
var source: Binding
var binding: Binding
var target: Variant
var contact: Array
var output: Variant
var priority: int
var _has_target: bool
var _active := false
var _original: Variant
var _applied: Variant
var _child: Node
var _elapsed := 0.0


func _init(owner: Node, resource: Binding, destination: Node) -> void:
	actor = owner
	source = resource
	binding = resource.duplicate()
	binding.fields = resource.fields.duplicate(true)
	target = destination
	_has_target = target != null
	contact = [binding.group_id, actor.get_instance_id()]
	match binding.purpose:
		"audio":
			output = binding.bus
		"damage", "healing":
			output = [binding.purpose, actor.get_instance_id(), binding.group_id, binding.profile_id]
		"streaming":
			output = ["scene", target.get_instance_id(), binding.scene.get_instance_id()]
		_:
			output = target.get_instance_id()


func live() -> bool:
	return (is_instance_valid(actor) and actor.is_inside_tree() and not actor.is_queued_for_deletion()
		and (not _has_target or (is_instance_valid(target) and target.is_inside_tree()
			and not target.is_queued_for_deletion())))


func outranks(other) -> bool:
	if priority != other.priority:
		return priority > other.priority
	if binding.group_id != other.binding.group_id:
		return Channel.id_before(binding.group_id, other.binding.group_id)
	return Channel.id_before(binding.profile_id, other.binding.profile_id)


func owns_output() -> bool:
	if not _active:
		return true
	match binding.purpose:
		"environment", "post_processing", "water":
			return is_instance_valid(target) and target.environment == _applied
		"audio":
			var index := AudioServer.get_bus_index(binding.bus)
			return index >= 0 and is_equal_approx(AudioServer.get_bus_volume_db(index), _applied)
		"navigation":
			return is_instance_valid(target) and [target.enabled, target.travel_cost] == _applied
		"streaming":
			return is_instance_valid(_child) and _child.get_parent() == target
	return true


func apply(delta: float, tick: Signal) -> void:
	if binding.purpose in ["damage", "healing"]:
		_elapsed += delta
		var interval: float = binding.fields.interval.value
		var count := floorf(_elapsed / interval)
		if count > 0:
			_elapsed -= count * interval
			var points: float = binding.fields.rate.value * interval * count
			tick.emit(binding.group_id, actor, -points if binding.purpose == "damage" else points)
		return
	if _active:
		return
	_active = true
	match binding.purpose:
		"environment", "post_processing", "water":
			_original = target.environment
			_applied = binding.environment.duplicate()
			target.environment = _applied
		"audio":
			var index := AudioServer.get_bus_index(binding.bus)
			_original = AudioServer.get_bus_volume_db(index)
			AudioServer.set_bus_volume_db(index,
				_original + linear_to_db(maxf(binding.fields.gain.value, 0.00001)))
			_applied = AudioServer.get_bus_volume_db(index)
		"navigation":
			_original = [target.enabled, target.travel_cost]
			target.enabled = not binding.fields.exclude.value
			target.travel_cost = binding.fields.cost.value
			_applied = [target.enabled, target.travel_cost]
		"streaming":
			_child = binding.scene.instantiate()
			if is_instance_valid(_child):
				target.add_child(_child)


func restore() -> void:
	_elapsed = 0
	if not _active:
		return
	if binding.purpose == "navigation" and is_instance_valid(target):
		if target.enabled == _applied[0]:
			target.enabled = _original[0]
		if target.travel_cost == _applied[1]:
			target.travel_cost = _original[1]
	elif owns_output():
		match binding.purpose:
			"environment", "post_processing", "water":
				target.environment = _original
			"audio":
				AudioServer.set_bus_volume_db(AudioServer.get_bus_index(binding.bus), _original)
			"streaming":
				_child.queue_free()
	_active = false
	_child = null
	_original = null
	_applied = null
