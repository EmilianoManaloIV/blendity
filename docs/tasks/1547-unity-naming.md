# Unity managed asset filename alignment

Reproduce the Workshop Blockout mismatch on Unity 2022.3.22f1. Set a matching mesh and file stem before save, including legacy token paths, late geometry, LODs, source rename and recovery. Move verified generated files through AssetDatabase only. Preserve GUIDs, local GameObject names, moved files, collision safety and unchanged replay. Test on disposable projects and update the local bridge bundle with backup. Do not save the original scene.
