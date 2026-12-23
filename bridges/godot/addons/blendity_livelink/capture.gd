# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const Profile := preload("render_profile.gd")
const MAX_PIXELS := 8388608


static func _fail(reason: String) -> Dictionary:
	return {"ok": false, "error": reason}


static func _valid_context(context: Dictionary) -> bool:
	for key in ["scene", "revision", "camera"]:
		var token = context.get(key)
		if not token is String or token.is_empty() or token.length() > 128:
			return false
		for i in token.length():
			if token.unicode_at(i) < 33 or token.unicode_at(i) > 126:
				return false
	for key in ["frame", "time_us", "seed"]:
		if not context.get(key) is int or context[key] < 0 or context[key] > 9007199254740991:
			return false
	var sensor = context.get("sensor_mm")
	return (sensor is float or sensor is int) and is_finite(sensor) and sensor > 0


static func _active(camera: Camera3D) -> bool:
	return (is_instance_valid(camera) and camera.is_inside_tree()
		and not camera.is_queued_for_deletion() and camera.get_viewport().get_camera_3d() == camera)


static func _digest(data: PackedByteArray) -> String:
	var hash_context := HashingContext.new()
	hash_context.start(HashingContext.HASH_SHA256)
	hash_context.update(data)
	return hash_context.finish().hex_encode()


static func _id(value: Variant) -> String:
	return _digest(JSON.stringify(value, "", true, true).to_utf8_buffer())


static func _finite(value: Variant) -> bool:
	if value is float:
		return is_finite(value)
	if value is Dictionary:
		return _finite(value.values())
	if value is Array:
		for item in value:
			if not _finite(item):
				return false
	return true


static func _manifest(context: Dictionary, state: Dictionary, size: Vector2i,
		projection: Projection) -> Dictionary:
	if not _finite(state) or state.near_m <= 0 or state.far_m <= state.near_m:
		return _fail("Invalid camera or environment values")
	var ortho: bool = state.projection == Camera3D.PROJECTION_ORTHOGONAL
	var sensor := 0.0 if ortho else float(context.sensor_mm)
	var lens := 2.0 / projection.x.x if ortho else sensor * projection.x.x / 2.0
	var energy := (float(state.environment.get("tonemap_exposure", 1.0))
		* float(state.attributes.get("exposure_multiplier", 1.0)))
	if not is_finite(energy) or energy <= 0 or not is_finite(lens) or lens <= 0:
		return _fail("Invalid exposure or lens")
	var filters := []
	for effect in ["fog", "volumetric_fog", "glow", "adjustment"]:
		if state.environment.get(effect + "_enabled", false) and effect not in state.route.unsupported:
			filters.append(effect + "-" + _id(state.environment))
	var adapter := RenderingServer.get_video_adapter_name()
	if adapter.is_empty():
		return _fail("Unknown display adapter")
	var data := {
		"version": 1, "profile": state.route.profile, "build": Engine.get_version_info().string,
		"hardware": _id(adapter), "adapter": adapter, "scene": context.scene,
		"revision": context.revision, "camera": context.camera, "pose": _id(state.pose),
		"frame": context.frame, "time_us": context.time_us, "seed": context.seed,
		"width": size.x, "height": size.y, "crop": [0, 0, size.x, size.y], "eye": "Mono",
		"projection": "Orthographic" if ortho else "Perspective", "near_m": state.near_m,
		"far_m": state.far_m, "lens": lens, "sensor_mm": sensor, "pixel_aspect": 1,
		"shift_x": 0, "shift_y": 0, "output": "Display", "exposure_ev": log(energy) / log(2.0),
		"color_space": "sRGB", "view": "godot-" + str(state.environment.get("tonemap_mode", 0)),
		"filters": filters, "quality": _id(state.quality), "jitter": "off",
		"denoise": "unverified", "native": state, "comparison_verified": false,
	}
	return {"ok": true, "manifest": data}


# Directory creation reserves a fresh destination. Only a complete manifest commits the pair.
static func _write(image: Image, data: Dictionary, directory: String) -> Dictionary:
	var png := image.save_png_to_buffer()
	if png.is_empty() or DirAccess.make_dir_absolute(directory) != OK:
		return _fail("PNG encoding failed or destination unavailable")
	var path := directory.path_join("image.png")
	var file := FileAccess.open(path, FileAccess.WRITE)
	if file == null:
		return _fail("Cannot create image")
	file.store_buffer(png)
	file.close()
	data.image = _digest(png)
	if FileAccess.get_sha256(path) != data.image:
		return _fail("Incomplete image")
	var temp := directory.path_join("manifest.tmp")
	file = FileAccess.open(temp, FileAccess.WRITE)
	if file == null:
		return _fail("Cannot create manifest")
	var payload := JSON.stringify(data, "  ", true, true).to_utf8_buffer()
	file.store_buffer(payload)
	file.close()
	if (FileAccess.get_sha256(temp) != _digest(payload)
			or DirAccess.rename_absolute(temp, directory.path_join("manifest.json")) != OK):
		return _fail("Incomplete manifest")
	return {"ok": true, "manifest": data}


# Local caller supplies a frozen scene, identity, clock and clean mono viewport.
# No network message can select a destination or trigger a readback.
static func export_frame(camera: Camera3D, context: Dictionary, directory: String) -> Dictionary:
	if not _valid_context(context) or not _active(camera):
		return _fail("Invalid context or inactive camera")
	if (not directory.is_absolute_path() or "://" in directory
			or DirAccess.dir_exists_absolute(directory) or FileAccess.file_exists(directory)):
		return _fail("Select a new absolute output directory")
	var viewport := camera.get_viewport()
	if DisplayServer.get_name() == "headless" or viewport.use_xr or viewport.disable_3d:
		return _fail("A rendered mono 3D viewport is required")
	if viewport is SubViewport and viewport.render_target_update_mode != SubViewport.UPDATE_ALWAYS:
		return _fail("Use an always-updating SubViewport")
	var state := Profile.inspect(camera)
	if not state.route.ok:
		return _fail("Unknown active renderer")
	if (camera.projection == Camera3D.PROJECTION_FRUSTUM or viewport.use_taa
			or viewport.scaling_3d_mode > 1 or viewport.use_hdr_2d
			or state.attributes.get("auto_exposure_enabled", false)
			or ProjectSettings.get_setting("rendering/lights_and_shadows/use_physical_light_units", false)):
		return _fail("Require centered, fixed exposure, non-temporal SDR capture")
	var size := Vector2i(viewport.get_texture().get_size())
	if size.x <= 0 or size.y <= 0 or size.x * size.y > MAX_PIXELS:
		return _fail("Invalid capture dimensions")
	var projection := camera.get_camera_projection()
	var result := _manifest(context, state, size, projection)
	if not result.ok:
		return result
	await RenderingServer.frame_post_draw
	if (not _active(camera) or camera.get_viewport() != viewport
			or Profile.inspect(camera) != state or camera.get_camera_projection() != projection
			or Vector2i(viewport.get_texture().get_size()) != size):
		return _fail("Camera or viewport changed during capture")
	var image := viewport.get_texture().get_image()
	if image == null or image.get_size() != size or image.get_format() not in [Image.FORMAT_RGB8, Image.FORMAT_RGBA8]:
		return _fail("Missing or non-SDR image")
	var worker := Thread.new()
	if worker.start(_write.bind(image, result.manifest, directory)) != OK:
		return _fail("Cannot start image writer")
	var tree := camera.get_tree()
	while worker.is_alive():
		await tree.process_frame
	return worker.wait_to_finish()
