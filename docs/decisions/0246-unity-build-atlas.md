# 0246. Build saved Live Link lighting into Unity scenes

Accepted for local round 1561 under the approved lighting repair.

A MeshRenderer slot and LightmapSettings array assigned by the editor are transient. Unity 2022.3.22f1 reloaded the saved scene with UV2 intact and no assigned atlas in the scratch control (D:/m1558Unity/proof.log). Editor restoration depends on BlendityLink, which implements IEditorOnly when the SDK is present.

Run an early IProcessSceneWithReport callback on the active build copy. Validate the recorded surface and placement again and install standard Unity lightmap data while link metadata is available. Keep it independent of Live Link session state and avoid editor undo, persistent scene changes, SDK hooks or runtime components. Decline scenes with existing native lighting or a lighting data asset. The fallback is to leave those projects under Unity lighting control.

The callback incurs one geometry comparison per candidate in a build. An SDK that removes all metadata before Unity processes the build scene cannot be recovered by this hook. Verify a real SDK build separately.
