## 2026-12-22 (round 995): Keep custom normals aligned through Reset XForm

**Fixed** Applying rotation and scale to a duplicated mesh now turns its custom normals and shape offsets with it, including mirrored and uneven scales. Reset XForm leaves the mesh intact if an axis has zero or invalid scale.

**Verification** The modeling regressions cover a shared mesh and material, modifier edits, undo and redo, and saving and reloading the scene.
