# 1146 Unity project collision defaults

Owner requests a repair for rejected box collider sets in a VRChat scene and the main program. Unity 2022.3.22f1 rejected owner 301 twice because the default all-bits mask requested pairs ignored by the project. Under 0935, treat the default mask on Unity as no extra exclusions. The project matrix stays authoritative. Preserve explicit mask validation, owner staging, triggers, and removal. Do not edit project physics, layers or the saved scene.

Implement in the packaged Unity receiver and verify the normal program installation path. Test in a disposable Unity project with a restricted Default layer, confirm enabled native boxes, placement, ordinary versus trigger behavior, replacement, removal and unchanged filtering. Retain diagnostics for incompatible custom filters. Confirm real receiver evidence separately from synthetic tests. Keep backups outside the user project.
