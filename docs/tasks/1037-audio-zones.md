# 1037: Audio zones

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Bind ambience, bus, wet level, reverb and transitions to a listener. Provide project-local references, audition and explicit unsupported status.

## Scope

Own Audio zones within Gameplay and effects. Start inputs from 1012. Additional acceptance inputs from 1017, 1018. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/audio.h
- src/scene/vg124/audio.cpp
- src/scene/audio.cpp
- tests/vg124/test_1037.cpp
- docs/tasks/1037-audio-zones.md
- changelog.d/1037-audio-zones.md

## Acceptance criteria

1. Switch listeners, cross a doorway and exit to baseline. No duplicate loops, volume spikes or global bus mutations. Missing sounds remain unbound.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Gameplay and effects acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and focused fixtures

Use the public mix_audio_zones contract published to 1020 and 1053. Resolve the first enabled audio profile per group through 1012 and accept only 1017 listener targets with supplied union depths. Use 1018 spatial weight and deterministic priority compositing, sample ramps for temporal transitions, one persistent cursor per local clip key and isolated stereo output for audition and playback. Buses are local read-only gains. Wet processing uses a bounded local stereo impulse response, reporting unsupported formats. No path loading from profile data. Switching or cancelling drops the previous output state.

Test synthetic stereo clips at known rates across overlapping groups, a doorway, a switch and exit. Check peak limits, cursor continuity, bus isolation, dry and wet output, stale and disabled assets, invalid fields, unsupported formats and empty scenes. Shared Play and device checks belong to Hub. Independent test and review roles follow implementation.

## Mixer contract

A group selects its first enabled audio profile in authored order. The active listener supplies union depths in metres. Priority orders overlapping layers, with the smaller group ID first on ties. Each layer consumes its share of the remaining mix using the common spatial blend weight and a sample-wise fade envelope. Explicit fade settings, including zero, override the group transition. The mixer advances one resampled stereo loop per local clip key and returns isolated zone samples and gains at the end of each block.

The project supplies decoded clips, read-only bus scalars from zero to one and optional stereo impulse responses by clip key. A positive reverb fraction requires a finite impulse of up to 1,024 frames at the output rate. Per-channel normalization bounds the wet output. Absent local resources report Unbound and unsupported formats or one-shot requests report Unsupported. The listener switch clears loop and reverb state. A departure from a still-valid group follows its exit fade. Removing or invalidating a binding retires it in the next block. A runtime listener Cancel retires the layer immediately if no current depth remains. Audio status covers groups sampled for this listener and groups with active fade-outs. Idle outside groups are skipped.

## Review and verification

Independent test engineering added nine cases in tests/vg124/test_1037.cpp. Independent code review approved the revised candidate after cancellation handling and indexed candidate selection were added. One small profile vector copy remains per active resolution. The mixer scans group and profile lists for relevant IDs once per non-idle block.

Windows Clang C++17 focused harness passed 238 checks with the actual model, profile catalog, blend implementation and the two listener filter functions extracted from 1017 query.cpp. Linking the whole query module in isolation required Blockout convex hull support. The scene and audition adapters passed syntax checking against 1020 headers. The Hub owns full Windows/Linux groups vg124_1037 and editor, continuous Play and local project binding hooks, preview controls and audio-device verification. These joined checks remain pending.
