# SPDX-License-Identifier: GPL-2.0-or-later
"""Run shoot(folder) from UE editor Python in an isolated, staged editor world."""
import json
from pathlib import Path
import time

import unreal as ue


def shoot(folder):
    folder = Path(folder)
    sheet = json.loads((folder / "sheet.json").read_text(encoding="utf8"))
    command = (folder / "command.txt").read_text(encoding="utf8").strip()
    parts = command.split()
    if (len(parts) != 14 or parts[0] != "Blendity.Capture"
            or parts[1] not in ("UnrealStatic", "UnrealLumen", "UnrealPath")
            or parts[1] != sheet["profile"]
            or any(any(c not in "0123456789.-" for c in v) for v in parts[2:])):
        raise ValueError("Invalid preview request")
    if any((folder / n).exists() for n in ("image.png", "image.txt", "observations.json")):
        raise FileExistsError(folder)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    selected = actors.get_selected_level_actors()
    if len(selected) != 1 or not isinstance(selected[0], ue.CameraActor):
        raise ValueError("Select only the staged CameraActor")
    component = selected[0].get_component_by_class(ue.CameraComponent)
    if component.get_path_name() != sheet["native_camera"]:
        raise ValueError("Wrong camera component")
    saved = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "BlendityCaptures"
    existing = set(saved.glob("*.png"))
    deadline = time.monotonic() + 120

    def poll(_delta):
        fresh = set(saved.glob("*.png")) - existing
        if not fresh and time.monotonic() < deadline:
            return
        ue.unregister_slate_post_tick_callback(handle)
        if len(fresh) != 1:
            ue.log_error("Missing or ambiguous Blendity preview")
            return
        path = fresh.pop()
        report = path.with_suffix(".txt").read_text(encoding="utf8").splitlines()
        if "camera=" + sheet["native_camera"] not in report or "request=" + " ".join(parts[1:]) not in report:
            ue.log_error("Unrelated capture")
            return
        for ext in (".png", ".txt"):
            with (folder / ("image" + ext)).open("xb") as stream:
                stream.write(path.with_suffix(ext).read_bytes())
        ue.log("Collected Blendity preview in " + str(folder))

    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    ue.SystemLibrary.execute_console_command(world, " ".join(parts))
    handle = ue.register_slate_post_tick_callback(poll)
