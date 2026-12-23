# SPDX-License-Identifier: GPL-2.0-or-later
extends Node

const Runtime = preload("res://addons/blendity_livelink/volumes/runtime.gd")
const Binding = preload("res://addons/blendity_livelink/volumes/binding.gd")
var failures := 0
var entries := []
var ticks := []


func check(ok: bool, label: String) -> void:
	if not ok:
		failures += 1
		push_error(label)


func settle() -> void:
	for i in 8:
		await get_tree().physics_frame


func box(parent: Node3D, x: float, size: float) -> CollisionShape3D:
	var shape := CollisionShape3D.new()
	var geometry := BoxShape3D.new()
	geometry.size = Vector3.ONE * size
	shape.shape = geometry
	shape.position.x = x
	parent.add_child(shape)
	return shape


func profile(group: Dictionary, purpose: String, params: Dictionary) -> Binding:
	var binding := Binding.new()
	binding.group_id = group.group
	binding.profile_id = str(42 + group.profiles.size())
	binding.key = "hall"
	binding.purpose = purpose
	for field in params:
		var kind := "bool" if params[field] is bool else "number"
		binding.fields[field] = {"type": "string" if params[field] is String else kind,
			"value": params[field]}
	group.profiles.append(binding.profile_id)
	group.effects.append({"id": binding.profile_id, "key": binding.key, "purpose": purpose,
		"version": 1.0, "label": "Hall", "fields": binding.fields.duplicate(true)})
	return binding


func _ready() -> void:
	AudioServer.add_bus()
	var bus := AudioServer.bus_count - 1
	AudioServer.set_bus_name(bus, "Hall")
	for launch in 2:
		await visit(bus, launch == 1)
	AudioServer.remove_bus(bus)
	print("1114 volume failures=", failures)
	get_tree().quit(1 if failures else 0)


func visit(bus: int, edit: bool) -> void:
	entries.clear()
	ticks.clear()
	var room := Node3D.new()
	var area := Area3D.new()
	room.add_child(area)
	box(area, -1, 2).set_meta("blendity_volume_members", {"12": ["31"]})
	box(area, 1, 2).set_meta("blendity_volume_members", {"12": ["32"]})
	var wall := StaticBody3D.new()
	box(wall, -1, 0.25)
	room.add_child(wall)
	var actor := CharacterBody3D.new()
	actor.position.x = -5
	box(actor, 0, 0.25)
	add_child(actor)
	var eye := Camera3D.new()
	var baseline := Environment.new()
	eye.environment = baseline
	actor.add_child(eye)
	var region := NavigationRegion3D.new()
	add_child(region)
	var container := Node.new()
	add_child(container)
	var group := {"group":"12", "enabled":true, "actors":true, "listeners":true,
		"cameras":true, "mask":1, "weight":1, "priority":0, "profiles":[], "effects":[],
		"members":[{"id":"31","enabled":true},{"id":"32","enabled":true}]}
	profile(group, "audio", {"gain":0.5, "bus":"", "fade_in":0.0, "fade_out":0.0,
		"reverb":0.0, "loop":true})
	var audio: Binding = preload("res://hall.tres")
	var damage := profile(group, "damage", {"interval":0.05, "rate":10.0})
	var nav := profile(group, "navigation", {"area":"", "cost":3.0, "exclude":true})
	var stage := profile(group, "streaming", {"preload":0.0, "release_delay":0.0})
	stage.scene = PackedScene.new()
	var prop := Node.new()
	check(stage.scene.pack(prop) == OK, "pack stage")
	prop.free()
	var water := profile(group, "water", {"body":true, "camera":true, "surface":0.5})
	water.environment = Environment.new()
	water.environment.fog_enabled = true
	water.environment.fog_light_color = Color.BLUE
	var weather := profile(group, "environment", {"fog_density":0.2,
		"fog_r":1.0, "fog_g":1.0, "fog_b":1.0, "light":1.0})
	weather.environment = Environment.new()
	weather.environment.fog_enabled = true
	weather.environment.fog_density = 0.2
	var post := profile(group, "post_processing", {"contrast":1.5, "exposure":0.0,
		"tint_r":1.0, "tint_g":1.0, "tint_b":1.0, "saturation":1.0, "bloom":0.0,
		"vignette":0.0, "smooth":false})
	post.environment = Environment.new()
	post.environment.adjustment_enabled = true
	post.environment.adjustment_contrast = 1.5
	room.set_meta("blendity_volume_groups", {"12":group})
	var runtime := Runtime.new()
	room.add_child(runtime)
	runtime.group_entered.connect(func(id, body): entries.append([id, body]))
	runtime.hazard_tick.connect(func(_id, _body, points): ticks.append(points))
	add_child(room)
	var bad: Binding = audio.duplicate()
	bad.fields = audio.fields.duplicate(true)
	bad.fields.erase("loop")
	check(runtime.bind_local(actor, bad) == 0, "missing default rejected")
	bad.fields = audio.fields.duplicate(true)
	bad.fields.gain.value = 0.6
	check(runtime.bind_local(actor, bad) == 0, "changed gain rejected")
	bad.fields.gain.value = 0.5
	bad.fields.gain.type = "int"
	check(runtime.bind_local(actor, bad) == 0, "changed type rejected")
	check(runtime.bind_local(actor, audio) > 0, "audio accepted")
	check(runtime.bind_local(actor, audio) == 0, "reject duplicate")
	check(runtime.bind_local(actor, damage) > 0, "damage accepted")
	check(runtime.bind_local(actor, nav, region) > 0, "navigation accepted")
	check(runtime.bind_local(actor, stage, container) > 0, "scene accepted")
	var water_token := runtime.bind_local(actor, water, eye)
	check(water_token > 0, "water accepted")
	check(runtime.bind_local(actor, weather, eye) > 0, "weather accepted")
	var token := runtime.bind_local(actor, post, eye)
	check(token > 0, "post accepted")
	await settle()
	check(area.overlaps_body(wall) and entries.is_empty(), "untagged wall ignored")
	check(ticks.is_empty() and container.get_child_count() == 0, "no startup actions")
	actor.position.x = -1
	await settle()
	check(entries == [["12", actor]], "one actor visit")
	check(not ticks.is_empty() and ticks[0] < 0, "damage tick")
	check(not region.enabled and region.travel_cost == 3, "navigation changed")
	check(is_equal_approx(AudioServer.get_bus_volume_db(bus), linear_to_db(0.5)), "sound")
	check(eye.environment != baseline and eye.environment != water.environment
		and eye.environment.fog_light_color == Color.BLUE, "water tint wins")
	var child := container.get_child(0) if container.get_child_count() else null
	actor.position.x = 1
	await settle()
	check(entries.size() == 1 and child != null and container.get_child_count() == 1
		and container.get_child(0) == child, "one stage across seam")
	eye.position.y = 1
	await settle()
	check(is_equal_approx(eye.environment.fog_density, 0.2), "weather above surface")
	weather.enabled = false
	await settle()
	check(eye.environment.adjustment_contrast == 1.5, "camera after weather disabled")
	runtime.unbind_local(token)
	check(eye.environment == baseline, "last override released")
	eye.position.y = 0
	await settle()
	check(eye.environment != baseline, "water resumed")
	var expected := baseline
	if edit:
		weather.enabled = true
		expected = Environment.new()
		eye.environment = expected
		runtime.unbind_local(water_token)
		await settle()
		check(eye.environment == expected, "same-frame edit survives fallback")
	var cancelled := []
	runtime.group_cancelled.connect(func(_id, _actor):
		cancelled.append(runtime.bind_local(actor, audio)))
	room.free()
	check(cancelled == [0], "no registration during cancellation")
	await settle()
	check(eye.environment == expected and not baseline.fog_enabled, "unload restores camera")
	check(region.enabled and region.travel_cost == 1, "unload restores navigation")
	check(container.get_child_count() == 0, "unload removes stage")
	check(is_zero_approx(AudioServer.get_bus_volume_db(bus)), "unload restores sound")
	actor.free()
	container.free()
	region.free()
