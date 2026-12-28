# SPDX-License-Identifier: GPL-2.0-or-later
# Copy into a scratch Godot project with the add-on. Run --script res://test_capture.gd
# once headless and once per rendering method with a display. Use a process timeout.
extends SceneTree

const Profile := preload("res://addons/blendity_livelink/render_profile.gd")
const Capture := preload("res://addons/blendity_livelink/capture.gd")
const CONTEXT := {
	"scene": "room", "revision": "r1", "camera": "door", "frame": 42,
	"time_us": 1750000, "seed": 7, "sensor_mm": 36.0,
}
const SIZE := Vector2i(128, 64)
var failed := false


func _initialize() -> void:
	_run.call_deferred()


func _check(condition: bool, label: String) -> void:
	if not condition:
		failed = true
		push_error(label)


func _profiles() -> void:
	var forward := Profile.capabilities("forward_plus")
	var mobile := Profile.capabilities("mobile")
	var compat := Profile.capabilities("gl_compatibility")
	_check(forward.profile == "GodotForwardPlus" and "volumetric_fog" in forward.native_candidates,
		"Forward+ volumetric fog")
	_check(mobile.profile == "GodotMobile" and "glow" in mobile.native_candidates, "Mobile glow")
	_check(compat.profile == "GodotCompatibility" and "auto_exposure" in compat.unsupported,
		"Compatibility exposure")
	_check("dof" in mobile.native_candidates and "dof" in mobile.local_only, "Mobile local DOF")
	_check("dof" in compat.unsupported and "dof" in forward.native_candidates, "DOF routes")
	for effect in ["taa", "auto_exposure"]:
		_check(effect in forward.native_candidates and effect in mobile.unsupported
			and effect in compat.unsupported, "Forward+ only " + effect)
	for route in [mobile, compat]:
		_check("volumetric_fog" in route.unsupported, "Disclose unavailable volumetrics")
	for route in [forward, mobile, compat]:
		_check(route.ok and "fog" in route.native_candidates and "tone_mapping" in route.native_candidates,
			"Ordinary fog and tone mapping")
	_check(not Profile.capabilities("unknown").ok, "Unknown renderer")
	_check(not Profile.inspect(null).ok, "Missing camera")


func _background(color: Color) -> Environment:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = color
	return env


func _verify_pair(path: String, red: bool) -> Dictionary:
	var png := path.path_join("image.png")
	var image := Image.load_from_file(png)
	if image == null or image.get_size() != SIZE:
		_check(false, "Expected 128x64 PNG")
		return {}
	var pixel := image.get_pixel(64, 32)
	_check(pixel.r > pixel.b if red else pixel.b > pixel.r, "Rendered active environment")
	var data = JSON.parse_string(FileAccess.get_file_as_string(path.path_join("manifest.json")))
	if not data is Dictionary:
		_check(false, "Missing JSON evidence")
		return {}
	_check(data.image == FileAccess.get_sha256(png), "PNG digest")
	_check(data.width == SIZE.x and data.height == SIZE.y and data.eye == "Mono", "Mono size")
	_check(data.output == "Display" and not data.comparison_verified, "Display evidence only")
	_check(data.native.quality.has("msaa_3d") and not data.quality.is_empty(), "Quality evidence")
	_check(data.frame == 42 and data.camera == ("door" if red else "window"), "Caller identity")
	return data


func _display(a: Camera3D, b: Camera3D, dest: String) -> void:
	var first := dest.path_join("first")
	var result := await Capture.export_frame(a, CONTEXT, first)
	if not result.ok:
		_check(false, str(result))
		return
	var door := _verify_pair(first, true)
	if door.is_empty():
		return
	# KEEP_HEIGHT at 90 degrees, 2:1 viewport and 36 mm horizontal sensor.
	_check(is_equal_approx(door.lens, 9.0), "Horizontal lens conversion")
	var manifest := first.path_join("manifest.json")
	var digest := FileAccess.get_sha256(manifest)
	var stale := dest.path_join("stale")
	RenderingServer.frame_pre_draw.connect(b.make_current, CONNECT_ONE_SHOT)
	result = await Capture.export_frame(a, CONTEXT, stale)
	_check(not result.ok and not DirAccess.dir_exists_absolute(stale), "Mid-frame camera switch")
	b.make_current()
	var context := CONTEXT.duplicate()
	context.camera = "window"
	result = await Capture.export_frame(b, context, first)
	_check(not result.ok and FileAccess.get_sha256(manifest) == digest, "Protect manifest")
	_check(FileAccess.get_sha256(first.path_join("image.png")) == door.image, "Protect PNG")
	var second := dest.path_join("second")
	result = await Capture.export_frame(b, context, second)
	if not result.ok:
		_check(false, str(result))
		return
	var window := _verify_pair(second, false)
	_check(window.pose != door.pose and window.lens > door.lens, "New pose and lens")
	_check(window.quality == door.quality, "Stable viewport quality")
	print("Capture evidence ", dest, " renderer ", door.profile)


func _run() -> void:
	_profiles()
	var view := SubViewport.new()
	view.size = SIZE
	view.world_3d = World3D.new()
	view.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	root.add_child(view)
	var world := WorldEnvironment.new()
	var original := _background(Color.RED)
	world.environment = original
	view.add_child(world)
	var a := Camera3D.new()
	a.fov = 90
	view.add_child(a)
	var b := Camera3D.new()
	b.position.x = 4
	b.fov = 45
	b.environment = _background(Color.BLUE)
	view.add_child(b)
	a.make_current()
	await process_frame
	var door := Profile.inspect(a)
	var window := Profile.inspect(b)
	_check(door.pose != window.pose and door.fov != window.fov, "Independent poses and lenses")
	_check(door.environment_source == "world" and window.environment_source == "camera",
		"Camera environment takes precedence")
	_check(door.environment.background_color != window.environment.background_color, "Effective color")
	var dest := OS.get_user_data_dir().path_join("capture-%d-%d" % [OS.get_process_id(), Time.get_ticks_usec()])
	if DirAccess.make_dir_absolute(dest) != OK:
		quit(1)
		return
	var invalid := dest.path_join("invalid")
	var result := await Capture.export_frame(b, CONTEXT, invalid)
	_check(not result.ok, "Inactive camera")
	var context := CONTEXT.duplicate()
	context.sensor_mm = NAN
	result = await Capture.export_frame(a, context, invalid)
	_check(not result.ok, "Nonfinite sensor")
	if DisplayServer.get_name() == "headless":
		result = await Capture.export_frame(a, CONTEXT, invalid)
		_check(not result.ok, "No headless image")
	else:
		a.projection = Camera3D.PROJECTION_FRUSTUM
		result = await Capture.export_frame(a, CONTEXT, invalid)
		_check(not result.ok, "Unsupported projection")
		a.projection = Camera3D.PROJECTION_PERSPECTIVE
		await _display(a, b, dest)
	_check(not DirAccess.dir_exists_absolute(invalid), "Rejected captures leave no files")
	_check(world.environment == original and view.world_3d.environment == original
		and original.background_color == Color.RED and b.environment.background_color == Color.BLUE,
		"Preserve local WorldEnvironment and camera override")
	quit(1 if failed else 0)
