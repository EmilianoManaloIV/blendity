# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const PROFILES := {
	"forward_plus": "GodotForwardPlus",
	"mobile": "GodotMobile",
	"gl_compatibility": "GodotCompatibility",
}


# Renderer eligibility is separate from an enabled setting or a verified image.
static func capabilities(method: String) -> Dictionary:
	if not PROFILES.has(method):
		return {"ok": false, "error": "Unknown renderer"}
	var unsupported := ["motion_blur", "vignette", "contact_shadows"] # v1 mappings
	var native := ["sky", "fog", "tone_mapping", "exposure", "reflections"]
	# Godot 4.7 renderer table and CameraAttributes.auto_exposure_enabled.
	# A native candidate may still lack a shared 1068 mapping.
	var local_only := []
	if method == "forward_plus":
		native.append_array(["volumetric_fog", "ssao", "ssil", "ssr", "sdfgi", "taa", "auto_exposure"])
	else:
		unsupported.append_array(["volumetric_fog", "ssil", "ssr", "sdfgi", "taa", "auto_exposure"])
	if method == "gl_compatibility":
		unsupported.append("dof")
		local_only.append_array(["glow", "ssao"])
	else:
		native.append_array(["dof", "glow"])
	if method == "mobile":
		unsupported.append("ssao")
		local_only.append("dof")
	return {
		"ok": true, "profile": PROFILES[method], "native_candidates": native,
		"unsupported": unsupported, "fallback": "Preserve local settings and skip unmapped effects",
		"local_only": local_only,
	}


static func _settings(resource: Object, prefixes: Array) -> Dictionary:
	var result := {}
	if resource == null:
		return result
	for property in resource.get_property_list():
		var key := String(property.name)
		for prefix in prefixes:
			if key.begins_with(prefix):
				var value = resource.get(key)
				if value is Resource:
					result[key] = value.resource_path
				elif value is Color:
					result[key] = [value.r, value.g, value.b, value.a]
				elif typeof(value) in [TYPE_BOOL, TYPE_INT, TYPE_FLOAT]:
					result[key] = value
				break
	return result


static func inspect(camera: Camera3D) -> Dictionary:
	if not is_instance_valid(camera) or not camera.is_inside_tree():
		return {"ok": false, "error": "Camera outside scene"}
	var world := camera.get_world_3d()
	var env := camera.environment
	var source := "camera"
	if env == null:
		env = world.environment
		source = "world"
	if env == null:
		env = world.fallback_environment
		source = "fallback" if env != null else "default"
	var attributes := camera.attributes
	if attributes == null:
		attributes = world.camera_attributes
	var viewport := camera.get_viewport()
	var method := ""
	if RenderingServer.has_method("get_current_rendering_method"):
		method = RenderingServer.call("get_current_rendering_method")
	var route := capabilities(method)
	var transform := camera.get_camera_transform()
	var pose := []
	for axis in [transform.basis.x, transform.basis.y, transform.basis.z, transform.origin]:
		pose.append_array([axis.x, axis.y, axis.z])
	return {
		"ok": true, "route": route, "environment_source": source,
		"environment": _settings(env, [
			"background_", "sky", "ambient_light_", "reflected_light_", "fog_", "glow_",
			"volumetric_fog_", "tonemap_", "adjustment_", "ssao_", "ssil_", "ssr_", "sdfgi_"
		]),
		"attributes": _settings(attributes, ["exposure_", "auto_exposure_", "dof_", "frustum_"]),
		"quality": _settings(viewport, [
			"msaa_3d", "screen_space_aa", "use_taa", "scaling_3d_", "fsr_sharpness",
			"mesh_lod_threshold", "use_debanding", "use_hdr_2d", "positional_shadow_"
		]),
		"pose": pose, "projection": camera.projection, "near_m": camera.near,
		"far_m": camera.far, "fov": camera.fov, "size": camera.size,
		"keep_aspect": camera.keep_aspect, "viewport_xr": viewport.use_xr,
		"disable_3d": viewport.disable_3d,
		"update_mode": viewport.render_target_update_mode if viewport is SubViewport else -1, "cull_mask": camera.cull_mask,
	}
