# SPDX-License-Identifier: GPL-2.0-or-later
"""Run in the UE editor on the isolated 1100 map before and after reopening."""
import unreal as ue


def inspect():
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    paths = []
    for label in ("DoorA", "DoorB"):
        matches = [a for a in actors.get_all_level_actors() if a.get_actor_label() == label]
        assert len(matches) == 1, (label, matches)
        component = matches[0].get_component_by_class(ue.StaticMeshComponent)
        assert component.get_editor_property("mobility") == ue.ComponentMobility.STATIC, label
        mesh = component.get_editor_property("static_mesh")
        path = mesh.get_path_name()
        assert path.startswith("/Game/Rooms/"), path
        assert ue.EditorAssetLibrary.does_asset_exist(path), path
        assert mesh.get_editor_property("light_map_coordinate_index") == 1, path
        assert editor.get_lod_count(mesh) == 2, path
        assert editor.get_simple_collision_count(mesh) == 3, path
        assert mesh.get_material(0).get_path_name() == "/Game/Materials/Brick.Brick", path
        for lod in range(2):
            # UE reports source channel count here, even after native UV generation.
            channels = editor.get_num_uv_channels(mesh, lod)
            settings = editor.get_lod_build_settings(mesh, lod)
            if settings.get_editor_property("generate_lightmap_u_vs"):
                assert channels == 1, (lod, channels)
                assert settings.get_editor_property("dst_lightmap_index") == 1, lod
            else:
                assert channels == 2, (lod, channels)
        paths.append(path)
    assert paths[0] == paths[1], paths
    ue.log("1100 offline reference checks passed for " + paths[0])


inspect()
