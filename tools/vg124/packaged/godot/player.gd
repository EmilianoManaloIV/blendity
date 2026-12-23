# SPDX-License-Identifier: GPL-2.0-or-later
extends Node3D

@export var actor_id: String
@export var positions: Array
@export var handlers: Array

var events := []
var actions := []
var samples := []
var tick := -1


func observe(runtime: Node) -> void:
	for pair in [["group_entered", "Enter"], ["group_exited", "Exit"], ["group_cancelled", "Cancel"]]:
		var callback := _event.bind(pair[1])
		if not runtime.is_connected(pair[0], callback):
			runtime.connect(pair[0], callback)


func _event(group: String, actor: Node, kind: String) -> void:
	var row := [tick, actor.get_meta("actor_id", "") if actor else "", group, kind]
	events.append(row)
	var groups: Dictionary = get_node("Blendity Live Link").get_meta("blendity_volume_groups")
	for effect in groups[group].effects:
		if effect.purpose == "trigger" and effect.version == 1 and effect.key in handlers:
			actions.append(row + [effect.key])


func report() -> void:
	var groups: Dictionary = get_node("Blendity Live Link").get_meta("blendity_volume_groups")
	var group: Dictionary = groups["100"]
	var profiles := []
	for effect in group.effects:
		profiles.append([effect.id, effect.purpose, effect.version, effect.key])
	var result := {"group": group.group, "profiles": profiles, "handlers": handlers,
		"events": events, "actions": actions, "weights": [[actor_id, group.group, samples]]}
	var output := FileAccess.open(OS.get_environment("VG_RESULT"), FileAccess.WRITE)
	output.store_string(JSON.stringify(result))
	output.close()


func _ready() -> void:
	var runtime = get_node("Blendity Live Link/BlendityVolumes")
	observe(runtime)
	var actor := CharacterBody3D.new()
	actor.set_meta("actor_id", actor_id)
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.01
	shape.shape = sphere
	actor.add_child(shape)
	actor.position = _point(positions[0])
	add_child(actor)
	var base := AudioServer.get_bus_volume_db(0)
	runtime.bind_audio(actor, "Master", "lobby.audio")
	for i in positions.size():
		tick = i
		actor.position = _point(positions[i])
		# Wait for area notifications and the runtime's full-step reduction.
		for frame in 4:
			await get_tree().physics_frame
		# For gain 0.5, linear output = 1 - 0.5 * applied weight.
		samples.append(2.0 * (1.0 - db_to_linear(AudioServer.get_bus_volume_db(0) - base)))
	report()
	get_tree().quit()


func _point(p: Array) -> Vector3:
	return Vector3(-p[0], p[1], p[2])
