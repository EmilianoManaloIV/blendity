# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree

const Client = preload("res://addons/blendity_livelink/link_client.gd")
var client = Client.new()
var folder = OS.get_environment("LL_RUN").replace("\\", "/") + "/"
var sample := 1
var readback = preload("res://godot.gd").new()

func _initialize():
    var parent = Node3D.new()
    root.add_child(parent)
    readback.install(parent)
    client.scene_parent = parent
    client.auto_connect = false
    if not client.connect_to(int(OS.get_environment("LL_PORT"))):
        quit(1)

func linear_rgb(color: Color):
    var c = color.srgb_to_linear()
    return [c.r, c.g, c.b]

func _process(_delta):
    if FileAccess.file_exists(folder + "done"):
        client.disconnect_link()
        return true
    client.poll()
    if not FileAccess.file_exists(folder + "source1.json"):
        return false
    if client.binding.is_empty() or not FileAccess.file_exists(folder + "read" + str(sample)):
        return false
    var row = {"session":client.binding.session, "victim":false, "objects":[],
        "ms":int(Time.get_unix_time_from_system()*1000), "version":Engine.get_version_info().string}
    for node in client.applier.objects.values():
        if not is_instance_valid(node):
            continue
        if node.name == "LL1130Box":
            row.x = abs(node.position.x)
            if node is MeshInstance3D and node.mesh and node.mesh.get_surface_count() > 0:
                row.vertices = node.mesh.surface_get_array_len(0)
        if node.name == "LL1130Camera":
            for child in node.get_children():
                if child is Camera3D:
                    row.fov = child.fov
        if node.name == "LL1130Light":
            for child in node.get_children():
                if child is Light3D:
                    row.intensity = child.light_energy
        if node.name == "LL1130Delete":
            row.victim = true
        if str(node.name).begins_with("LL1130"):
            row.objects.append([str(node.name),node.get_class(),str(node.position)])
    if row.has("x"):
        readback.observe(client, folder, row)
        row.project = ProjectSettings.globalize_path("res://")
        var config = ConfigFile.new()
        if config.load("res://addons/blendity_livelink/plugin.cfg") == OK:
            row.bridgeVersion = config.get_value("plugin", "version")
        # The extended point light is not a legacy blendity_part.
        # For this assumed-candela fixture the receiver maps axial / PI to energy.
        if client._synced and client._stage == null and row.measurements.has("box_id"):
            for node in client.applier.objects.values():
                if not is_instance_valid(node) or node.name != "LL1130Light":
                    continue
                for child in node.get_children():
                    if child is OmniLight3D and child.get_meta("blendity_lighting", "") == "lights" and not child.is_queued_for_deletion():
                        row.native.axial_energy = child.light_energy
                        if ProjectSettings.get_setting("rendering/lights_and_shadows/use_physical_light_units", false):
                            row.measurements.intensity = child.get_param(Light3D.PARAM_INTENSITY) / (4.0 * PI)
                        else:
                            row.measurements.intensity = child.light_energy * PI
        row.groups = {}
        for key in client.applier.volumes.groups:
            row.groups[key] = client.applier.volumes.groups[key].enabled
        var world = client.applier.root.get_node_or_null("Blendity World")
        if world is WorldEnvironment and world.environment:
            var env = world.environment
            row.strength = env.background_energy_multiplier
            if env.sky and env.sky.sky_material is ProceduralSkyMaterial:
                var mat = env.sky.sky_material
                row.sky = linear_rgb(mat.sky_top_color)
                row.equator = linear_rgb(mat.sky_horizon_color)
                row.ground = linear_rgb(mat.ground_bottom_color)
        var path = folder + "godot" + str(sample) + ".json"
        var file = FileAccess.open(path + ".tmp", FileAccess.WRITE)
        file.store_string(JSON.stringify(row))
        file.close()
        if DirAccess.rename_absolute(path + ".tmp", path) != OK:
            quit(2)
            return true
        sample += 1
    return false
