# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch project only. godot --headless --path <copy> --script res://material_slot1296_test.gd
extends "res://scene126_test.gd"

const STEM := "Office Ceiling"
const SESSION := "slot1296"


func update_slot(client: Client, slot: int, revision: int, error := "") -> void:
	var packet := {"t":"ll125_materials", "feature":"materials", "v":1,
		"scene":SCENE, "peer":client.peer_id, "session":SESSION, "id":ID, "owner":str(ID),
		"surface":slot, "key":32, "revision":str(revision),
		"slot":{"version":1, "base_color":[1, 0, 0]}}
	var handler = client._handlers.materials
	handler.last_error = "not dispatched"
	check(send(client, packet) and handler.last_error == error,
		"slot %d revision %d expected '%s', got '%s'" % [slot, revision, error, handler.last_error])


func verify_ceiling(wall: MeshInstance3D, index: int, legacy: Material) -> void:
	var active := wall.get_active_material(index) as StandardMaterial3D
	check(active != null and active != legacy and active.resource_name == STEM
		and active.albedo_color.is_equal_approx(Color.RED),
		"descriptor replaces legacy resource and keeps the .mat stem at surface %d" % index)


func exercise_slots(client: Client) -> void:
	client._hello()
	if not check(client._handlers.has("materials") and send(client, {"t":"ll125", "v":1,
			"peer":client.peer_id, "scene":SCENE, "session":SESSION, "ready":true})
			and not client.binding.is_empty(), "negotiate unpaired materials"):
		return
	if not check(begin(client) and send(client, {"t":"material", "key":31, "name":"Wall paint"})
			and send(client, {"t":"material", "key":32, "name":STEM})
			and mesh(client, [1], "sparse") and send(client, {"t":"sync_end"}),
			"publish mesh with unused slot zero"):
		return
	var wall := owned_node(client)
	var legacy: Material = client.applier.materials[32]
	if not check(wall != null and wall.get_active_material(0) == legacy, "legacy ceiling at surface zero"):
		return
	# Deliberately supply the visible key for the absent slot. Index fallback would overwrite it.
	update_slot(client, 0, 10, "Missing surface for owner 17 slot 0")
	check(wall.get_active_material(0) == legacy, "missing slot leaves ceiling unchanged")
	update_slot(client, 1, 11)
	verify_ceiling(wall, 0, legacy)

	check(mesh(client, [0, 1], "full"), "move slot one to surface one")
	var local := StandardMaterial3D.new()
	local.resource_name = LOCAL
	wall.set_surface_override_material(0, local)
	var before := wall.get_active_material(1)
	update_slot(client, 1, 10, "Stale material revision")
	update_slot(client, 1, 11, "Stale material revision")
	check(wall.get_active_material(1) == before, "older and duplicate revisions leave new surface intact")
	update_slot(client, 1, 12)
	verify_ceiling(wall, 1, legacy)
	check(mesh(client, [1, 0], "reverse"), "reverse both primitives")
	update_slot(client, 1, 13)
	verify_ceiling(wall, 0, legacy)
	check(wall.get_active_material(1) == local, "artist override follows slot zero")

	before = wall.get_active_material(0)
	wall.set_meta(Applier.SURFACE_SLOTS, PackedInt32Array([1, 1]))
	update_slot(client, 1, 14, "Ambiguous slot 1 for owner 17")
	check(wall.get_active_material(0) == before and wall.get_active_material(1) == local,
		"ambiguous mapping leaves both materials unchanged")
	wall.set_meta(Applier.SURFACE_SLOTS, PackedInt32Array([1, 0]))
	wall.set_surface_override_material(0, local)
	update_slot(client, 1, 14, "Preserved local material override")
	check(wall.get_active_material(0) == local, "artist override wins on the target slot")


func run() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	exercise_slots(attach(holder))
	holder.free()
	print("1296 ", checks, " checks, ", failures, " failures")
	quit(int(failures > 0))
