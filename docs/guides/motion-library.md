# Motion Library

Choose **Motion Library** in Animation. The two original Blendity moves, Walking Loop and Friendly Wave, are available offline. The motion samples are offered under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The editor code keeps its own license. Search by name, category, source or duration, for example **upper 1.50s**. The second row gives packet size and installation status.

**Review Local Pack** reads a single data-only .blmotion file. Check the author's permission independently before choosing **Install Motion**. A license declaration is not proof of ownership. The project keeps at most 64 local packets in Assets/Motions. Installed filenames come from the packet content. Keep the name unchanged. Reopen the library to refresh.

**Open Mixamo** opens [Adobe's website](https://www.mixamo.com/) externally. Use your own account, check the [Mixamo FAQ](https://helpx.adobe.com/creative-cloud/faq/mixamo-faq.html), then import your permitted downloads through File > Import. The library does not convert Adobe downloads to reusable packets or automate sign-in.

## Packet example

Save these plain text lines as Wave.blmotion. The name, category, source and license occupy one line each. The sixth line gives duration in 30 Hz frames and forward distance in meters. Each following line contains the zero-based humanoid part, axis (0, 1 or 2), frame and local Euler angle in degrees.

```text
blendity_move 1
Wrist turn
Gesture
Example
CC0-1.0
30 0
12 2 0 0
12 2 15 30
12 2 30 0
```

See [the role order](../../src/scene/humanoid.h). The packet has a 64 KiB limit, 1 to 900 frames, up to 30 meters of travel in either direction and 1 to 2048 distinct keys. Use ASCII labels up to 64 characters, CC0-1.0 and angles between -180 and 180. A packet cannot contain file links or scripts.

## Audition a move

Click a move to see a neutral skeleton. Select a character and choose **Selected Rig** to try it on a copy. The preview shows mapped joints and links. Hover the target to see the map, including missing parts. For a misidentified handle, return to Animation, select the correct bone and choose **Puppet > Handle Bones** for that role, then **Use the Selected Bone**. That existing command changes the armature. Audition again to check the correction.

**Play Motion** and **Pause Motion** control only this preview. Drag the frame slider to pause and scrub. The speed slider changes playback alone. Toggle looping and choose between **With Travel** and **In Place**. The latter suppresses forward hip travel. **Save New Clip** writes a new clip for the selected rig under Assets/Animations without assigning it. The saved clip retains its native rate. **Cancel Audition** discards the preview and leaves previously saved assets alone.

The skeleton is a simplified pose view. It does not simulate final skinning, controllers, IK or physics. Optional unmapped parts are skipped. If a rig lacks required parts, correct it before saving.
