# SPDX-License-Identifier: GPL-2.0-or-later
extends Node
## Offline scene component. Only the project can opt a camera or bus into an effect.
signal group_entered(group: String, actor: Node)
signal group_stayed(group: String, actor: Node)
signal group_exited(group: String, actor: Node)
signal group_cancelled(group: String, actor: Node)

signal hazard_tick(group: String, actor: Node, points: float)

const Binding = preload("binding.gd")
const LocalEffect = preload("local_effect.gd")
const Channel = preload("channel.gd")
var _groups := {}
var _pairs := {}
var _occupied := {}
var _channels := {}
var _areas := []
var _local := {}
var _next_token := 0
var _relinquished := {}
var _exiting := false


# Register in the game after tree entry. Zero means rejected. Re-register
# after changing the resource. Only enabled is observed on the original.
func bind_local(actor: Node, binding: Binding, target: Node = null) -> int:
	if _exiting or not is_instance_valid(actor) or not actor.is_inside_tree() or binding == null:
		return 0
	if not _valid_id(binding.profile_id) or not _groups.has(binding.group_id):
		return 0
	var group: Dictionary = _groups[binding.group_id].data
	if not binding.matches(group) or not binding.supports(group, target):
		return 0
	for other in _local.values():
		if (other.actor == actor and other.binding.group_id == binding.group_id
				and other.binding.profile_id == binding.profile_id):
			return 0
	var effect := LocalEffect.new(actor, binding, target)
	if _channels.has(effect.output):
		return 0
	_next_token += 1
	_local[_next_token] = effect
	return _next_token


func unbind_local(token: int) -> void:
	var effect: LocalEffect = _local.get(token)
	if effect != null:
		_local.erase(token)
		if not effect.owns_output():
			_relinquished[effect.output] = true
		effect.restore()


func _update_local(current: Dictionary, delta: float) -> void:
	var winners := {}
	for token in _local.keys():
		var effect: LocalEffect = _local[token]
		if not effect.live():
			unbind_local(token)
			continue
		if not effect.owns_output():
			_relinquished[effect.output] = true
		if not effect.source.enabled or not current.has(effect.contact):
			continue
		var binding := effect.binding
		var group: Dictionary = _groups[binding.group_id].data
		if group.get("enabled") != true or not binding.supports(group, effect.target):
			continue
		if group.get("weight", 0) <= 0:
			continue
		if binding.purpose == "water" and effect.target.global_position.y >= binding.fields.surface.value:
			continue
		effect.priority = int(group.get("priority", 0))
		if not winners.has(effect.output) or effect.outranks(winners[effect.output]):
			winners[effect.output] = effect
	for output in _relinquished.keys():
		if not winners.has(output):
			_relinquished.erase(output)
		else:
			winners.erase(output)
	# Restore outgoing owners first so replacements capture the project baseline.
	for effect in _local.values():
		if winners.get(effect.output) != effect:
			effect.restore()
	for token in _local.keys():
		# A local hazard handler or scene _ready can unload or unbind.
		var effect: LocalEffect = _local.get(token)
		if effect and winners.get(effect.output) == effect and effect.live():
			effect.apply(delta, hazard_tick)


func bind_camera(actor: Node, camera: Camera3D, key: String) -> void:
	if is_instance_valid(camera):
		_bind(actor, camera.get_instance_id(), key, camera, "")


func bind_audio(actor: Node, bus: String, key: String) -> void:
	if not bus.is_empty() and AudioServer.get_bus_index(bus) >= 0:
		_bind(actor, bus, key, null, bus)


func _bind(actor: Node, target: Variant, key: String, camera: Camera3D, bus: String) -> void:
	if _exiting:
		return
	for token in _local.keys():
		if typeof(_local[token].output) == typeof(target) and _local[token].output == target:
			unbind_local(token)
	if _channels.has(target):
		_channels[target].restore()
		_channels.erase(target)
	if is_instance_valid(actor) and not key.is_empty():
		_channels[target] = Channel.new(actor, key, camera, bus)


func _enter_tree() -> void:
	_exiting = false
	var root := get_parent()
	var data: Variant = root.get_meta("blendity_volume_groups", {})
	if not data is Dictionary:
		return
	for id in data:
		var group: Variant = data[id]
		if not _valid_id(id) or not group is Dictionary or group.get("group") != id:
			continue
		if group.get("enabled") != true or not group.get("members") is Array:
			continue
		var members := {}
		for member in group.members:
			if not member is Dictionary or not _valid_id(member.get("id")) or members.has(member.id):
				members.clear()
				break
			members[member.id] = member.get("enabled") == true
		if not members.is_empty():
			_groups[id] = {"data": group, "members": members, "sensors": []}
	if _groups.is_empty():
		return
	for area: Area3D in root.find_children("*", "Area3D", true, false):
		for shape in area.get_children():
			if shape is CollisionShape3D and shape.has_meta("blendity_volume_members"):
				var refs: Variant = shape.get_meta("blendity_volume_members")
				if not refs is Dictionary:
					continue
				for id in refs:
					if _groups.has(id) and refs[id] is Array:
						for member in refs[id]:
							if _groups[id].members.get(member, false):
								_groups[id].sensors.append(shape)
								break
				if area.body_shape_entered.is_connected(_enter.bind(area)):
					continue
				area.body_shape_entered.connect(_enter.bind(area))
				area.body_shape_exited.connect(_leave.bind(area))
				_areas.append(area)


func _valid_id(id: Variant) -> bool:
	return (id is String and id.length() in range(1, 21) and id[0] >= "1" and id[0] <= "9"
		and id.is_valid_int() and (id.length() < 20 or id <= "18446744073709551615"))


func _enter(rid: RID, body: Node3D, other: int, local: int, area: Area3D) -> void:
	if not body is PhysicsBody3D:
		return
	var shape := area.shape_owner_get_owner(area.shape_find_owner(local)) as CollisionShape3D
	if not shape:
		return
	var refs: Variant = shape.get_meta("blendity_volume_members", {})
	if not refs is Dictionary:
		return
	var actor: Node = body
	while actor and not actor.is_in_group("blendity_actor"):
		actor = actor.get_parent()
	if not actor:
		# Floors and walls often intersect sensors. AnimatableBody3D inherits
		# StaticBody3D but still participates as a moving actor.
		if body is StaticBody3D and not body is AnimatableBody3D:
			return
		actor = body
	var ids := []
	for id in refs:
		if _groups.has(id) and refs[id] is Array:
			for member in refs[id]:
				if _groups[id].members.get(member, false):
					ids.append(id)
					break
	if not ids.is_empty():
		_pairs[[area.get_instance_id(), rid, other, local]] = {
			"actor": actor, "body": body, "shape": shape, "ids": ids, "area": area}


func _leave(rid: RID, _body: Node3D, other: int, local: int, area: Area3D) -> void:
	_pairs.erase([area.get_instance_id(), rid, other, local])


func _live(pair: Dictionary) -> bool:
	for node in [pair.shape, pair.body, pair.actor, pair.area]:
		if not is_instance_valid(node) or not node.is_inside_tree() or node.is_queued_for_deletion():
			return false
	return (not pair.shape.disabled and pair.shape.shape != null and pair.area.monitoring
		and pair.shape.get_parent() == pair.area)


func _ordered(a: Array, b: Array) -> bool:
	if a[0] == b[0]:
		return a[1] < b[1]
	return Channel.id_before(a[0], b[0])


func _physics_process(delta: float) -> void:
	# Reduce a complete step before publishing, including simultaneous seam crossings.
	var current := {}
	for contact in _pairs.keys():
		var pair: Dictionary = _pairs[contact]
		if not _live(pair):
			_pairs.erase(contact)
			continue
		for id in pair.ids:
			var data: Dictionary = _groups[id].data
			var mask: Variant = data.get("mask", 0)
			if not (mask is float or mask is int) or not (int(mask) & pair.body.collision_layer):
				continue
			var key := [id, pair.actor.get_instance_id()]
			if not current.has(key):
				current[key] = []
			current[key].append(pair)

	var previous := _occupied
	_occupied = current
	var keys := previous.keys()
	for key in current:
		if not previous.has(key):
			keys.append(key)
	keys.sort_custom(_ordered)
	for key in keys:
		var id: String = key[0]
		var pairs: Array = current.get(key, previous.get(key))
		var actor: Node = instance_from_id(key[1]) as Node
		var cancelled := not current.has(key) and not pairs.any(_live)
		if cancelled:
			for channel in _channels.values():
				if channel.actor == actor:
					channel.layers.erase(id)
		if _groups[id].data.get("actors") != true:
			continue
		if cancelled:
			group_cancelled.emit(id, actor)
		elif not current.has(key):
			group_exited.emit(id, actor)
		elif previous.has(key):
			group_stayed.emit(id, actor)
		else:
			group_entered.emit(id, actor)
		if not is_inside_tree():
			return
	for target in _channels.keys():
		if not _channels[target].update(current, _groups, delta):
			_channels.erase(target)
	_update_local(current, delta)


func _exit_tree() -> void:
	_exiting = true
	for token in _local.keys():
		unbind_local(token)
	_relinquished.clear()
	for area in _areas:
		if is_instance_valid(area):
			area.body_shape_entered.disconnect(_enter.bind(area))
			area.body_shape_exited.disconnect(_leave.bind(area))
	_areas.clear()
	for channel in _channels.values():
		channel.restore()
	_channels.clear()
	var keys := _occupied.keys()
	keys.sort_custom(_ordered)
	for key in keys:
		if _groups[key[0]].data.get("actors") == true:
			group_cancelled.emit(key[0], instance_from_id(key[1]) as Node)
	_occupied.clear()
	_pairs.clear()
	_groups.clear()
