# Replay the baked-light round trip

Run only in an empty disposable Built-in graphics project. This fixture creates a scene, installs generated assets, replaces open scenes and exits the test editor.

1. Create an empty capture directory outside the project. Set `BLENDITY_BAKE_REPLAY_DIR` to its absolute path. Use isolated project, preferences, cache and trash directories for Blendity.
2. Set `BLENDITY_TEST_FILTER=0836` and run `blendity_tests --group livelink`. Require a passing sender run with nonempty sync, first, rebake, reconnect, stale, moved and clear recordings. Keep the RGB and corner sidecars beside them.
3. Add the local package from `bridges/unity/com.blendity.livelink` to the disposable project. Close the project. Create an empty `.blendity-smoke-project` file at its root and copy both C# fixtures into its `Assets/Editor` folder.
4. Start the project in a licensed Windows Unity Editor with the same capture variable and graphics enabled. A Hub launch must inherit that variable. Use D3D11, with no automatic quit argument. Check for fresh `final-pass.txt` and `final-light-pass.txt` in the project root and the render comparisons in the editor log. A failure writes the corresponding error file.
5. Remove the fixture scripts before using that project again.

The replay checks chart correspondence, HDR data, rebaking, stale packets, asset reuse, scene reload, existing Unity slots, changed ownership and clearing. The rendering control compares a lightmapped object with a realtime receiver, then disables the sun, forces realtime lighting and clears the page. See [the protocol](../../docs/LIVELINK.md) and [task 0836](../../docs/tasks/0836-live-link-lightmaps.md).
