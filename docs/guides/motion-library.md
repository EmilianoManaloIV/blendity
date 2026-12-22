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

## Combine a walk and a gesture

Save both motions for the same character. Drag each clip from Project onto its own Sequencer track. Set **Object** on both bars to the same uniquely named humanoid. Leave the walk on its base track. To play a 30 Hz clip at its original pace in a 60 Hz sequence, set bar speed to 0.5.

Select the gesture bar, choose **Motion Layer** and pick **Upper Body**. This setting applies to all clip bars on the track. Put other characters on separate tracks. **Lower Body** affects legs and feet. **Custom Mask** lets you pick individual parts under **Custom Bones**. Both clips need all three Euler rotation axes for each affected bone. Unmatched bones, positions, scale, hips and root motion come from the base.

Set **Layer Weight** between zero and one. Enter **Fade In** and **Fade Out** in sequence frames. Override turns each selected bone toward the gesture. **Additive** applies its turn from the joint's rest pose to the current mix. Drag track names to order the layers. They run after the base in track order. **Mute** skips a layer. **Solo** keeps the base and only the soloed layers. **Base Track** clears the layer settings. Undo and Redo restore changes. Keep a separate copy for older editors, which ignore the mask settings.

Choose **Bake New Clip** on a layer to save the selected character's combined transform keys under Assets/Animations. Baking samples whole frames before IK and leaves the sequence and source assets alone. Use continuous transform channels from frame zero, Euler rotations, at most 1,800 sequence frames and at most 512 channels.
