# SPDX-License-Identifier: GPL-2.0-or-later
# Generate bulk_fixture.py packets in the same scratch copy before running.
extends SceneTree

const Client := preload("res://addons/blendity_livelink/link_client.gd")
var client := Client.new()
var server := TCPServer.new()
var sender: StreamPeerTCP
var failures := 0
var scene := Node3D.new()


class History:
	var stack := UndoRedo.new()

	func create_action(label, merge, _context):
		stack.create_action(label, merge)

	func add_do_method(target, method, rows, forward):
		stack.add_do_method(Callable(target, method).bind(rows, forward))

	func add_undo_method(target, method, rows, forward):
		stack.add_undo_method(Callable(target, method).bind(rows, forward))

	func commit_action(execute):
		stack.commit_action(execute)


func check(ok: bool, label: String):
	if not ok:
		failures += 1
		push_error(label)


func _initialize():
	run.call_deferred()


func send_packet(label: String, expected: String) -> void:
	var bytes := FileAccess.get_file_as_bytes("res://" + label + ".bin")
	check(sender.put_data(bytes) == OK, "send " + label)
	var answer := ""
	for i in 500:
		client.poll()
		sender.poll()
		if sender.get_available_bytes():
			answer += sender.get_utf8_string(sender.get_available_bytes())
		if answer.ends_with("\n"):
			break
		await process_frame
	print(label, " ", answer.strip_edges())
	var ack = JSON.parse_string(answer)
	check(ack is Dictionary and ack.get("status") == expected and ack.get("session") == "s1", label)


func framing_tests():
	var packet := FileAccess.get_file_as_bytes("res://preview.bin")
	var stream := Client.Stream.new()
	stream.feed(packet)
	var first = stream.next_message()
	var second = stream.next_message()
	var rx := Client.Bulk.new()
	check(rx.chunk(second[0], second[1]).get("applied") == false, "gap rejected")
	rx.reset()
	check(rx.chunk(first[0], first[1]).is_empty() and rx.reserved > 0, "first prefix")
	check(rx.chunk(first[0], first[1]).get("applied") == false and rx.reserved == 0, "overlap rejected")
	rx.reset()
	first[0].raw = 65537
	check(rx.chunk(first[0], first[1]).get("applied") == false, "oversized raw")
	check(Client.Bulk._unpack("rle", 10, PackedByteArray([0,1])).is_empty(), "zero run")
	stream = Client.Stream.new()
	stream.feed('{"t":"ll125_chunk","rev":"5","rev":"7","bin":1}\n'.to_utf8_buffer())
	check(stream.next_message() == null and not stream.error.is_empty(), "duplicate chunk keys")


func run():
	framing_tests()
	var history := History.new()
	root.add_child(scene)
	client.change_scene(scene)
	client.auto_connect = false
	client.undo_manager = history
	check(server.listen(0, "127.0.0.1") == OK, "listen")
	check(client.connect_to(server.get_local_port()), "connect")
	for i in 100:
		client.poll()
		if client.connected() and server.is_connection_available():
			break
		await process_frame
	sender = server.take_connection()
	var hello := ""
	for i in 100:
		sender.poll()
		if sender.get_available_bytes():
			hello += sender.get_utf8_string(sender.get_available_bytes())
		if hello.ends_with("\n"):
			break
		await process_frame
	check(hello.contains("transport=1") and hello.contains("assets=1") and hello.contains("atlas=1"), "bulk offer")
	# Pin only the generated token for reproducible precomputed CRC fixtures.
	client.peer_id = "godot1"
	var mesh := FileAccess.get_file_as_bytes("res://cube.glb")
	client.receive({"t":"sync","objects":2}, PackedByteArray())
	for id in [4, 7]:
		client.receive({"t":"object","name":"Owner%d" % id,"id":id,"kind":"mesh","static":true,
			"position":[0,0.5,0],"materials":[1]}, PackedByteArray())
		client.receive({"t":"mesh","id":id}, mesh)
	client.receive({"t":"sync_end"}, PackedByteArray())
	client.receive({"t":"ll125","peer":"godot1","scene":"room","session":"s1","ready":true,"v":1}, PackedByteArray())
	var a: MeshInstance3D = client.applier.objects[4]
	var b: MeshInstance3D = client.applier.objects[7]
	var original := a.mesh
	await send_packet("invalid_key","rejected")
	check(a.mesh == original and client.bulk.assets.entries.is_empty(), "atomic asset failure")
	await send_packet("asset","applied")
	await send_packet("reuse","applied")
	var material := a.get_surface_override_material(0) as StandardMaterial3D
	check(material != null and material.albedo_texture != null and material == b.get_surface_override_material(0), "material reuse")
	check(a.mesh == b.mesh, "shared geometry")
	await send_packet("retire_bad","rejected")
	check(client.bulk.assets.entries.size() == 3, "keep referenced native objects")
	await send_packet("remove","applied")
	check(a.get_surface_override_material(0) == material and b.get_surface_override_material(0) == null, "last user")
	await send_packet("release","applied")
	check(client.bulk.assets.entries.is_empty() and client.bulk.assets.instances.is_empty(), "retire")
	await send_packet("crc","rejected")
	await send_packet("place","rejected")
	await send_packet("wrong","rejected")
	check(a.mesh == original and not a.material_override, "no partial chart")
	await send_packet("preview","applied")
	var preview := a.mesh
	check(preview != original and preview.surface_get_arrays(0)[Mesh.ARRAY_TEX_UV2].size() == 36, "split UV2")
	var first := a.material_override
	check(first != null and b.material_override != null and b.material_override != first and
		first.get_shader_parameter("linear_page") == b.material_override.get_shader_parameter("linear_page") and
		first.get_shader_parameter("atlas_st") != b.material_override.get_shader_parameter("atlas_st"), "one upload per shared page")
	var copy := PackedScene.new()
	check(copy.pack(scene) == OK, "save preview")
	check(ResourceSaver.save(copy,"user://bulk.scn") == OK, "persist preview")
	var saved: PackedScene = ResourceLoader.load("user://bulk.scn", "", ResourceLoader.CACHE_MODE_IGNORE)
	var reopened := saved.instantiate()
	var old := Client.Applier.new(reopened, reopened)
	var saved_node: MeshInstance3D = old.objects[4]
	check(saved_node.material_override.get_shader_parameter("linear_page").get_width() == 96, "offline texture")
	var replacement := Node3D.new()
	var next := Client.Applier.new(replacement, replacement)
	next.apply({"t":"object","id":4,"kind":"mesh"}, PackedByteArray())
	old.transfer_local(next, true)
	check(next.objects[4].material_override == null, "do not migrate preview as override")
	reopened.free()
	replacement.free()
	await send_packet("changed","rejected")
	check(a.material_override == first, "cache identity")
	client.receive({"t":"light","id":99}, PackedByteArray())
	check(a.mesh == original and not a.material_override, "stale preview detached")
	await send_packet("refresh","applied")
	var stale := Client.Stream.new()
	stale.feed(FileAccess.get_file_as_bytes("res://preview.bin"))
	var chunk = stale.next_message()
	check(client.receive(chunk[0], chunk[1]) and client.bulk.reserved == 0, "retired revision")
	chunk[0].rev = "100"
	chunk[0].session = "other"
	check(client.receive(chunk[0], chunk[1]) and client.bulk.reserved == 0, "wrong session")
	check(a.mesh != original and a.material_override != null and a.material_override != first, "page only")
	preview = a.mesh
	await send_packet("clear","applied")
	check(a.mesh == original and not a.material_override, "restore")
	var local := StandardMaterial3D.new()
	a.material_override = local
	await send_packet("protected","rejected")
	check(a.material_override == local, "local override")
	a.material_override = null
	var gi := LightmapGI.new()
	gi.light_data = LightmapGIData.new()
	scene.add_child(gi)
	await send_packet("native","rejected")
	check(gi.light_data != null and a.mesh == original, "native lightmap protected")
	gi.free()
	var packet := FileAccess.get_file_as_bytes("res://cancel.bin")
	var end := packet.find(10)
	var header: Dictionary = JSON.parse_string(packet.slice(0, end).get_string_from_utf8())
	sender.put_data(packet.slice(0, end + 1 + int(header.bin)))
	for i in 100:
		client.poll()
		if client.bulk.reserved > 0:
			break
		await process_frame
	check(client.bulk.reserved > 0 and a.mesh == original, "partial")
	client.hold()
	check(client.bulk.reserved == 0 and a.mesh == original, "cancel")
	history.stack.undo()
	check(a.mesh == preview and a.material_override != null, "undo clear")
	history.stack.redo()
	check(a.mesh == original and not a.material_override, "redo clear")
	history.stack.free()
	server.stop()
	scene.free()
	print("bulk failures ", failures)
	quit(int(failures != 0))
