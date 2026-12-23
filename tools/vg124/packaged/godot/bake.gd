# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree

const Applier = preload("res://addons/blendity_livelink/link_applier.gd")
const Player = preload("res://player.gd")


func _initialize() -> void:
	var data: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(OS.get_environment("VG_INPUT")))
	var scene := Player.new()
	scene.name = "Lobby"
	scene.actor_id = data.actors[0].id
	scene.positions = data.actors[0].path
	scene.handlers = ["lobby.bound"]
	var link := Applier.new(scene, scene)
	link.apply({"t": "object", "id": 10, "name": "Rooms"}, PackedByteArray())
	for update in data.updates:
		link.apply(update, PackedByteArray())
		link.flush()
		var groups: Dictionary = link.root.get_meta("blendity_volume_groups", {})
		# JSON input numbers are floats. Normalize the receiver's integer chunk counters.
		var observed: Variant = JSON.parse_string(JSON.stringify(groups.get(update.group)))
		if groups.size() != 1 or observed != update:
			push_error("Lobby snapshot missing or changed after update " + update.seq)
			quit(1)
			return
		scene.observe(link.root.get_node("BlendityVolumes"))

	var packed := PackedScene.new()
	if packed.pack(scene) != OK or ResourceSaver.save(packed, "res://lobby.tscn") != OK:
		quit(1)
		return
	scene.report()
	scene.free()
	quit()
