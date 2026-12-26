# SPDX-License-Identifier: GPL-2.0-or-later
# Run via File > Run in the script workspace in a disposable Godot editor project.
# Open the saved Room1131.tscn fixture from tools/ll125/bake_check/README.md.
# Select the Blendity dock and turn off Auto Connect before running.
@tool
extends EditorScript


func dock_control(dock: VBoxContainer, type: String, text: String) -> Control:
	for child in dock.find_children("*", type, true, false):
		if child is BaseButton and child.get("text") == text:
			return child
	return null


func click(button: BaseButton) -> bool:
	if button == null or button.disabled or not button.is_visible_in_tree():
		return false
	var viewport := button.get_viewport()
	var center := button.get_global_rect().get_center()
	var move := InputEventMouseMotion.new()
	move.position = center
	move.global_position = center
	viewport.push_input(move, true)
	for pressed in [true, false]:
		var event := InputEventMouseButton.new()
		event.position = center
		event.global_position = center
		event.button_index = MOUSE_BUTTON_LEFT
		event.pressed = pressed
		event.button_mask = MOUSE_BUTTON_MASK_LEFT if pressed else 0
		viewport.push_input(event, true)
	return true


func _run() -> void:
	var scene := EditorInterface.get_edited_scene_root()
	if scene == null or scene.scene_file_path != "res://Room1131.tscn":
		push_error("1209: Open the saved scratch Room1131 scene.")
		return
	var dock := EditorInterface.get_base_control().find_child("Blendity", true, false) as VBoxContainer
	var gi := scene.get_node_or_null("LightmapGI") as LightmapGI
	if dock == null or not dock.is_visible_in_tree() or gi == null or gi.light_data != null:
		push_error("1209: Show the Blendity dock and use the scratch scene's empty LightmapGI.")
		return
	var auto_connect := dock_control(dock, "CheckBox", "Auto Connect") as CheckBox
	var confirmation := dock_control(dock, "CheckBox", "Saved copy and verified static UV2") as CheckBox
	var stage := dock_control(dock, "Button", "Stage bake") as Button
	var check_bake := dock_control(dock, "Button", "Check bake") as Button
	var cancel := dock_control(dock, "Button", "Cancel bake check") as Button
	var path_entry := dock.find_children("*", "LineEdit", false, false)
	if auto_connect == null or auto_connect.button_pressed or confirmation == null or stage == null \
			or check_bake == null or cancel == null or path_entry.size() != 1:
		push_error("1209: Turn off Auto Connect and verify the live bake controls are available.")
		return
	var path := "res://Lighting126Staged-%d-%d.lmbake" % [OS.get_process_id(), Time.get_ticks_usec()]
	var path_field := path_entry[0] as LineEdit
	path_field.text = path
	var selection := EditorInterface.get_selection()
	selection.clear()
	selection.add_node(gi)
	var tree := dock.get_tree()
	if not confirmation.button_pressed and not click(confirmation):
		push_error("1209: Could not click the bake readiness confirmation.")
		return
	await tree.process_frame
	await tree.process_frame
	if not click(stage):
		push_error("1209: Stage bake must be actionable after confirming the saved scratch scene.")
		return
	await tree.process_frame
	await tree.process_frame
	if stage.disabled == false or check_bake.disabled or not click(cancel):
		push_error("1209: Stage bake must enable both Check and Cancel on a supported editor.")
		return
	await tree.process_frame
	await tree.process_frame
	if not check_bake.disabled or not cancel.disabled or confirmation.button_pressed \
			or gi.light_data != null or FileAccess.file_exists(path):
		push_error("1209: Cancellation must clear the staged job without creating or assigning bake data.")
		return
	for label in dock.find_children("*", "Label", false, false):
		if label is Label and label.text.contains("Bake check cancelled"):
			print("PASS 1209 dock stage and cancel through editor input; no bake resource written or applied")
			return
	push_error("1209: Cancellation must report its result in the Blendity dock.")
