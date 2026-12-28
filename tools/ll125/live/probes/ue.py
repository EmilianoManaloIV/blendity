# SPDX-License-Identifier: GPL-2.0-or-later
import os
from pathlib import Path
import unreal as ue

root = Path(os.environ["LL_RUN"])
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()


def tick(delta):
    ue.SystemLibrary.execute_console_command(world, "Blendity.JoinedProbe")
    if (root / "done").exists():
        ue.unregister_slate_post_tick_callback(handle)
        ue.EditorPythonScripting.set_keep_python_script_alive(False)


handle = ue.register_slate_post_tick_callback(tick)
ue.EditorPythonScripting.set_keep_python_script_alive(True)
