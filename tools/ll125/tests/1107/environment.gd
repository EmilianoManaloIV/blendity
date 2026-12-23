# SPDX-License-Identifier: GPL-2.0-or-later
# Copy beside joined.gd. Pass the driver's wire directory after --.
extends "res://joined.gd"

var completed := 0


func locate(data: PackedByteArray, prefix: String) -> int:
	var marker := prefix.to_utf8_buffer()
	var pos := data.find(123)
	while pos >= 0:
		if data.slice(pos, pos + marker.size()) == marker:
			return pos
		pos = data.find(123, pos + 1)
	return -1


func read_line(peer: StreamPeerTCP) -> Dictionary:
	var data := PackedByteArray()
	for i in 300:
		client.poll()
		peer.poll()
		if peer.get_available_bytes() > 0:
			data.append_array(peer.get_data(peer.get_available_bytes())[1])
		if data.find(10) >= 0:
			return JSON.parse_string(data.get_string_from_utf8())
		await process_frame
	check(false, "missing line")
	return {}


func inspect_gradient(env: Environment, body: Dictionary) -> void:
	check(env.background_mode == Environment.BG_SKY and env.ambient_light_source == Environment.AMBIENT_SOURCE_SKY, "sky source")
	check(is_equal_approx(env.background_energy_multiplier, body.strength), "strength")
	var m := env.sky.sky_material as ProceduralSkyMaterial
	check(m != null, "gradient material")
	if m:
		check(m.sky_top_color.is_equal_approx(linear_color(body.sky)), "top")
		check(m.sky_horizon_color.is_equal_approx(linear_color(body.equator)), "horizon")
		check(m.ground_horizon_color.is_equal_approx(m.sky_horizon_color), "equator")
		check(m.ground_bottom_color.is_equal_approx(linear_color(body.ground)), "bottom")


func linear_color(rgb: Array) -> Color:
	return Color(rgb[0], rgb[1], rgb[2]).linear_to_srgb()


func replay(path: String) -> void:
	var data := FileAccess.get_file_as_bytes(path)
	var start := locate(data, '{"t":"ll125"')
	var at := locate(data, '{"t":"ll125_lights"')
	if start < 0 or at <= start:
		check(false, "missing frames " + path)
		return
	var end := data.find(10, start)
	var ready := data.slice(start, end).get_string_from_utf8()
	var frame := data.slice(at, data.find(10, at)).get_string_from_utf8()
	var message: Dictionary = JSON.parse_string(frame)
	check(message.owner == "0" and message.body.type == "environment", "capture")
	client = Client.new()
	var server := TCPServer.new()
	check(server.listen(0, "127.0.0.1") == OK, "listen")
	var scene := Node3D.new()
	root.add_child(scene)
	client.change_scene(scene)
	client.auto_connect = false
	check(client.connect_to(server.get_local_port()) and await pump(0), "connect")
	var peer := server.take_connection()
	var hello := await read_line(peer)
	var token: String = hello.ll125.get_slice("|", 1)
	# Preserve every byte through the first environment except the new socket's peer ID.
	var prefix := data.slice(0, start)
	prefix.append_array(ready.replace(message.peer, token).to_utf8_buffer())
	prefix.append_array(data.slice(end, at))
	for offset in range(0, prefix.size(), 16384):
		check(peer.put_data(prefix.slice(offset, offset + 16384)) == OK, "write prefix")
		client.poll()
	for i in 300:
		client.poll()
		if not client.binding.is_empty():
			break
		await process_frame
	var world := client.applier.root.get_node("Blendity World") as WorldEnvironment
	var old := world.environment
	check(peer.put_data((frame.replace(message.peer, token) + "\n").to_utf8_buffer()) == OK, "captured environment")
	var ack := await read_line(peer)
	check(ack.get("status") == "applied" and ack.peer == token and ack.session == message.session
		and ack.owner == "0" and ack.revision == message.revision and ack.feature == "lights", "captured receipt")
	check(world.environment != old and world.environment.sky != old.sky, "fresh resources")
	inspect_gradient(world.environment, message.body)
	print(path.get_base_dir().get_file(), " ", ack.get("status"), " gradient failed=", failed)
	message.peer = token
	await variants(peer, world, message)
	client.change_scene(null)
	peer.disconnect_from_host()
	server.stop()
	scene.free()


func variants(peer: StreamPeerTCP, world: WorldEnvironment, message: Dictionary) -> void:
	var prior := world.environment
	prior.fog_enabled = true
	prior.tonemap_exposure = 1.75
	var original: Dictionary = message.body.duplicate(true)
	for change in [{}, {"sky":[0,1]}, {"ground":[0,-1,1]}, {"equator":[0,true,0]},
			{"strength":-1}, {"hdri_asset":"3"}, {"reflection_intensity":2}, {"rotation_deg":45},
			{"mode":1}, {"mode":3}, {"mode":2,"hdri_asset":"12"}, {"override":true}, {"unowned":true}]:
		world.set_meta("blendity_override", change.has("override"))
		world.set_meta("blendity_world", not change.has("unowned"))
		message.body = original.merged(change, true)
		send(peer, message)
		var ack := await read_line(peer)
		check(ack.get("status") == "rejected" and world.environment == prior, "reject " + str(change))
		message.revision = str(int(message.revision) + 1)
	world.set_meta("blendity_world", true)
	message.body = original.merged({"strength":2.5,"sky":[1,0,0],"equator":[0,1,0],"ground":[0,0,1]}, true)
	send(peer, message)
	var ack := await read_line(peer)
	check(ack.get("status") == "applied", "changed gradient")
	inspect_gradient(world.environment, message.body)
	inspect_gradient(prior, original)
	check(world.environment.fog_enabled and world.environment.tonemap_exposure == 1.75, "fog and look")
	completed += 1


func run() -> void:
	var wire := OS.get_cmdline_user_args()[0]
	var scenes := DirAccess.get_directories_at(wire)
	check(scenes.size() == 10, "expected ten driver scenes")
	for name in scenes:
		await replay(wire.path_join(name).path_join("godot-0.bin"))
	check(completed == scenes.size(), "incomplete replay")
	print("1107 gradient captures=", completed, " failed=", failed)
	quit(int(failed))
