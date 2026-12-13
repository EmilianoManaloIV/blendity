# 0158: Apply a held rig gizmo before the Play pose step

- **Status:** accepted for implementation under owner-approved task 0658
- **Date:** 2026-12-02
- **Requirements:** R-13, Q-04, Q-07
- **Builds on:** ADR 0025 and ADR 0126.

## Context

Play currently updates the scene, solves constraints and steps springs before any dock draws. Scene interaction updates the gizmo during drawing and the post-tool constraint solve in ADR 0126 explicitly excludes Play. The fixed-clock task 0658 probe measured every Play IK move one frame behind its current target, with a 31.913 mm maximum difference. The detached Scene view also receives its queued window input after the main view draws.

## Decision

For an already-owned rig gizmo in Play, prepare its held movement from the interaction window's frame input and current viewport before the common simulation tail. Keep scene update and locomotion before applying the held movement. Apply the resulting transform once, solve the frame's constraints once and advance springs once before either window renders the pose. The ordinary Scene input path keeps hit-testing, press, release and cancellation ownership. It consumes the movement already prepared for that frame without writing it again. If viewport or ownership changes, resolve those changes before generating a movement for the new frame. The active window supplies the projection and snapping rules. A detached owner drains native events received during frame pacing. The ending movement uses the release coordinates and modifiers. Involuntary Win32 capture loss cancels the tracked held buttons.

This changes the Play path described in ADR 0126. Edit-mode solve, Play Stop restoration and the non-interacting simulation order remain as specified there.

## Consequences

The primary and detached views can draw a single current pose with the same spring state. Moving the input phase earlier requires explicit handoff between window input and drawing. A per-view late re-solve would risk inconsistent view snapshots or a second physics advance. Tests must pin frame ordering and input ownership as well as the speed of each drawn frame.
