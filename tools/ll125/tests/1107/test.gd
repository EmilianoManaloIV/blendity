# SPDX-License-Identifier: GPL-2.0-or-later
# Run as --headless --path <isolated Godot project> --script <absolute path to this file>.
extends SceneTree

const Client := preload("res://addons/blendity_livelink/link_client.gd")
const Stream := preload("res://addons/blendity_livelink/link_stream.gd")
var client := Client.new()
var failures := 0


class Listener:
	var calls := 0

	func ll125_receive(_a, _j, _b):
		calls += 1


func check(ok: bool, label: String) -> void:
	if not ok:
		push_error(label)
		failures += 1


func send(j: Dictionary) -> void:
	check(client.receive(j, PackedByteArray()), str(j))


func _initialize() -> void:
	var stream := Stream.new()
	stream.feed('{"t":"mesh","bin":3}\na'.to_utf8_buffer())
	check(stream.next_message() == null, "premature binary")
	stream.feed('bc{"t":"sync_end"}\n'.to_utf8_buffer())
	check(stream.next_message()[1].get_string_from_utf8() == "abc", "split payload")
	check(stream.next_message()[0].t == "sync_end", "tail")
	for length in ["-1", "0.5", "67108865", "null"]:
		stream = Stream.new()
		stream.feed(('{"t":"mesh","bin":%s}\n' % length).to_utf8_buffer())
		check(stream.next_message() == null and not stream.error.is_empty(), length)

	var scene := Node3D.new()
	scene.name = "Test"
	client.scene_parent = scene
	client.scene_owner = scene
	client.applier = Client.Applier.new(scene, scene)
	var line := client._hello()
	var hello: Dictionary = JSON.parse_string(line.get_string_from_utf8())
	check(line.size() <= 512 and hello.has_all(["caps", "vg", "ac", "ll125"]), "legacy hello")
	send({"t":"sync","objects":1})
	send({"t":"object","id":1,"name":"Old"})
	send({"t":"sync_end"})
	var local := Node.new()
	local.name = "BlendityVolumes"
	client.applier.root.add_child(local)
	local.owner = scene
	var lamp := OmniLight3D.new()
	lamp.set_meta("blendity_part", true)
	lamp.set_meta("blendity_override", true)
	client.applier.objects[1].add_child(lamp)
	var listener := Listener.new()
	client._handlers["lights"] = listener
	send({"t":"ll125","peer":client.peer_id,"scene":"room","session":"s1","ready":true,"v":1})
	var packet := {"t":"ll125_lights","peer":client.peer_id,"scene":"room","session":"s1","feature":"lights","v":1}
	send(packet)
	packet.session = "stale"
	send(packet)
	check(listener.calls == 1, "late announcement and stale rejection")
	send({"t":"sync","objects":2})
	send({"t":"object","id":2,"name":"Partial"})
	var packed := PackedScene.new()
	check(packed.pack(scene) == OK, "save during sync")
	check(not client.receive({"t":"sync_end"}, PackedByteArray()), "short snapshot")
	client.disconnect_link()
	var offline := packed.instantiate()
	check(offline.has_node("Blendity Live Link/Old") and not offline.has_node("Blendity Live Link/Partial"), "offline")
	offline.free()
	check(client.binding.is_empty() and client._stage == null, "cancel")
	send({"t":"sync","objects":1})
	send({"t":"object","id":3,"name":"New"})
	send({"t":"sync_end"})
	check(client.applier.root.has_node("BlendityVolumes"), "local name collision")
	check(client.applier.root.find_children("*", "Light3D", true, false).is_empty(), "retired override")
	check(packed.pack(scene) == OK, "save replacement")
	offline = packed.instantiate()
	check(offline.has_node("Blendity Live Link/New") and not offline.has_node("Blendity Live Link/Old"), "retire stale")
	offline.free()
	var custom := Node3D.new()
	client.applier.objects[3].add_child(custom)
	custom.owner = scene
	send({"t":"delete","id":3})
	check(is_instance_valid(custom) and custom.get_parent() == client.applier.root and custom.owner == scene, "delete keeps local")
	var legacy := StandardMaterial3D.new()
	legacy.set_meta("blendity_toon", "")
	check(Client.Applier._managed_material(legacy), "legacy material")
	send({"t":"sync","objects":1,"scene":"A"})
	send({"t":"object","id":4,"kind":"mesh"})
	send({"t":"sync_end"})
	client.applier.objects[4].material_override = StandardMaterial3D.new()
	client.disconnect_link()
	send({"t":"sync","objects":1,"scene":"B"})
	send({"t":"object","id":4,"kind":"mesh"})
	send({"t":"sync_end"})
	check(client.applier.objects[4].material_override == null, "owner ID reused across scenes")
	scene.free()
	print("1107 failures ", failures)
	quit(int(failures != 0))
