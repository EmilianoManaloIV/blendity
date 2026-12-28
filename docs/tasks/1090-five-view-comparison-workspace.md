# 1090 Five-view comparison workspace

- Status in review, previously approved for dispatch
- Authorization owner 1.2.5 plan, Hub brief 1090 on 439a18a3
- Requirements R-01 and R-07 through 1083 Live Link panel and commands. R-06 unchanged. Q-03 through Q-06 require portable tests, bounded drawing, no scene edits or undo records.
- Decisions ADR 0055, 0123, 0134. Existing UI and JSON facilities.
- Implementation 1090, joined PR by Hub

## Goal and scope
Inspect Blendity alongside Unity, Unreal, Godot and Blender with shared zoom, wipe and masked difference heat. Export capture metadata and inspect source to receiver diagnostics. Capture and metrics belong to 1089, compatibility to 1086 and host hooks to 1083. Preserve legacy peers and local overrides.

## Likely files
src/editor/ll125/ll125_compare_ui.{h,cpp}, tests/ll125/test_1090.cpp and changelog.d/1090-five-view-comparison-workspace.md.

## Acceptance criteria
1. Label absent, stale and mismatched evidence and omit scores even after a good comparison.
2. Show matched pixels in shared coordinates, honor masks and select both object identities.
3. Export machine-readable metadata, recover on fresh input and bound panel work independently of image size.

## Tests and checks to run
CPU fixture for five slots, mismatch, missing, recovery, zoom, wipe, heat and JSON. Hub runs blendity_tests --group ll125_1090 on joined Windows and Linux, editor narrow and wide, responsiveness and full CI.

## Risks and edge cases
Invalid dimensions, wrong profile, outdated revision and empty masks. Host must invalidate when applied state changes.

## Documentation to update
Round fragment and Hub evidence.

## Outcome
Local implementation on 439a18a3. The independent test engineer supplied four door fixtures and flagged RGB-only inputs. The independent reviewer caught an insufficient pan increment and clipped identities. Half-viewport steps, wrapped IDs and a distinct yellow silhouette marker passed repeat static review. Added linear foreground loss as a fifth case. Python arithmetic checked 4,935 normalized sample positions across 1x to 64x. py -3 tools/dev/changelog.py check passed. These checks do not execute native code.

Interfaces read at 1068 888ba177, 1086 0a14a824 and 1089 fe704b27. See samples/1090.md and returns/1090.md under C:/blab/p125. The 1083 window hook exists in its working tree. Current-generation frame delivery, invalidation, native fixtures, real captures, clipboard, responsiveness, platform builds and CI await Hub integration. No installed or published head.

## Joined UI sweep

Add contextual help to the collapsed and expanded comparison controls. Preserve keyboard behavior and run the HCI live sweep without exceptions.
