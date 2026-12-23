# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree

const Applier := preload("res://addons/blendity_livelink/link_applier.gd")
const Stream := preload("res://addons/blendity_livelink/link_stream.gd")
const Discovery := preload("res://addons/blendity_livelink/link_discovery.gd")
const GROUPS := &"blendity_volume_groups"
const MEMBERS := &"blendity_volume_members"
var failures := 0
var link: Applier


func check(ok: bool, label: String) -> void:
	print(("PASS " if ok else "FAIL ") + label)
	if not ok:
		failures += 1


func send(packet: Dictionary) -> void:
	var stream := Stream.new()
	stream.feed((JSON.stringify(packet) + "\n").to_utf8_buffer())
	var message = stream.next_message()
	link.apply(message[0], message[1])


func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var hello := Discovery.hello("Godot")
	check(hello.size() <= 512 and JSON.parse_string(hello.get_string_from_utf8()).vg == 1, "offer")
	var scene := Node3D.new()
	scene.name = "Room"
	link = Applier.new(scene, scene)
	send({"t":"object", "id":4, "name":"Door"})
	var part := {"part":"1", "shape":"box", "center":[0,0,0], "rotation":[0,0,0,1],
		"size":[1,1,1], "material":"", "layer":0, "mask":4294967295, "trigger":true}
	var other := part.duplicate()
	other.part = "2"
	var ac := {"t":"colliderSet", "v":2, "id":4, "seq":"1", "op":"set",
		"source":"71", "motion":"static", "parts":[part,other]}
	send(ac)
	var member := {"id":"31", "owner":"4", "part":"2", "source":"71", "enabled":true, "shape":"part"}
	var group := {"t":"vg1", "op":"set", "group":"12", "seq":"1", "index":0, "count":1,
		"name":"Hall", "enabled":true, "priority":0, "weight":1, "distance":0, "transition":0,
		"mask":4294967295, "actors":true, "cameras":true, "listeners":true, "color":[1,0,0,1],
		"profiles":["42"], "effects":[{"id":"42", "label":"Hall", "purpose":"audio", "version":1,
		"key":"hall", "fields":{"gain":{"type":"number","value":0.5}}}], "members":[member]}
	send(group)
	group.group = "13"
	send(group)
	link.objects[4].name = "Renamed"
	var manual := Node.new()
	manual.name = "Local"
	link.root.add_child(manual)
	manual.owner = scene
	var packed := PackedScene.new()
	check(packed.pack(scene) == OK and ResourceSaver.save(packed, "user://volume.tscn") == OK, "save")
	scene.free()
	scene = ResourceLoader.load("user://volume.tscn", "", ResourceLoader.CACHE_MODE_IGNORE).instantiate()
	link = Applier.new(scene, scene)
	var area: Area3D = link.objects[4].get_child(0)
	check(link.objects[4].name == "Renamed" and link.root.get_meta(GROUPS).size() == 2, "reload")
	check(not area.get_child(0).has_meta(MEMBERS) and area.get_child(1).get_meta(MEMBERS).size() == 2, "subset")
	# Run a separate saved instance so editor changes cannot affect the game.
	var game := scene.duplicate()
	var entered := []
	var runtime := game.get_node("Blendity Live Link/BlendityVolumes")
	runtime.group_entered.connect(func(key, _actor): entered.append(key))
	var body := CharacterBody3D.new()
	var actor_shape := CollisionShape3D.new()
	actor_shape.shape = SphereShape3D.new()
	body.add_child(actor_shape)
	game.add_child(body)
	root.add_child(game)
	for i in 8:
		await physics_frame
	check(entered.size() == 2 and "12" in entered and "13" in entered, "offline overlapping group entry")
	game.free()
	group.seq = "2"
	group.count = 2
	send(group)
	check(area.get_child(1).get_meta(MEMBERS).size() == 1, "pending retires one group")
	group.index = 1
	group.members = [{"id":"32","owner":"4","part":"0","source":"0","enabled":true,"shape":"box",
		"local":[1,0,0,0,0,1,0,0,0,0,1,0,2,0,0,1],"half":[1,1,1]}]
	send(group)
	check(link.objects[4].get_child_count() == 2, "analytic committed")
	check(link.objects[4].get_child(1).get_child(0).shape.points[0].x == -1, "reflected X")
	ac.seq = "2"
	ac.source = "72"
	send(ac)
	check(not link.root.has_meta(GROUPS) and link.objects[4].get_child_count() == 1, "regeneration")
	group.seq = "3"
	group.count = 1
	group.index = 0
	group.members = [member]
	send(group)
	check(not link.root.has_meta(GROUPS), "reject stale source")
	member.source = "72"
	group.seq = "4"
	send(group)
	check(link.root.has_meta(GROUPS), "rebind")
	var padded := Stream.new()
	group.seq = "5"
	padded.feed((JSON.stringify(group) + " ".repeat(1048576) + "\n").to_utf8_buffer())
	link.apply(padded.next_message()[0], PackedByteArray())
	check(link.root.get_meta(GROUPS)["13"].seq == "4", "padded line limit")
	padded.feed(('{"t":"vg1","group":"1","group":"13","seq":"5","op":"remove"}\n').to_utf8_buffer())
	link.apply(padded.next_message()[0], PackedByteArray())
	check(link.root.has_meta(GROUPS), "duplicate envelope cannot remove saved group")
	group.seq = "5"
	group.count = 2
	send(group)
	send({"t":"delete","id":4})
	send({"t":"object","id":4})
	ac.seq = "3"
	send(ac)
	group.index = 1
	member.id = "35"
	send(group)
	check(not link.root.has_meta(GROUPS), "pending group cannot attach to recreated owner")
	send({"t":"sync"})
	check(not link.root.has_meta(GROUPS) and link.root.has_node("Local"), "sync preserves local child")
	check(link.root.find_children("BlendityVolumes*", "", false).size() == 1, "single runtime")
	scene.free()
	print("VG editor failures ", failures)
	quit(failures)
