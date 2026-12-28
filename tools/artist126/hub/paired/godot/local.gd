# SPDX-License-Identifier: GPL-2.0-or-later
extends "res://project_catalog_test.gd"


func protected_choice(unlink: bool) -> void:
	set_scope("unlink" if unlink else "restore")
	var holder := Node3D.new()
	root.add_child(holder)
	holder = catalog_reopen(holder, scope.branch)
	if holder == null:
		return
	var client := fixture_client(holder, "protect", "before")
	if not snapshot(client):
		holder.free()
		return
	send(client, inventory(client, "before", "100", [str(ID)]))
	owned_node(client).free()
	check(client._pause_missing() and client.held and client.missing_owners == [str(ID)]
		and client.sent.size() == 1 and client.sent[0].action == "ready", "protected removal pauses")
	check(Sync.resolve_local(client.applier, client.missing_owners, unlink), "apply protected decision")
	holder = catalog_reopen(holder)
	if holder == null:
		return
	client = fixture_client(holder, "protect", "after")
	check(send(client, {"t":"sync", "scene":"Catalog fixture", "objects":1})
		and send(client, OBJECT) and send(client, {"t":"sync_end"})
		and client.applier.objects.has(ID) != unlink and Sync.missing_local(client.applier).is_empty()
		and client.sent.is_empty(), "protected Unlink replay" if unlink else "protected Restore replay")
	holder.free()


func run() -> void:
	var token := OS.get_environment("PAIR_LOCAL")
	if token.length() != 32 or not token.is_valid_hex_number() or OS.has_environment("PAIR_CONNECT") \
			or ProjectSettings.get_setting("application/config/name") != "Local" + token:
		quit(2)
		return
	project_token = "local_" + token
	destination = "godot_" + project_token
	protected_choice(false)
	protected_choice(true)
	# Native interruption, reference protection, UndoRedo and captured reverse/cancel.
	super.run()
