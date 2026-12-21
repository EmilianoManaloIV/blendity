# 0865 Release Blendity 1.2.1

- **Status:** in progress
- **Authorization:** owner-approved 1.2.1 engineering breakdown
- **Requirements:** R-07, R-09, Q-03
- **Decisions:** ADR 0123, ADR 0169 and ADRs 0191 through 0200
- **Implementation:** Hub, with independent verification
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548) includes [#547](https://github.com/EmilianoManaloIV/blendity/pull/547).

## Goal
Publish one verified set of programs, bridges, installers, guides and checksums after owner review.

## Scope
Update Learn, captures, the manual, guide links, ADR index and privacy and AI disclosures. Record format limits, feature availability, installation steps and recovery. Preserve the 1.2.0 release. Keep paused reviews separate from verified outcomes.

## Acceptance criteria
1. Account for the approved work in 0846 through 0879 and record review gaps. Confirm 0863 display checks, 0864 comparisons and 0872 final stress receipts on the integrated candidate.
2. Check the fragments before folding once. Check links and render both manuals from final sources. Check installer contents, version metadata, executable launch, bridge replays and rollback on each supported system. Require clean release builds.
3. Verify the reviewed PR revision, passing hosted checks and owner merge. Only tag the verified main revision with VERSION 1.2.1. Let release.yml publish. Verify every published checksum, both manuals, installers, bridges and latest download links.
4. Keep table columns readable in both generated PDF manuals. Wrap long source references, regenerate the affected tables and inspect the rendered pages without losing links or changing reference text.
5. Give all four updated bridges version 1.2.1 in their manifests and client reports. Check both Unity archive forms and the three ZIPs against their sources. Preserve the wire protocol, existing capabilities and legacy clients. Leave the application VERSION and release tag for the final release step.

## Tests and checks to run
Use tools/dev/changelog.py check and fold --dry-run before the write-up. Recheck the hosted workflows, artifacts and installed version against the same commit. Reproduce failures before attributing them to this pass.

## Risks and edge cases
An older executable, unavailable engine license or partial test run can give misleading results. Keep build revisions, test environment and skipped checks with each result.

## Documentation to update
docs/MANUAL.md, docs/PRIVACY.md, docs/AI_DISCLOSURE.md, docs/decisions/README.md, guides, README, changelog and handoff.

## Outcome
Pending. The latest verified release name is v1.2.0. The integration branch remains a development build.

## Package and manual preflight

At 6c4812fb all four bridges had changed since v1.2.0 but [the packager](../../tools/package_bridges.py) still produced five filenames bearing 1.2.0. Blender, Godot and Unreal still advertised 1.1. The new bridge manifests and client reports use 1.2.1. The Live Link protocol stays at version 1. The Unity legacy-client fixture still checks that an older bridge can identify itself.

- Run [the package tests](../../tools/test_package_bridges.py) with `python tools/test_package_bridges.py`. Both checks passed. Two separate Windows packaging runs produced matching hashes for each ZIP, the Unity tarball and the Unity asset package. The tests compared every entry to its source, including GUIDs, metadata and the Unreal replay fixture.
- The standalone Unreal protocol reader consumed 70 recorded messages. It and the Blender Python, Godot 4.7.2 and standalone Unity C# discovery helpers all generated client messages with the new version offline. Windows logs and packages are under `C:/blab/hub-pack-0865`. These checks do not cover live connections or installation.
- Rebuilt both draft manuals with the saved figures from 6c4812fb after adding line breaks to long source references. The Architecture book has 70 pages and the User Guide has 81. The six observed collisions cleared. All 185 citations and 1,744 internal links resolved. External link syntax was checked offline. Nonfatal line-width warnings remain. See `~/books0865.K9RAVt/fixed` on the Ubuntu verification host.
- Recompiled the changed Live Link test against the existing object banks. The editor and Live Link groups passed 6,020 checks on full Windows, 5,994 on reduced Windows and 6,013 on reduced Ubuntu. The Windows receipts are in `C:/blab/hub-pack-0865/{full,lite}/groups.log` and the Ubuntu receipt is in `~/pack0865.S57X7l/groups.log`. The optional external-engine test still needs a live receiver.
- A reduced Ubuntu 26.04 WSL tarball with the updated bridges passed the extracted executable probe and headless launch in a new project. All 144 packaged files retained their hashes. See `~/package0865.YFD0D1/summary.md`. The application still identifies itself as a local 1.2.0 build. AppImage, full release libraries, installation and rollback remain open.

## Integrated verification

The Windows and Linux checks below used a3ec6f29. They precede the fixes to Inspector caching, keyboard focus and narrow layouts. A row counts assertions for that filter, including conditional checks available on that build. A passing row does not establish complete platform support.

| Task and filter | Windows with libraries | Windows reduced | Linux reduced |
| --- | ---: | ---: | ---: |
| 0856 material links | 134 | 134 | 134 |
| 0860 destinations | 60 | 60 | 60 |
| 0863 interaction | 253 | 253 | 247 of 253 |
| 0868 engine contracts | 43 | 43 | 43 |
| 0870 native sizes | 44 | 44 | 44 |
| 0873 emission | 49 | 46 | 46 |
| 0874 reflections | 66 | 66 | 66 |
| 0876 body recovery | 436 | 64 | 64 |
| 0878 audition | 34 | 34 | 34 |
| 0879 layers | 193 | 193 | 193 |

Both Windows sweeps recorded 2,212 screens over twelve configurations and zero findings. The Linux sweep completed 2,200 screens. Its export contained 36 clipped captions, 202 shortened captions and 2,142 undersized handles. The six failed assertions were the three axis scrub targets in both themes at 1024 by 640 and scale 1.5. See [the display audit](0863-studio-verification.md).

The broader Windows runs reported four failures each in 131,937 and 124,116 checks respectively. The Inspector cleared a just-rendered image on unrelated edits, affecting two console redraws and the Low quality split-view shadow case. The remaining fixture expected a keyboard shortcut from a button after focus had moved to a numeric field. At d78d0ee7, the reduced Windows build passed 61 Auto Collider, 81 render cache and 24 split-view checks. The focus fixture was corrected separately.

[Blender interchange](0867-model-interchange.md) and [bridge replay](0868-engine-compatibility.md) record independent receiver checks and their limits. The two Unity Editor versions lacked a usable headless license. No external live session is implied by replay.

Both draft manuals compiled with twelve captured screenshots before the version fold. The architecture draft has 70 pages and the user guide has 81. The release requires a new render and package verification after the fold. The 23 Studio tool tests, 235-verb command inventory and 38-fragment dry run passed. The owner merges the reviewed work before release tagging.

### Candidate retest

The combined layout and Inspector fixes at 60c8cff6 passed 513 display checks, 631 focus and layout checks, 59 checks for 0851, 87 for 0854, 81 render-cache checks and 24 split-view checks on each of the three builds. The 0871 cases passed 97 checks on full Windows and 61 on each reduced build. The [sweep results](0863-studio-verification.md) include the Linux follow-up.

The final widget and GPU test changes at 44891412 rebuilt the material provider and all three affected test sources. The assets and editor groups passed 9,692 checks on Windows with libraries, 9,623 on reduced Windows and 9,647 on Ubuntu. The separate 0860, 0869 and 0870 filters passed 60, 24 and 44 checks per build. The [hardware notes](0874-reflections.md) cover the card-specific fixture. The unchanged widget baseline audit passed with 400 required entries and no empty entries. Of 220 statically recognized controls, 169 remain without label-driven evidence.

### Broader regression suites

At 60c8cff6 the full-library Windows build passed 135,464 checks and the reduced build passed 126,945. Ubuntu reported 126,973 checks and four failed assertions in one spring-bone test. That topic is on hold by owner request. It remains an open failure. No assertion or suite was disabled. The remaining groups, including collaboration, passed. The 44891412 delta and its verification are listed above.

The group selection was render, hci, physics, editor, livelink, collaboration, modeling, lighting, assets, animation, input, sketch, blockout, blockout_modifiers and board. The earlier [PR #547](https://github.com/EmilianoManaloIV/blendity/pull/547) passed 23 hosted checks at 408c3976. Those results cover only the earlier stack.

At c2619574, draft #548 passed 19 hosted checks. [Linux shard 5](https://github.com/EmilianoManaloIV/blendity/actions/runs/50635028835/job/156246848783) and [sanitizer shard 5](https://github.com/EmilianoManaloIV/blendity/actions/runs/50635028835/job/156254006050) reported the same four deferred assertions. Both aggregate jobs also failed. The test remains enabled. The [stress survey](../perf/0872-studio.md) records coverage and remaining acceptance gaps separately.
