## 2026-12-23 (round 1139): Live Link package validation

**Asked:** Build both Unity formats and the Blender, Godot and Unreal packages for 1.2.5.

**Changed (task 1139)**
- Check receiver manifests, Unity metadata, Godot preloads, Blender entry points and Unreal modules before writing packages. Stage all five archives before replacing individual files.
- Check clean Git archives on Windows, Linux and macOS in release CI. Keep one set of downloadable workflow artifacts.

**Checked:** Local archive, metadata and rejection tests on Windows. Joined client reports, Godot IDs and editor installation checks pending.

<!-- tools/README.md -->
append:

For a joined Live Link release, run Python 3 on a clean export with
`tools/unity_meta.py --check`, `tools/test_package_bridges.py` and
`tools/package_bridges.py --joined --out dist/bridges`. The last command requires matching
receiver discovery versions and Godot script and shader UID files. Without
`--joined`, the packager allows partial development trees with older discovery reports
and missing UID companions. Test installation separately in disposable projects.
