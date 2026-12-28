<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Godot sky shutdown isolation

These are diagnostic trials for the [1418 investigation](../textures1418/README.md). Run the CPU controls from the checkout with `py -B -m unittest discover -s tests/artist126/sky1443`. The module has no launch command. A scheduled Hub supervisor must own disposable projects, processes, GPU access and release.

The 901f live editor reported GL IDs 475/476 and 484/485, each charged 349,524 bytes. Its fresh connected editor reported one pair. Its offline log was quiet. All three passed room checks. These are separate questions about data and resource lifetime.

## Design

Use trial.plan() with seed 1443 for three blocks of twelve arms. Start one hidden graphical Godot 4.7.2 stable Compatibility editor per arm with fresh profile and project. Load only the observer plugin. Keep the stored trial.tscn digest fixed for the saved-room control. The other arms start with an empty Node3D. Only linked arms include the bridge.

| Arm | Scene sky size | Exit |
| --- | --- | --- |
| Blank editor | absent | direct |
| Native WorldEnvironment | color only, 128, 256 | direct |
| Native WorldEnvironment | 256 | detach |
| Saved 901f room without bridge | original 256 | direct |
| Production LinkClient | color only, 128, 256 | hold then quit |
| Production LinkClient | 256 | hold then detach |
| Production LinkClient reconnect | 256 then 256, 256 then 128 | save, hold and quit |

The linked input is a minimal loopback sender. After each Godot hello send the newline-delimited sync, world and sync_end from trial.snapshot(), then keep the socket open until client disconnect. A reconnect uses the same port and a replacement root. This isolates world application without replaying room geometry, textures or negotiated features. The production sender and complete room remain separate evidence.

The observer sets the diagnostic 128 size during application before returning to the frame loop. It records the actual size, scene and sky IDs, RID and world path. Sample after at least eight drawn frames. Check weak references at each sample, after hold and before quit. Detach arms drop the client and queue the scene children for deletion, then wait another eight drawn frames. This keeps the same editor root and does not simulate closing an entire project. The observer guards final save against nested ticks.

## Evidence

Preserve the per-arm plan, native PID and exit, log, received hellos, sent bytes, edited scene and report. Use trial.validate() with independent process and file observations. Apply the 1418 log reader to closed output. Keep unexpected output for review. A timeout, missing receipt, wrong hash or nonzero exit makes the sequence incomplete. Retain earlier observations.

Count adjacent equal-size IDs per process, including mixed sizes. Compare 349,524 and 87,380 bytes for 256 and 128 radiance maps. Preserve unmatched entries. The mixed reconnect distinguishes the retired and current skies. A size shift in the native arm would establish that the bridge is unnecessary for that signature. A blank-editor hit implicates a separate editor path. A linked-only signal needs follow-up reference tracing. Weak references show resource lifetime before shutdown, not GL deletion. A quiet log or a timing effect alone cannot establish a fix. If inconclusive, seek a separately approved labeled engine trace.
