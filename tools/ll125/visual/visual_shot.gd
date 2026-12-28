# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree

const Capture = preload("res://addons/blendity_livelink/capture.gd")

func _initialize():
    run.call_deferred()

func run():
    var folder = OS.get_cmdline_user_args()[0]
    var sheet = JSON.parse_string(FileAccess.get_file_as_string(folder.path_join("sheet.json")))
    if change_scene_to_file(sheet.native_scene) != OK:
        quit(1)
        return
    await scene_changed
    await RenderingServer.frame_post_draw
    var m = sheet.destination.Display
    var context = {"camera": m.camera, "scene": m.scene, "revision": m.revision,
        "frame": int(m.frame), "time_us": int(m.time_us), "seed": int(m.seed), "sensor_mm": m.sensor_mm}
    var result = await Capture.export_frame(root.get_camera_3d(), context, folder.path_join("native"))
    if not result.ok:
        push_error(result.error)
        quit(1)
        return
    quit(0)
