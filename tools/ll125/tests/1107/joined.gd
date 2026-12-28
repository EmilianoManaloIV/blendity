# SPDX-License-Identifier: GPL-2.0-or-later
# Run as joined.gd then with -- offline in a scratch copy of bridges/godot.
extends SceneTree

const Client := preload("res://addons/blendity_livelink/link_client.gd")
const SAVE := "user://joined1107.scn"
var client := Client.new()
var failed := false


func _initialize() -> void:
	run.call_deferred()


func check(ok: bool, label: String) -> void:
	if not ok:
		push_error(label)
		failed = true


func pump(count: int) -> bool:
	for i in 200:
		client.poll()
		if client.connected() and client.messages >= count:
			return true
		await process_frame
	return false


func send(peer: StreamPeerTCP, j: Dictionary) -> void:
	check(peer.put_data((JSON.stringify(j) + "\n").to_utf8_buffer()) == OK, "write")


func inspect_scene(scene: Node) -> void:
	var link := scene.get_node("Blendity Live Link")
	var lights := link.get_node("Directional Light").find_children("*", "Light3D", false, false)
	check(lights.size() == 1 and lights[0].has_meta("blendity_lighting"), "one negotiated light")
	var cube := link.get_node("Cube") as MeshInstance3D
	var material := cube.get_surface_override_material(0) as StandardMaterial3D
	check(material != null and material.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA, "translated material")
	check(not link.has_node("Sphere"), "frame 65 deleted owner 5")
	check(not link.has_node("Partial"), "discard partial snapshot")


func run() -> void:
	if "offline" in OS.get_cmdline_user_args():
		var packed := load(SAVE) as PackedScene
		var saved := packed.instantiate()
		root.add_child(saved)
		inspect_scene(saved)
		saved.free()
		print("1107 offline failed=", failed)
		quit(int(failed))
		return
	var server := TCPServer.new()
	check(server.listen(0, "127.0.0.1") == OK, "listen")
	var scene := Node3D.new()
	scene.name = "Joined"
	root.add_child(scene)
	client.change_scene(scene)
	client.auto_connect = false
	check(client.connect_to(server.get_local_port()), "connect")
	if not await pump(0):
		quit(1)
		return
	var peer := server.take_connection()
	var data := PackedByteArray()
	for i in 100:
		peer.poll()
		if peer.get_available_bytes() > 0:
			data.append_array(peer.get_data(peer.get_available_bytes())[1])
		if data.find(10) >= 0:
			break
		await process_frame
	if data.find(10) < 0:
		push_error("Missing complete hello")
		quit(1)
		return
	var hello := data.get_string_from_utf8()
	check(hello.contains('"vg":1,') or hello.contains('"vg":1}'), "integer volume offer")
	check(hello.contains("lights=1") and hello.contains("materials=1") and hello.contains("probes=1") and hello.contains("ack=1"), "renderer offer")
	var token: String = JSON.parse_string(hello).ll125.get_slice("|", 1)
	var path := ProjectSettings.globalize_path("res://").path_join("../../tests/fixtures/livelink_stream.bin")
	check(peer.put_data(FileAccess.get_file_as_bytes(path)) == OK, "legacy fixture")
	check(await pump(70), "fixture completed")
	var binding := {"peer":token, "scene":"room", "session":"joined", "v":1}
	send(peer, binding.merged({"t":"ll125", "ready":true}))
	var sun := {"ordinal":0, "position":[1,2,3], "forward":[0,0,1], "up":[0,1,0],
		"kind":0, "unit":1, "assumed_unit":0, "intensity":1000, "color":[1,0.5,0.25],
		"kelvin":0, "range_m":17, "inner_deg":0, "outer_deg":40, "width_m":2, "height_m":1,
		"mode":0, "shadows":1, "shadow_strength":0.7, "shadow_radius_m":0, "shadow_angle_deg":0}
	var update := binding.merged({"t":"ll125_lights","feature":"lights","owner":"2","revision":"2",
		"body":{"type":"lights","lights":[sun]}})
	send(peer, update)
	update.revision = "1"
	update.body.lights = []
	send(peer, update)
	send(peer, binding.merged({"t":"ll125_materials","feature":"materials","version":1,"owner":"4","id":4,"surface":0,
		"key":2,"revision":"4294967296","slot":{"version":1,"alpha":2,"maps":{}}}))
	update.revision = "3"
	update.body = {"type":"probe","kind":1,"revision":"3","owner":"2","position":[0,0,0],
		"forward":[0,0,1],"up":[0,1,0],"size_m":[2,2,2]}
	send(peer, update)
	check(await pump(75), "probe received")
	var owner_node: Node = client.applier.objects[2]
	check(owner_node.find_children("*", "ReflectionProbe", false, false).size() == 1, "probe preview")
	var retire := update.duplicate(true)
	retire.revision = "4"
	retire.body = {"type":"probe","kind":1,"revision":"4","owner":"2","retire":true}
	send(peer, retire)
	send(peer, update)
	var base := binding.merged({"t":"ll125_edit_base","feature":"edits","version":1,
		"project":"room","origin":token,"id":"4","target":"v1/room/object/4/root",
		"field":"transform","base":"2","sequence":"1"})
	send(peer, base)
	check(await pump(78), "transform base")
	await exercise_edits(peer, binding, base)
	send(peer, {"t":"sync","objects":2})
	send(peer, {"t":"object","id":99,"name":"Partial"})
	check(await pump(81), "updates")
	check(owner_node.find_children("*", "ReflectionProbe", false, false).is_empty(), "retire and reject replay")
	var receipts := ""
	for i in 100:
		client.poll()
		peer.poll()
		if peer.get_available_bytes() > 0:
			receipts += peer.get_utf8_string(peer.get_available_bytes())
		if receipts.count("\n") >= 7:
			break
		await process_frame
	var lines := receipts.split("\n", false)
	check(lines.size() == 7, "six receipts and one proposal")
	if lines.size() == 7:
		var packet: Dictionary = JSON.parse_string(lines[6])
		check(packet.t == "ll125_proposal" and packet.peer == token and packet.sequence == "1", "proposal")
		check(packet.changes[0].target == "v1/room/object/4/root" and packet.changes[0].base == "2", "edit target")
	for i in mini(6, lines.size()):
		var ack: Dictionary = JSON.parse_string(lines[i])
		check(ack.t == "ll125_ack" and ack.peer == token and ack.session == "joined", "bound receipt")
		check(ack.status == ("rejected" if i in [1, 5] else "applied"), "receipt status")
		if i == 2:
			check(ack.revision == "4294967296" and ack.feature == "materials", "material receipt")
	inspect_scene(scene)
	var copy := PackedScene.new()
	check(copy.pack(scene) == OK and ResourceSaver.save(copy, SAVE) == OK, "save connected")
	client.change_scene(null)
	peer.disconnect_from_host()
	server.stop()
	scene.free()
	print("1107 joined failed=", failed)
	quit(int(failed))


class History:
	var stack := UndoRedo.new()

	func create_action(label, merge, _context):
		stack.create_action(label, merge)

	func add_do_method(target, method, epoch, snapshot, sequence):
		stack.add_do_method(Callable(target, method).bind(epoch, snapshot, sequence))

	func add_undo_method(target, method, epoch):
		stack.add_undo_method(Callable(target, method).bind(epoch))

	func commit_action():
		stack.commit_action()


func exercise_edits(peer: StreamPeerTCP, binding: Dictionary, base: Dictionary) -> void:
	var history := History.new()
	var cube: Node3D = client.applier.objects[4]
	check(not client.stage_transform(cube, history), "no echo")
	cube.position.x += 1
	check(client.receive(base, PackedByteArray()), "duplicate base")
	check(client.stage_transform(cube, history), "stage transform")
	history.stack.undo()
	check(not client.send_transform(), "undo cancels proposal")
	history.stack.redo()
	check(client.send_transform() and not client.send_transform(), "manual send once")
	send(peer, binding.merged({"t":"ll125_ack","feature":"edits","version":1,
		"project":"room","origin":binding.peer,"sequence":"1","status":"rejected"}))
	check(await pump(79) and client.edit_status().contains("rejected"), "review rejection")
	check(not client.stage_transform(cube, history), "consumed sequence cannot replay")
	history.stack.free()
