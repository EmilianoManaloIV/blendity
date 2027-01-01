# SPDX-License-Identifier: GPL-2.0-or-later
# Blendity Live Link for Godot 4.2+ (task 0276): follows the scene open in Blendity in the edited scene, under a
# "Blendity Live Link" node. A dock (right, beside the Inspector) shows the state, Auto Connect, a port and
# Connect / Disconnect; with Auto Connect on (the default) it connects by itself while Blendity's Live Link runs.
@tool
extends EditorPlugin

const Client := preload("link_client.gd")
const Applier := preload("link_applier.gd")
const Bake := preload("bake.gd")
const SETTING_AUTO := "blendity_livelink/auto_connect"
const SETTING_PORT := "blendity_livelink/port"

var client = Client.new()
var dock: VBoxContainer
var recovery: HFlowContainer
var remove_local: Button
var keep_local: Button
var reverse_dialog: ConfirmationDialog
var reverse_ticket := {}
var status_label: Label
var counts_label: Label
var auto_box: CheckBox
var port_box: SpinBox
var button: Button
var stage: Button
var send_edit: Button
var bake_path: LineEdit
var bake_confirm: CheckBox
var bake_stage: Button
var bake_check: Button
var bake_cancel: Button
var bake_status: Label
var _bake := Bake.new()
var _bake_revision := ""


func _enter_tree() -> void:
	client.undo_manager = get_undo_redo()
	var es := EditorInterface.get_editor_settings()
	if not es.has_setting(SETTING_AUTO):
		es.set_setting(SETTING_AUTO, true)
	if not es.has_setting(SETTING_PORT):
		es.set_setting(SETTING_PORT, 0)
	client.auto_connect = bool(es.get_setting(SETTING_AUTO))
	client.manual_port = int(es.get_setting(SETTING_PORT))
	_build_dock()
	add_control_to_dock(DOCK_SLOT_RIGHT_UL, dock)
	get_tree().node_removed.connect(_removed)
	scene_changed.connect(_on_scene_changed)
	scene_saved.connect(_saved_references)
	_on_scene_changed(EditorInterface.get_edited_scene_root())
	set_process(true)


func _exit_tree() -> void:
	set_process(false)
	scene_saved.disconnect(_saved_references)
	get_tree().node_removed.disconnect(_removed)
	_bake.cancel()
	_bake_revision = ""
	client.disconnect_link()
	if scene_changed.is_connected(_on_scene_changed):
		scene_changed.disconnect(_on_scene_changed)
	remove_control_from_docks(dock)
	dock.queue_free()


func _build_dock() -> void:
	dock = VBoxContainer.new()
	dock.name = "Blendity"
	auto_box = CheckBox.new()
	auto_box.text = "Auto Connect"
	auto_box.tooltip_text = "Connect by itself whenever Blendity's Live Link runs (it writes ~/.blendity/livelink.json)."
	auto_box.button_pressed = client.auto_connect
	auto_box.toggled.connect(_on_auto_toggled)
	dock.add_child(auto_box)
	var row := HBoxContainer.new()
	var pl := Label.new()
	pl.text = "Port"
	row.add_child(pl)
	port_box = SpinBox.new()
	port_box.min_value = 0
	port_box.max_value = 65535
	port_box.value = client.manual_port
	port_box.tooltip_text = "0: the port Blendity's discovery file names. Another: always this one."
	port_box.value_changed.connect(_on_port_changed)
	row.add_child(port_box)
	dock.add_child(row)
	button = Button.new()
	button.pressed.connect(_on_button)
	dock.add_child(button)
	recovery = HFlowContainer.new()
	dock.add_child(recovery)
	for unlink in [false, true]:
		var action := Button.new()
		action.text = "Unlink missing" if unlink else "Restore missing"
		action.pressed.connect(client.decide_missing.bind(unlink))
		recovery.add_child(action)
	remove_local = Button.new()
	remove_local.text = "Remove selected link locally..."
	remove_local.pressed.connect(_remove_selected)
	dock.add_child(remove_local)
	keep_local = Button.new()
	keep_local.text = "Keep source and choose Restore or Unlink"
	keep_local.pressed.connect(client.keep_source)
	dock.add_child(keep_local)
	reverse_dialog = ConfirmationDialog.new()
	reverse_dialog.title = "Also delete in Blendity?"
	reverse_dialog.ok_button_text = "Request source deletion"
	reverse_dialog.cancel_button_text = "Keep source"
	reverse_dialog.confirmed.connect(_confirm_reverse)
	reverse_dialog.canceled.connect(_keep_source)
	dock.add_child(reverse_dialog)
	stage = Button.new()
	stage.text = "Stage selected transform"
	stage.pressed.connect(_stage_transform)
	dock.add_child(stage)
	send_edit = Button.new()
	send_edit.text = "Send staged transform for review"
	send_edit.pressed.connect(_send_transform)
	dock.add_child(send_edit)
	status_label = Label.new()
	status_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	dock.add_child(status_label)
	counts_label = Label.new()
	dock.add_child(counts_label)
	_build_bake_controls()


func _build_bake_controls() -> void:
	bake_path = LineEdit.new()
	bake_path.placeholder_text = "res://Room-staged.lmbake"
	bake_path.tooltip_text = "Enter a fresh LightmapGI bake file in the Godot project. Disconnect before staging."
	dock.add_child(bake_path)
	bake_confirm = CheckBox.new()
	bake_confirm.text = "Saved copy and verified static UV2"
	bake_confirm.tooltip_text = "Confirm this saved staging copy uses stationary meshes and non-overlapping padded UV2 charts."
	dock.add_child(bake_confirm)
	var actions := HFlowContainer.new()
	dock.add_child(actions)
	bake_stage = Button.new()
	bake_stage.text = "Stage bake"
	bake_stage.pressed.connect(_stage_bake)
	actions.add_child(bake_stage)
	bake_check = Button.new()
	bake_check.text = "Check bake"
	bake_check.pressed.connect(_check_bake)
	actions.add_child(bake_check)
	bake_cancel = Button.new()
	bake_cancel.text = "Cancel bake check"
	bake_cancel.pressed.connect(_cancel_bake)
	actions.add_child(bake_cancel)
	bake_status = Label.new()
	bake_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	dock.add_child(bake_status)


func _saved_references(path: String) -> void:
	var scene: Node = client.scene_parent
	if is_instance_valid(scene) and scene == EditorInterface.get_edited_scene_root() and path == scene.scene_file_path:
		client.scene_saved(scene)


func _on_scene_changed(root: Node) -> void:
	if client.scene_parent == root:
		return
	_invalidate_bake("The scene changed. Stage the bake again in the current saved copy.")
	bake_confirm.button_pressed = false
	client.change_scene(root)


func _on_auto_toggled(on: bool) -> void:
	client.auto_connect = on
	EditorInterface.get_editor_settings().set_setting(SETTING_AUTO, on)


func _on_port_changed(v: float) -> void:
	client.manual_port = int(v)
	EditorInterface.get_editor_settings().set_setting(SETTING_PORT, int(v))


func _on_button() -> void:
	if client.peer != null:
		client.hold()
		return
	_invalidate_bake("Live Link is reconnecting. Disconnect and stage the bake again.")
	client.held = false
	if client.scene_parent == null:
		client.status = "Open a 3D scene first: the objects go under its root."
		return
	if not client.try_auto_connect():
		client.connect_to(40100)


func _input(event: InputEvent) -> void:
	if event is InputEventKey or event is InputEventMouseButton or event is InputEventMouseMotion:
		client.note_editor_input()


func _process(_delta: float) -> void:
	_on_scene_changed(EditorInterface.get_edited_scene_root())
	if not _bake_revision.is_empty() and (_bake_scene_revision() != _bake_revision or not _bake_disconnected()):
		_invalidate_bake("The saved copy or Live Link connection changed. Stage the bake again.")
	client.poll()
	var bake_pending := not _bake_revision.is_empty()
	bake_stage.disabled = bake_pending or not _bake_disconnected() or not bake_confirm.button_pressed
	bake_check.disabled = not bake_pending
	bake_cancel.disabled = not bake_pending
	bake_path.editable = not bake_pending
	bake_confirm.disabled = bake_pending
	button.text = "Disconnect" if client.peer != null else "Connect"
	recovery.visible = not client.missing_owners.is_empty() and client.peer == null
	remove_local.visible = client.project.mode == "two_way" and client.removal.is_empty() and client.catalog.current(client)
	keep_local.visible = not client.removal.is_empty()
	stage.visible = client.edits_ready()
	send_edit.visible = stage.visible
	var a = client.applier
	var link_root: Node = client.scene_parent.get_node_or_null(Applier.ROOT_NAME) if is_instance_valid(client.scene_parent) else null
	var bake := Applier.local_probe_bake_status(link_root)
	var detail: String = client.status + "\n" + client.profile_status + "\n" + client.edit_status()
	if not client.project.display.import_status.is_empty():
		detail += "\n" + client.project.display.import_status
	status_label.text = detail if bake.is_empty() else detail + "\n" + bake
	counts_label.text = "" if a == null else "%s  ·  %d messages, %d objects%s" % [client.import_progress(), client.messages, a.objects.size(), " - Blendity is in Play mode" if a.playing else ""]


func _bake_disconnected() -> bool:
	return client.peer == null and (client.held or not client.auto_connect)


func _bake_scene_revision() -> String:
	var scene := EditorInterface.get_edited_scene_root()
	if not is_instance_valid(scene) or scene.scene_file_path.is_empty():
		return ""
	return "%d:%s" % [scene.get_instance_id(), scene.scene_file_path]


func _stage_bake() -> void:
	if not _bake_disconnected():
		bake_status.text = "Disconnect Live Link or turn Auto Connect off before staging."
		return
	var revision := _bake_scene_revision()
	if revision.is_empty():
		bake_status.text = "Save a staging copy of the scene first."
		return
	var selection := EditorInterface.get_selection().get_selected_nodes()
	var gi: LightmapGI = selection[0] as LightmapGI if selection.size() == 1 else null
	if gi == null:
		bake_status.text = "Select the staged scene's LightmapGI in the Scene dock."
		return
	var confirmed := bake_confirm.button_pressed
	var result := _bake.begin(EditorInterface.get_edited_scene_root(), gi, true, confirmed,
			revision, bake_path.text, confirmed)
	bake_status.text = result.reason
	if result.route == "pending":
		_bake_revision = revision
		bake_status.text = "Use Bake Lightmaps in the LightmapGI Inspector and save the data to %s. Then check the bake here." % result.destination


func _check_bake() -> void:
	if _bake_revision.is_empty():
		return
	var revision := _bake_scene_revision()
	if not _bake_disconnected() or revision != _bake_revision:
		_invalidate_bake("The saved copy or Live Link connection changed. Stage the bake again.")
		return
	var result := _bake.finish(revision)
	_bake_revision = ""
	bake_confirm.button_pressed = false
	bake_status.text = result.reason


func _cancel_bake() -> void:
	_invalidate_bake("Bake check cancelled. Stop any active bake in the Godot editor.")


func _invalidate_bake(message: String) -> void:
	if _bake_revision.is_empty():
		return
	_bake.cancel()
	_bake_revision = ""
	bake_confirm.button_pressed = false
	bake_status.text = message


func _stage_transform() -> void:
	var selected := EditorInterface.get_selection().get_selected_nodes()
	if selected.size() == 1 and client.stage_transform(selected[0] as Node3D, get_undo_redo()):
		client.status = "Staged %s. Undo to cancel." % selected[0].name
	else:
		client.status = "Select one changed linked object with a current transform base."


func _send_transform() -> void:
	if client.send_transform():
		client.status = "Submitted transform"
	else:
		client.status = "No current staged transform. Check the selection and base."


func _removed(node: Node) -> void:
	if node.has_meta("blendity_pair126") and node.has_meta("blendity_id"):
		client.check_presence = true


func _remove_selected() -> void:
	var nodes := EditorInterface.get_selection().get_selected_nodes()
	if nodes.size() != 1 or not client.remove_selected(nodes[0]):
		client.status = "Select one linked top-level object without children after a complete two-way sync."
		return
	reverse_ticket = client.removal.duplicate()
	reverse_dialog.dialog_text = "Removed %s (ID %s) locally. Request deletion of its source in %s? Blendity will ask again." % [
		nodes[0].name, reverse_ticket.owner, client.project.pair]
	reverse_dialog.popup_centered()


func _confirm_reverse() -> void:
	client.confirm_reverse(reverse_ticket)
	reverse_ticket.clear()


func _keep_source() -> void:
	if reverse_ticket == client.removal:
		client.keep_source()
	reverse_ticket.clear()
