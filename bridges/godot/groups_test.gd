# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree

const References := preload("res://addons/blendity_livelink/native_references.gd")


func _initialize() -> void:
	call_deferred("run")


func run() -> void:
	if not FileAccess.file_exists("res://qualification.scratch"):
		quit(1)
		return
	if FileAccess.file_exists("res://room.tscn"):
		check_groups()
		return
	var chair := Node3D.new()
	chair.name = "Chair"
	for i in 2:
		var part := MeshInstance3D.new()
		part.mesh = BoxMesh.new()
		part.position.x = i
		chair.add_child(part, true)
		part.owner = chair
	var packed := PackedScene.new()
	assert(packed.pack(chair) == OK)
	assert(ResourceSaver.save(packed, "res://chair.tscn") == OK)
	assert(ResourceSaver.set_uid("res://chair.tscn", ResourceUID.create_id()) == OK)
	chair.free()
	var room := Node3D.new()
	room.name = "Room"
	for i in 2:
		var placed := (load("res://chair.tscn") as PackedScene).instantiate() as Node3D
		placed.name = "Chair%d" % i
		placed.position.x = i * 4
		room.add_child(placed)
		placed.owner = room
	var saved := PackedScene.new()
	assert(saved.pack(room) == OK)
	assert(ResourceSaver.save(saved, "res://room.tscn") == OK)
	assert(ResourceSaver.set_uid("res://room.tscn", ResourceUID.create_id()) == OK)
	room.free()
	quit()


func check_groups() -> void:
	var scene := (load("res://room.tscn") as PackedScene).instantiate()
	root.add_child(scene)
	var rows := References.collect(scene)
	var names := {}
	for row in rows:
		assert(row.groupCount == 2)
		names[row.group] = row.name
	var valid := rows.size() == 4 and names.size() == 2 and names.values().has("Chair0") and names.values().has("Chair1")
	print("Grouped reference rows ", rows.size(), " roots ", names)
	quit(0 if valid else 1)
