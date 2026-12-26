# 1383 Unreal supplemental volume observations

- **Status** in review, authorized by Hub for [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)
- **Base** c1fbed510, 1.2.5. Q-03, ADR 0055 and 0203 unchanged.

## Scope

Only disposable UE5.8 volume probes, their offline tests and round records.
Preserve baseline scenes, Visit diagnostics, stair controls and gates. No
production edits, native launches or acceptance claims in this lane.

## Acceptance criteria

1. Stage a separate native handler with HubObserve and drive supplemental
   observations from live.py under the 1381 contract. Keep the Slate reentry
   guard and baseline output. Fail closed on missing or stale observations.
2. Retain native group, effect, member, owner and collision evidence keyed
   to actual checkpoints. Record connection state around requested disconnect
   and resync without treating path names or waits as handshake proof.
3. Exercise begun-play delegates with explicit local binding controls and
   retain real callback order and teardown. Distinguish sampled diagnostics,
   absent features and unobserved windows from proof of silence or gameplay.
4. Support disposable manual box, save and offline load controls. Preserve
   raw transforms and map identity. Never modify private captures.
5. Run focused Python CPU controls, document launch requirements and gaps,
   then independent test and review before one local commit. Hub owns UE
   compilation, simultaneous runs, offline reopen and joined verification.

## Launch and evidence

Use the 1381 supplement stage on a joined pin. Copy HubVolumeHandler.h
beside HubObserve.cpp and ue_volume.py beside live.py. Run stage_client on
the fresh Lobby plugin before hashing. Only this staged client logs sent
hellos and applied sync_end markers and omits vg in the legacy case.
Build UE 5.8 Development LobbyEditor under Hub lock. Keep AutoConnect=False,
a fresh project/user directory, isolated sender and VG_SUPPLEMENT=1.
Run the 1381 simultaneous cases including Mixed and Freight. Keep
unreal/*.raw, topic JSONL, ue-hello.jsonl, ue-sync.txt, ue-closed.txt,
state-unreal.txt, the project with saved mesh assets and logs. Close all
senders before launching a fresh offline editor with the same staged project,
VG_CASE=offline, VG_OFFLINE=1 and VG_FOLDER/VG_RUN still the wall folder.
Verify saved map hashes and distinct process IDs before reviewing 1386.

The runtime copies baked group fields into a separate begun-play world.
Its events cover that crossing only. Sync callbacks, member labels, legacy
action silence, real scope commits, environment consumers and pathfinding
remain open. Static copy can refuse a duplicate owner on refresh. Inspect
the saved geometry separately from the transient preview. No gameplay,
persistence or qualification credit until independently verified.

## CPU checks

The independent tests in tests/test_unreal_volumes1383.py cover staged
isolation, generation receipts, rejected stale inputs, callback windows,
collision gaps and offline map identity with a mocked Slate callback.
A fresh sandbox stage passed all five checks. Only the old launched stage
failed manifest replay on Unity ProjectVersion.txt. No archived files were
changed. The 1350 suite passed nine checks with the archived stall, and the
470b flat and eight stair traces passed replay. These results do not verify
the new native code. Camera blend samples measure a local component only.
