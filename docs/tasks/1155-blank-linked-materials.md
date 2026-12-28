# 1155 Recover blank Unity Live Link placeholders

Reproduce the missing base maps on a saved linked room in an isolated Unity copy. Restore a texture only when an old scene-local Standard placeholder has the generated name and default surface settings, no texture and no recorded owner, and the incoming material has a base texture. Preserve local assets, edits and custom shaders. Verify the exact transferred pixels and actual rendered output without saving user scenes.
