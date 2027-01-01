# SPDX-License-Identifier: GPL-2.0-or-later
# A7 scratch qualification. Observe actual renderer visibility commands, since
# MeshInstance3D.visible stays true when the server hides an instance.
extends "res://managed_geometry_test.gd"


class VisibilityDisplay extends "res://addons/blendity_livelink/project_display.gd":
	var commands := []

	func _set_visible(node: MeshInstance3D, value: bool) -> void:
		commands.append([node, value])
		super._set_visible(node, value)


func preview(client: Client, id: int, revision: String, source := SOURCE, mode := "follow") -> Dictionary:
	var message := revision_frame(client, id, revision, source, mode)
	message.revision126.op = "preview"
	return message


func refused(client: Client, display: VisibilityDisplay, message: Dictionary, label: String) -> void:
	var before: Dictionary = client.applier.root.get_meta(Sync.RECORDS, {}).duplicate(true)
	var count := display.commands.size()
	send(client, message, glb([0]))
	check(display.active.is_empty() and display.commands.size() == count, label + " leaves renderer alone")
	check(client.applier.root.get_meta(Sync.RECORDS, {}) == before, label + " leaves revisions alone")


func verify_previews(client: Client) -> void:
	var display := VisibilityDisplay.new()
	client.project.display = display
	var first := owned_node(client)
	var second: MeshInstance3D = client.applier.objects[OTHER]
	send(client, revision_frame(client, ID, "5"), glb([1]))
	var prepared := preview(client, ID, "6").merged({"history127":true, "prepare127":true})
	var records: Dictionary = client.applier.root.get_meta(Sync.RECORDS, {}).duplicate(true)
	check(client.project.apply(prepared, glb([0]), client.applier) and position_at(second, 0).x == 2
			and display.active.is_empty() and display.commands.is_empty()
			and client.applier.root.get_meta(Sync.RECORDS, {}) == records,
			"restore prepare changes neither live geometry nor the revision")
	refused(client, display, preview(client, OTHER, "3"), "stale follower")
	refused(client, display, preview(client, OTHER, "6", "mesh_18"), "premature re-election")
	refused(client, display, preview(client, ID, "6", "mesh_0"), "invalid source")
	refused(client, display, preview(client, ID, "6", SOURCE, "bad"), "invalid mode")
	refused(client, display, preview(client, ID, "6", SOURCE, "frozen"), "requested hold")
	var missing := preview(client, ID, "6")
	missing.erase("meshSource")
	missing.erase("instanceMode")
	refused(client, display, missing, "missing managed route")
	check(position_at(second, 0).x == 2 and second.is_visible_in_tree(), "follower still displays revision 5")
	send(client, preview(client, ID, "6"), glb([0]))
	var proxy = display.active.get(ID)
	check(is_instance_valid(proxy) and display.commands == [[first, false]], "same revision retry hides only owner")
	send(client, revision_frame(client, ID, "6", "mesh_0"), glb([0]))
	check(is_instance_valid(proxy) and display.active.get(ID) == proxy and display.commands.size() == 1,
		"bad final preserves admitted preview")
	send(client, revision_frame(client, ID, "6"), glb([0]))
	check(display.active.is_empty() and not is_instance_valid(proxy) and display.commands == [[first, false], [first, true]],
		"valid final restores owner visibility")
	check(second.is_visible_in_tree() and position_at(second, 0).x == 0, "follower displays the new source")
	send(client, revision_frame(client, ID, "7", SOURCE, "frozen"), glb([0]))
	refused(client, display, preview(client, ID, "8"), "frozen owner")
	send(client, revision_frame(client, ID, "8", SOURCE, "unlinked"), glb([0]))
	check(first.get_meta("blendity_instance127") == "unlinked", "held preview leaves revision available")
	refused(client, display, preview(client, ID, "9"), "terminal owner")


class RestoreClient extends "res://addons/blendity_livelink/link_client.gd":
	var replies: Array[Dictionary] = []

	func _catalog_send(message: Dictionary) -> bool:
		replies.append(message.duplicate(true))
		return true


func interrupted_restore(holder: Node3D, refuse := false) -> void:
	var client := RestoreClient.new()
	client.change_scene(holder)
	client.applier = Applier.new(holder, holder)
	if not check(room(client), "restore fixture paired"):
		return
	send(client, revision_frame(client, ID, "5"), glb([0]))
	var before: Dictionary = client.applier.root.get_meta(Sync.RECORDS, {}).duplicate(true)
	var prepare := preview(client, ID, "6").merged({"history127":true, "prepare127":true})
	var ack := client.binding.merged({"t":"ll125_ack", "feature":"history127", "v":1, "version":1,
		"owner":str(ID), "revision":"6", "status":"prepared"})
	var follower: MeshInstance3D = client.applier.objects[OTHER]
	var original := follower.mesh
	for attempt in 2:
		client.replies.clear()
		check(send(client, prepare, glb([1])) and client.replies == [ack], "lost prepare receipt permits retry")
		check(follower.mesh == original and position_at(follower, 0).x == 0 and client.project.display.active.is_empty()
			and client.applier.root.get_meta(Sync.RECORDS, {}) == before, "prepare leaves geometry and journal intact")
	client.replies.clear()
	send(client, prepare, PackedByteArray([1, 2, 3]))
	check(client.replies.is_empty() and client.applier.root.get_meta(Sync.RECORDS, {}) == before,
		"corrupt preparation produces no receipt")
	client.disconnect_link()
	check(position_at(follower, 0).x == 0 and client.applier.root.get_meta(Sync.RECORDS, {}) == before,
		"disconnect before final leaves the old revision")
	if not check(room(client), "reconnect after lost prepare"):
		return
	send(client, prepare, glb([1]))
	check(client.replies.is_empty(), "previous peer cannot prepare after reconnect")
	prepare.peer = client.peer_id
	ack.peer = client.peer_id
	check(send(client, prepare, glb([1])) and client.replies == [ack], "new peer prepares the unconsumed revision")
	var final := revision_frame(client, ID, "6").merged({"history127":true})
	client.replies.clear()
	ack.status = "applied"
	follower = client.applier.objects[OTHER]
	check(send(client, final, glb([1])) and client.replies == [ack] and position_at(follower, 0).x == 2,
		"only final updates followers and emits applied")
	client.replies.clear()
	send(client, prepare, glb([0]))
	send(client, final, glb([0]))
	if not refuse:
		client.disconnect_link()
		check(client.replies.is_empty() and position_at(follower, 0).x == 2,
			"stale replay and lost final receipt cannot roll back applied mesh")
		return
	check(client.replies.is_empty() and position_at(follower, 0).x == 2,
		"stale replay cannot roll back applied mesh")
	var probe := preview(client, ID, "7").merged({"history127":true, "guard127":true, "prepare127":true})
	ack.revision = "7"
	ack.status = "prepared"
	ack.phase = "prepare"
	check(send(client, probe, glb([0])) and client.replies == [ack], "guarded prepare")
	var refused_mesh := revision_frame(client, ID, "7").merged({"history127":true, "guard127":true})
	var owner = client.applier.objects[ID]
	client.applier.objects.erase(ID)
	ack.status = "rejected"
	ack.phase = "final"
	client.replies.clear()
	check(send(client, refused_mesh, glb([0])) and client.replies == [ack], "missing owner refuses final")
	client.applier.objects[ID] = owner
	client.replies.clear()
	check(send(client, refused_mesh, glb([0])) and client.replies == [ack], "replayed final stays refused")
	client.disconnect_link()
	check(position_at(follower, 0).x == 2, "refusal and disconnect preserve the applied mesh")


func run() -> void:
	var prior = ProjectSettings.get_setting(Sync.PAIR, null)
	var restore_room := Node3D.new()
	root.add_child(restore_room)
	interrupted_restore(restore_room)
	restore_room.free()
	var refusal_room := Node3D.new()
	root.add_child(refusal_room)
	interrupted_restore(refusal_room, true)
	refusal_room.free()
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	if check(room(client), "paired preview fixture"):
		verify_previews(client)
	holder.free()
	ProjectSettings.set_setting(Sync.PAIR, prior)
	print("1501 preview ", checks, " checks, ", failures, " failures")
	quit(int(failures != 0 or checks < 60))
