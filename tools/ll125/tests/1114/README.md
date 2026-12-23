# Local volume bindings for Godot games

Save a Resource using the add-on script volumes/binding.gd. The example hall.tres
pairs group 12 and profile 42 with a project audio bus. Author the expected v1
purpose, nonempty key and all typed effective fields locally. In game startup
after tree entry, call the BlendityVolumes child.

~~~gdscript
var token = runtime.bind_local(actor, preload("res://hall.tres"))
if token == 0:
    push_warning("Hall is unavailable")
~~~

Use the logical actor tagged blendity_actor or the moving body itself. Pass a
third argument for the camera, navigation region or scene parent. Disable a
resource through enabled or call runtime.unbind_local(token). Rebind other
edits and register again on restart. Keep one runtime per target.

| Purpose | Local setup and result |
| --- | --- |
| audio | Existing bus, gain in [0,1] relative to the starting volume |
| environment, post_processing | Camera3D with a project Environment preset for weather or camera appearance |
| water | Same preset setup, camera flag true and camera below surface in world metres |
| damage, healing | Connect hazard_tick(group, actor, points) for signed rate times elapsed intervals |
| navigation | NavigationRegion3D uses cost and exclude |
| streaming | PackedScene instantiated under the supplied parent while occupied |

These are discrete presets for positive group weight. Highest priority wins a
shared target, with lower numeric group and profile IDs breaking ties. Use the
legacy bind_camera and bind_audio separately for gradual fog and gain. A local
scene is instantiated synchronously on entry. Use small scenes. No distance
prefetch, delayed release, buoyancy, automatic health mutation or renderer
feature emulation is provided.

## Scratch game

From the repository root, run the first command for the CPU package check.
With a Hub engine slot and matching templates, use a new project path and a
fresh output path for the remaining commands.

~~~powershell
py tools/ll125/tests/1114/check.py
py tools/ll125/tests/1114/check.py --prepare D:/scratch/v1114
godot --headless --path D:/scratch/v1114 --import
godot --headless --path D:/scratch/v1114
godot --headless --path D:/scratch/v1114 --export-debug "Windows Desktop" D:/scratch/v1114.exe
D:/scratch/v1114.exe --headless
D:/scratch/v1114.exe --headless
~~~

Require zero exit, no script errors and the line "1114 volume failures=0" on
each game launch. The fixture reads a saved local bus binding and constructs
two offline room visits. Separately verify a saved sender-generated scene and
the existing volume_editor_test.gd and volume_test.gd in the joined sandbox.
