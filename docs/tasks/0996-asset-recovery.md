# 0996 Asset recovery and moved references

Status: In review after implementation authorized by Hub, 1.2.3 follow-up.
Trace: R-04, C-04. Existing asset and Undo contracts. No file format or architecture change.

## Goal
Prevent scene fallback materials from replacing a recovered or unreadable file. Let Assets > Refresh pick up native material repairs and replacements without discarding local edits. Preserve references on Project moves.

## Scope and checks
- Use a temporary project to exercise scene reload, missing and invalid native files, restored and replaced files, repeated refresh, locally edited assets and genuine missing-file reconstruction.
- Preserve shared material identity and Undo copies for the refreshed version. Check duplicate scene instances or prefab references use the same recovered asset.
- Check moved folders update axis material and toon texture paths, including detached history, without matching sibling prefixes.
- Do not edit foreign package files, silently overwrite restored files with fallback values or discard dirty native edits during refresh. No automatic folder watcher or general merge of concurrent edits.

## Verification and risks
Targeted asset regression through test_assets, isolated syntax and changelog checks, Hub joined execution. Verify unchanged refresh is idempotent and does not rewrite files. Explicit refresh may read loaded native materials on demand. Keep recovered local edits available through Materials > Duplicate as Asset.

## Outcome
Added five asset tests including ordinary model reimport over an unsupported material. A missing file is created exclusively. A session-local content hash detects external changes before ordinary saves, which retain the existing non-atomic writer. This is not a concurrent editing protocol. Hub joined execution remains pending.

## Numeric recovery follow-up

A native file containing Roughness junk passes field matching and converts the value to zero. Verify against the real reader. Reject malformed or nonfinite numeric components before replacing a native material. Preserve existing generic scene parsing, unknown-field tolerance and correctly encoded assets. Exercise direct loading, refresh, and a valid repair after rejection.

The isolated reader at 753ebcf1 accepted malformed roughness and replaced 0.25 with 0. The corrected reader passed the new direct regression and 15 probes including an old minimal file and a full material round trip. The probe used real material and scene IO code, with unrelated curve, ramp and layer hooks stubbed to abort. Hub owns the joined editor Refresh check.

## Windows regression follow-up

Four checks failed on the joined full build at 753ebcf1. Exercise a recognized FBX reimport folder, check the retained file separately from the local material, use a primitive absent from the default scene to observe Undo, and enable the serialized lilToon block when testing moved maps. Check persisted paths and shared material identity independently.
