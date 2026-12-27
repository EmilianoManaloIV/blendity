# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends EditorPlugin

var plan: Dictionary
var scene: Node
var client
var samples := []
var refs := []
var start_frame := -1
var closed := false
var busy := false


func _enter_tree() -> void:
	plan = JSON.parse_string(OS.get_environment("SKY_PLAN"))
	set_process(true)


func stop(reason: String) -> void:
	set_process(false)
	push_error(reason)
	get_tree().quit(2)


func connect_link() -> void:
	if not client.connect_to(int(plan.port)):
		stop("connect failed")


func start() -> void:
	if plan.kind == "linked":
		client = load("res://addons/blendity_livelink/link_client.gd").new()
		client.auto_connect = false
		client.undo_manager = get_undo_redo()
		client.change_scene(scene)
		connect_link()
	elif plan.kind == "native":
		var world := WorldEnvironment.new()
		world.name = "Native"
		world.environment = Environment.new()
		if int(plan.sizes[0]) > 0:
			var sky := Sky.new()
			sky.sky_material = ProceduralSkyMaterial.new()
			world.environment.sky = sky
			world.environment.background_mode = Environment.BG_SKY
		else:
			world.environment.background_mode = Environment.BG_COLOR
			world.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		scene.add_child(world)
		world.owner = scene


func capture() -> void:
	var size := int(plan.sizes[samples.size()])
	var world: WorldEnvironment
	var worlds := scene.find_children("*", "WorldEnvironment", true, false)
	if worlds.size() != int(plan.kind != "blank"):
		stop("unexpected world count")
		return
	var row := {"size": 0, "world": "", "sky": "", "rid": "", "start": Engine.get_frames_drawn()}
	if not worlds.is_empty():
		world = worlds[0]
		if world.owner != scene:
			stop("wrong world owner")
			return
		row.world = str(world.get_path())
		var sky := world.environment.sky
		if sky != null:
			if size == 128:
				sky.radiance_size = Sky.RADIANCE_SIZE_128
			row.size = 1 << (5 + sky.radiance_size)
			row.sky = str(sky.get_instance_id())
			row.rid = str(sky.get_rid().get_id())
			refs.append(weakref(sky))
			if not sky.sky_material is ProceduralSkyMaterial:
				stop("unexpected sky")
				return
	if row.size != size:
		stop("wrong radiance size")
		return
	if client != null:
		row.counts = client.applier.counts.duplicate()
	samples.append(row)
	start_frame = row.start


func alive() -> Array:
	var result := []
	for ref in refs:
		result.append(ref.get_ref() != null)
	return result


func _process(_delta: float) -> void:
	if busy:
		return
	if scene == null:
		scene = EditorInterface.get_edited_scene_root()
		if scene == null:
			return
		if scene.scene_file_path != "res://trial.tscn":
			stop("wrong scene")
			return
		start()
	if scene != EditorInterface.get_edited_scene_root():
		stop("scene changed")
		return
	if client != null and not closed:
		client.poll()
		if client.peer == null:
			stop("lost connection")
			return
		if not client._synced:
			return
	if start_frame < 0:
		capture()
		return
	var frame := Engine.get_frames_drawn()
	if frame < start_frame + 8:
		return
	busy = true
	if not closed:
		samples.back()["end"] = frame
		samples.back()["alive"] = alive()
		if samples.size() < plan.sizes.size():
			client.disconnect_link()
			start_frame = -1
			connect_link()
			busy = false
			return
		if plan.save and EditorInterface.save_scene() != OK:
			stop("save failed")
			return
		if client != null:
			client.hold()
		samples.back()["held"] = alive()
		if plan.detach:
			client = null
			for child in scene.get_children():
				child.queue_free()
			closed = true
			start_frame = frame
			busy = false
			return
	set_process(false)
	var file := FileAccess.open(OS.get_environment("SKY_REPORT"), FileAccess.WRITE)
	file.store_string(JSON.stringify({"pid": OS.get_process_id(), "version": Engine.get_version_info().string,
		"editor": Engine.is_editor_hint(), "plan": plan, "samples": samples, "alive": alive(),
		"scene": str(scene.get_instance_id()), "frame": frame, "detached": closed,
		"children": scene.get_child_count(), "hash": FileAccess.get_sha256("res://trial.tscn")}))
	file.close()
	get_tree().quit()
