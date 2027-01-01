# Decal receiver verification

Use a disposable project and a hub build slot. Blender and Godot use isolated profiles. Unity uses the ordinary licensing profile and a disposable project. Unity renders PNGs with D3D11. Blender uses CPU Cycles.

Run from the repository root. The optional final argument is the sender capture directory. Omitting it selects the synthetic bent mesh.

    py -B tools/verification/decal127/native.py blender <blender.exe> <scratch> [capture]
    py -B tools/verification/decal127/native.py godot <godot_console.exe> <scratch> [capture]
    py -B tools/verification/decal127/native.py unity <Unity.exe> <scratch> [capture]

For Unreal, copy the plugin into a new disposable Unreal 5.8 editor project. The script joins the test to the local socket harness, which creates an empty map. Compile the scratch project after inserting the test.

    py -B tools/verification/decal127/ue.py <scratch-project>
    py -B tools/verification/decal127/fixture.py <scratch-project>
    py -B tools/verification/decal127/run_ue.py <UnrealEditor-Cmd.exe> <scratch-project/Lobby.uproject>

For sender captures, replace the fixture generation step with this command.

    py -B tools/verification/decal127/capture.py <scratch-project> <capture>

To rebuild the observer and replay a capture in the prepared disposable Lobby project, use one command.

    py -B tools/verification/decal127/rebuild_ue.py <UnrealEditor-Cmd.exe> <scratch-project/Lobby.uproject> <capture>

Each wire frame has a JSON header, a line feed and the number of bytes declared in its bin field. The initial place.bin contains both outputs. The two deltas move.bin and remove.bin update and then remove the decal. The observer recognizes Decal mark and Plaque, or Decal Arrow and Cube. In the Wall and Plaque fixture, the wrapped mesh sits on Wall. The UV composite belongs to Plaque.

For an untextured final host, capture.py follows the host's material slot through removal. All four receivers compare the received color, opacity, metallic and roughness with the final material packet and check that the composite is gone. Blender and Godot repeat those checks after reopening. Unreal checks for the engine's white fallback texture and records the material values in the test log.

The synthetic case uses two bent strips with two UV sets on the host, one UV set on the overlay, a half-transparent asymmetric mark, a separate untouched material user and a moved texture under a new key. Blender and Godot inspect actual pixels. Unity verifies the mesh GUID across edits. Unreal checks the base map, texture mip and blend mode using the null renderer. Review the camera frames as well as the native reports.

A separate Godot probe found that the headless dummy renderer can return old pixels after ImageTexture.update. The test uses replacement with a new texture key. Record any null-material diagnostic at teardown separately.

Append --headless to the native.py command to disable camera rendering and run the Unity editor with -nographics. The Wall and Plaque capture checks the exact initial object list so an unexpected projector fails verification.
