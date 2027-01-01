# SPDX-License-Identifier: GPL-2.0-or-later
# Copy alongside managed_geometry_test.gd in a disposable Godot project.
extends "res://managed_geometry_test.gd"


func run() -> void:
	var prior = ProjectSettings.get_setting(Sync.PAIR, null)
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	if check(room(client), "initial pair"):
		var active := owned_node(client).mesh
		var other: MeshInstance3D = client.applier.objects[OTHER]
		send(client, geometry_frame(OTHER, "unlinked"), glb([0]))
		var copy := other.mesh
		send(client, geometry_frame(ID), glb([1]))
		check(position_at(owned_node(client), 0).x == 2 and copy != active, "source edited after unlink")
		client = attach(holder)
		# A reconnect can carry an obsolete follow frame for a terminally unlinked placement.
		var accepted := connect_pair(client, "protect") and send(client, {"t":"sync", "scene":"Walls", "objects":2})
		materials(client)
		for id in [ID, OTHER]:
			var obj := OBJECT.duplicate()
			obj.id = id
			obj.name = "Wall%d" % id
			accepted = accepted and send(client, obj) and send(client, geometry_frame(id), glb([1 if id == ID else 0]))
		accepted = accepted and send(client, {"t":"sync_end"})
		check(owned_node(client).mesh == active and position_at(owned_node(client), 0).x == 2,
			"stale unlinked bytes never roll back the source, even on rejected sync")
		var detached: MeshInstance3D = client.applier.objects[OTHER]
		check(detached.mesh == copy and position_at(detached, 0).x == 0, "terminal copy survived staged replay")
		print("Staged replay accepted ", accepted)
	holder.free()
	ProjectSettings.set_setting(Sync.PAIR, prior)
	print("1501 terminal replay ", checks, " checks, ", failures, " failures")
	quit(int(failures != 0))
