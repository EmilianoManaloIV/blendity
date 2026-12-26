# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends "res://addons/room/probe.gd"

var phases: Array = ["initial", "changed", "reconnect", "deleted", "saved"]
var reconnect_at := 0
var save_started := false
var token := OS.get_environment("ROOM126_TOKEN")


func _enter_tree() -> void:
	if mode == "offline":
		phases = ["reopened"]
	elif mode == "clean":
		phases = ["clean"]
	super()


func fail(reason: String) -> void:
	push_error(reason)
	set_process(false)
	get_tree().quit(2)


func _process(_delta: float) -> void:
	if save_started:
		return
	if FileAccess.file_exists(trial.path_join("abort")):
		fail("Hub abort")
		return
	if scene == null:
		scene = EditorInterface.get_edited_scene_root()
		if scene == null:
			return
		var version := Engine.get_version_info()
		if [version.major, version.minor, version.patch, version.status] != [4, 7, 2, "stable"]:
			fail("Unexpected Godot version")
			return
		if scene.scene_file_path != "res://trial.tscn":
			fail("Unexpected editor or scene")
			return
		if client != null:
			scene.child_entered_tree.connect(observe_root)
			client.change_scene(scene)
		publish(mode + ".ready", {"pid": OS.get_process_id(), "run": token, "version": version.string})
		return
	if scene != EditorInterface.get_edited_scene_root():
		fail("Changed edited scene")
		return
	# Keep draining even while Hub is waiting for another editor.
	if connection != null:
		client.poll()
		if client.peer != connection:
			fail("Unexpected disconnect or reconnect")
			return
		if client._synced and client.applier.objects.has(12):
			remember(client.applier.objects[12])
	var phase: String = phases.front()
	if reconnect_at > 0:
		if Time.get_ticks_msec() < reconnect_at:
			return
		reconnect_at = 0
		if not client.connect_to(int(request.port)):
			fail("Reconnect failed")
			return
		connection = client.peer
		commits = 0
		return
	if request.is_empty():
		var path := trial.path_join(phase + ".request.json")
		if not FileAccess.file_exists(path):
			return
		request = JSON.parse_string(FileAccess.get_file_as_string(path))
		if request.run != token or request.phase != phase:
			fail("Foreign request")
			return
		quiet = 0
		if phase == "reopened":
			if request.port != 0 or request.sender != 0:
				fail("Offline request specified sender")
				return
			finish(phase, reopened())
			return
		if phase == "reconnect":
			# Give the lane relay time to observe EOF before a new socket.
			client.disconnect_link()
			connection = null
			reconnect_at = Time.get_ticks_msec() + 500
			return
		if phase in ["initial", "clean"]:
			if not client.connect_to(int(request.port)):
				fail("Connection failed")
				return
			connection = client.peer
			commits = 0
			return
	if not client.connected() or not client._synced or client._stage != null or client.binding.is_empty():
		quiet = 0
		return
	if last_messages != client.messages:
		last_messages = client.messages
		quiet = 0
	quiet += 1
	stage = 2 if phase in ["deleted", "saved", "clean"] else 1
	if quiet < 3 or client.bulk.worker != null or client.applier.objects.has(12) != (stage == 1):
		return
	var report := snapshot(client.applier)
	if report.is_empty():
		return
	# A barrier can arrive before either of the two material updates.
	var expected := OS.get_environment("ROOM126_ORIGINAL" if phase == "initial" else "ROOM126_CHANGED")
	for key in ["10", "20"]:
		var matched := false
		for surface in report.meshes[key]:
			if surface.slot == 2 and surface.base.get("rgba", "") == expected:
				matched = true
		if not matched:
			return
	if phase == "saved":
		# Saving pumps editor frames. This final request must never be retried.
		save_started = true
		set_process(false)
		if EditorInterface.save_scene() != OK:
			fail("Save failed")
			return
	finish(phase, report)


func finish(phase: String, report: Dictionary) -> void:
	if report.is_empty():
		fail("Missing observation")
		return
	report.merge({"run": token, "phase": phase, "request": request})
	if phase in ["saved", "reopened"]:
		report["saved"] = FileAccess.get_sha256("res://trial.tscn")
	publish(phase + ".result.json", report)
	request = {}
	phases.pop_front()
	if phases.is_empty():
		set_process(false)
		if client != null:
			client.hold()
		get_tree().quit()


# Both snapshot() and reopened() call this hook on the native ArrayMesh.
func surfaces(app, key: int, node: MeshInstance3D) -> Array:
	var result := super.surfaces(app, key, node)
	for index in result.size():
		var arrays := node.mesh.surface_get_arrays(index)
		var normals := []
		if arrays[Mesh.ARRAY_NORMAL] == null:
			return []
		for point in arrays[Mesh.ARRAY_NORMAL]:
			normals.append([point.x, point.y, point.z])
		result[index]["normals"] = normals
	return result
