# SPDX-License-Identifier: GPL-2.0-or-later
# Attach to an empty main Node for both headless and exported game checks.
extends Node
const Runtime = preload("res://addons/blendity_livelink/volumes/runtime.gd")
var events := []
var failures := 0


func check(ok: bool, label: String) -> void:
	if not ok:
		failures += 1
		push_error(label + " " + str(events))


func settle() -> void:
	for i in 6:
		await get_tree().physics_frame


func box(parent: Node3D, x: float, size: float) -> CollisionShape3D:
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = Vector3.ONE * size
	shape.position.x = x
	parent.add_child(shape)
	return shape


func _ready() -> void:
	var scene := Node3D.new()
	var runtime := Runtime.new()
	var actor := Node3D.new()
	actor.add_to_group("blendity_actor")
	var body := CharacterBody3D.new()
	actor.add_child(body)
	box(body, -0.1, 0.2)
	box(body, 0.1, 0.2)
	actor.position.x = -5
	scene.add_child(actor)
	var camera := Camera3D.new()
	var baseline := Environment.new()
	camera.environment = baseline
	actor.add_child(camera)
	var area := Area3D.new()
	scene.add_child(area)
	var left := box(area, -1, 2)
	var right := box(area, 1, 2)
	left.set_meta("blendity_volume_members", {"2": ["1"], "10": ["1"], "3": ["1"]})
	right.set_meta("blendity_volume_members", {"2": ["2"], "10": ["2"]})
	var group := {"group": "2", "enabled": true, "actors": true, "listeners": true,
		"cameras": true, "mask": 1, "weight": 1, "priority": 0, "distance": 1,
		"transition": 0, "members": [{"id":"1","enabled":true},{"id":"2","enabled":true}],
		"effects": [
			{"purpose":"environment","version":1,"key":"fog",
				"fields":{"fog_density":{"type":"number","value":0.3}}},
			{"purpose":"audio","version":1,"key":"quiet",
				"fields":{"gain":{"type":"number","value":0.5}}}]}
	var other := group.duplicate(true)
	other.group = "10"
	other.effects = []
	var invalid := group.duplicate(true)
	invalid.group = "3"
	invalid.members.append(invalid.members[0])
	scene.set_meta("blendity_volume_groups", {"2":group, "10":other, "3":invalid})
	scene.add_child(runtime)
	runtime.group_entered.connect(func(id, root):
		check(root == actor, "logical actor")
		events.append("+" + id))
	runtime.group_exited.connect(func(id, _root): events.append("-" + id))
	runtime.group_cancelled.connect(func(id, _root): events.append("!" + id))
	add_child(scene)
	AudioServer.add_bus()
	var bus := AudioServer.bus_count - 1
	AudioServer.set_bus_name(bus, "VolumeTest")
	AudioServer.set_bus_volume_db(bus, -3)
	runtime.bind_audio(actor, "VolumeTest", "quiet")
	runtime.bind_camera(actor, camera, "fog")
	await settle()
	check(events.is_empty(), "outside")
	actor.position.x = -1
	await settle()
	check(events == ["+2","+10"], "ordered single entry")
	check(camera.environment != baseline and not baseline.fog_enabled
		and is_equal_approx(camera.environment.fog_density, 0.3), "local environment")
	check(is_equal_approx(AudioServer.get_bus_volume_db(bus), -3 + linear_to_db(0.5)), "bus")
	camera.position.z = 3
	await settle()
	check(camera.environment == baseline, "offset camera outside")
	camera.position.z = 0
	actor.position.x = 0
	await settle()
	check(is_equal_approx(camera.environment.fog_density, 0.3), "shared face depth")
	actor.position.x = 1
	await settle()
	check(events == ["+2","+10"], "seam")
	actor.position.x = 5
	await settle()
	check(events == ["+2","+10","-2","-10"], "teleport")
	check(camera.environment == baseline, "camera restored")
	actor.position.x = 1
	await settle()
	right.queue_free()
	await settle()
	check(events.slice(4) == ["+2","+10","!2","!10"], "sensor removal")
	actor.position.x = -1
	await settle()
	remove_child(scene)
	check(events.slice(8) == ["+2","+10","!2","!10"], "scene unload")
	check(camera.environment == baseline and AudioServer.get_bus_volume_db(bus) == -3, "restored")
	scene.free()
	AudioServer.remove_bus(bus)
	print("volume test failures ", failures, " trace ", events)
	get_tree().quit(1 if failures else 0)
