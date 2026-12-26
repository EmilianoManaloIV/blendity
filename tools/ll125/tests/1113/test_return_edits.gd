# SPDX-License-Identifier: GPL-2.0-or-later
# Copy beside project.godot with addons/blendity_livelink in an isolated project.
# godot --headless --path <copy> --script res://test_return_edits.gd
extends SceneTree

const Adapter = preload("res://addons/blendity_livelink/return_edits.gd")
const KEY := "v1/house/room/i1/"

class Wall extends Node3D:
	var local_note := "keep"

# Exercise real UndoRedo through the editor manager calling convention.
class History extends RefCounted:
	var stack := UndoRedo.new()

	func create_action(label, merge, _context):
		stack.create_action(label, merge)

	func add_do_method(target, method, epoch, snapshot, sequence):
		stack.add_do_method(Callable(target, method).bind(epoch, snapshot, sequence))

	func add_undo_method(target, method, epoch):
		stack.add_undo_method(Callable(target, method).bind(epoch))

	func commit_action():
		stack.commit_action()


var records := {}
var failed := false


func lookup(node: Node) -> Dictionary:
	return records.get(node.get_instance_id(), {})


func check(ok: bool, label: String) -> void:
	if not ok:
		push_error(label)
		failed = true


func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var adapter := Adapter.new()
	var history := History.new()
	var scene := Node3D.new()
	root.add_child(scene)
	var room := Node3D.new()
	scene.add_child(room)
	room.owner = scene
	var wall := Wall.new()
	wall.name = "Wall"
	scene.add_child(wall)
	wall.owner = scene
	var bases := {"transform": "7", "hierarchy": "7", "material": "7"}
	records[wall.get_instance_id()] = {
		"target": KEY + "wall", "bases": bases, "material": "paint", "editable": true
	}
	records[room.get_instance_id()] = {"target": KEY + "room2", "editable": true}
	check(not adapter.stage(wall, "material", "9", history), "disabled")
	adapter.configure(scene, "house", "godot1", lookup, true)
	wall.name = "Door"
	wall.reparent(room)
	wall.owner = scene
	room.scene_file_path = "res://inherited.tscn"
	check(not adapter.stage(wall, "material", "9", history), "instanced ancestor")
	room.scene_file_path = ""
	check(adapter.stage(wall, "material", "9", history), "before owner drift")
	wall.owner = room
	check(adapter.take().is_empty(), "owner drift")
	wall.owner = scene
	check(adapter.stage(wall, "hierarchy", "9", history), "stage hierarchy")
	history.stack.undo()
	check(adapter.take().is_empty(), "undo")
	history.stack.redo()
	var proposal := adapter.take()
	if proposal.is_empty():
		check(false, "redo")
	else:
		var row: Dictionary = proposal.changes[0]
		check(row.target == KEY + "wall" and row.base == "7", "stable ID")
		var expected := {"name": "Door", "parent": KEY + "room2"}
		check(JSON.parse_string(row.value) == expected, "new hierarchy")
	history.stack.undo()
	history.stack.redo()
	check(adapter.take().is_empty(), "no replay")
	check(adapter.stage(wall, "material", "10", history), "stage material")
	bases.material = "8"
	check(adapter.take().is_empty(), "material conflict")
	wall.position.x = 1
	check(not adapter.stage(wall, "transform", "10", history), "unconfirmed parent")
	records[wall.get_instance_id()].parent = KEY + "room2"
	check(adapter.stage(wall, "transform", "10", history), "before parent relink")
	records[room.get_instance_id()].target = KEY + "room3"
	check(adapter.take().is_empty(), "parent relink")
	records[room.get_instance_id()].target = KEY + "room2"
	check(adapter.stage(wall, "transform", "10", history), "stage transform")
	bases.material = "9"
	proposal = adapter.take()
	check(not proposal.is_empty(), "unrelated revision")
	if not proposal.is_empty():
		var trs: Variant = JSON.parse_string(proposal.changes[0].value)
		check(trs == [1.0,0.0,0.0,0.0,0.0,0.0,1.0,1.0,1.0,1.0], "local TRS")
	check(adapter.stage(wall, "material", "11", history), "stage before disconnect")
	adapter.ll125_reset()
	history.stack.undo()
	history.stack.redo()
	check(adapter.take().is_empty(), "disconnected redo")
	adapter.configure(scene, "house", "godot1", lookup, true)
	check(adapter.stage(wall, "material", "11", history), "stage before rebuild")
	check(wall.local_note == "keep" and wall.owner == scene, "script and owner preserved")
	var replacement := Wall.new()
	records[replacement.get_instance_id()] = lookup(wall)
	wall.free()
	replacement.name = "Door"
	room.add_child(replacement)
	replacement.owner = scene
	check(adapter.take().is_empty(), "replacement")
	history.stack.clear_history()
	history.stack.free()
	adapter.ll125_reset()
	scene.free()
	if not failed:
		print("1113 PASS")
	quit(1 if failed else 0)
