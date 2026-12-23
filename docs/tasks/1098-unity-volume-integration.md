# 1098: Unity volume integration

- **Status:** in review, approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1098 on 439a18a3
- **Requirements:** R-05 and R-10 local camera effects, R-06 scene persistence, R-11 preserve lighting, Q-03–06 tests, bounded sampling and undoable local setup
- **Decisions:** ADR 0208–0210 and 1070 spatial sample
- **Implementation:** Unity receiver owner
- **PR:** Hub integration pending

## Goal
Let designers opt into locally chosen effects on overlapping VG1 rooms in a saved Unity scene.

## Scope
Support local audio and render weights plus reversible water, weather, navigation, additive scene and damage requests for project code. Preserve existing group bindings. Exclude automatic script discovery, remote asset names, lighting edits and pipeline installation.

## Likely files
Unity Editor/LiveLinkVolumes.cs, Runtime/VolumeAdapters.cs and VolumeChannels.cs, tools/ll125/tests/1098.

## Acceptance criteria
1. Sync, reconnect and reopening dispatch no new gameplay events. Only one enabled local mapping with the exact group, effect ID, purpose, v1, key and typed fields can activate.
2. Two overlapping rooms choose higher priority then smaller ID. Disabling a member exposes the remaining winner and leaving both restores local state. Missing targets, invalid mappings and unsupported purposes remain inert.
3. Persist and reopen offline twice with local mappings intact. Existing VG1 and unconfigured projects remain usable.

## Tests and checks to run
CPU fixture and Unity metadata check here. Hub runs isolated Unity player, existing volume suite, Mixed, Festival, Underwater and joined responsiveness checks.

## Risks and edge cases
Sleeping contacts, disabled members, optional rendering packages, local edits during overlap, interrupted installs and duplicate approvals.

## Documentation to update
changelog.d/1098-unity-volume-integration.md with setup and limitations.

## Outcome
PowerShell 7 tools/ll125/tests/1098/run.ps1 passed with CPU doubles for engine services. Independent testing covered approval, overlaps, cancellation, two simulated reopens, subjects and additive lifecycle. Review prompted catalog checks and indexed matching. api.ps1 found no combined-source errors against Unity 2022.3.22f1 and 6000.6.7f1. Actual editor and player execution remain pending Hub scheduling.

Use Persist Volume Groups, then Prepare Local Volume Adapters on the group component. Enable a prepared mapping after reviewing the typed fields. Assign group.view for water, environment or post_processing and group.listener for audio. Use a separate local rendering Volume or AudioSource per effect within a group. Assign Binding.actor for damage, navigation and streaming. Poll VolumeAdapters.Winner(rooms, purpose, subject, out strength) using the camera GameObject or actor root. Apply project-owned damage rates and navigation settings only while a winner exists, restoring local state on null. Actor occupancy follows the last physics step. For a dedicated build scene use one VolumeAdapters.AdditiveScene(localBuildIndex), poll Request(winner != null) and call Request(false) on teardown. Avoid concurrent external loading of that scene. Reordered serialized fields require fresh review.
