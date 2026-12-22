# 0965: Blender compound metadata

- **Status:** in review
- **Authorization:** Owner approved rounds 0932–0970 on 2026-12-21 per Hub dispatch. Hub resumed joined verification and fixes on 2026-12-21.
- **Requirements:** R-01, Q-01, Q-03
- **Decisions:** ADR 0055, 0196 and task 0935 transport
- **Implementation:** Blender bridge task owner
- **PR:** Hub integration pending

## Goal
Keep generated collider data usable after saving and reopening a linked Blender file. Identify physics properties as metadata only.

## Scope
Receive negotiated v2 snapshots and retirements alongside existing legacy support. Exclude native simulation, export and sender changes.

## Likely files
Under bridges/blender, update blendity_livelink file load handler in `__init__.py`, discovery, stream and apply modules, add a Python receiver module and ac123_test.py.

## Acceptance criteria
1. Offer metadata mode and preserve complete glTF-local parts including rotations, hull winding, motion, material, trigger and filters. Reopen a transformed owner with identical metadata and no added simulation objects.
2. Replace one owner atomically. Ignore stale or repeated sequences, reject malformed and conflicting records, reset ordering on fresh sync and retain deletion counters within a stream.
3. Remove linked metadata on removal, unavailable or false presence. Keep unrelated children and owners. Legacy streams still work.
4. After opening a saved file in the same Blender process, the registered Live Link client must reconnect and remove restored metadata without accessing the previous scene. On joined e38af8a5 the reconnect calls restore_look on a removed Scene, raising ReferenceError. Release the previous applier after restoring the old scene in load_pre.

## Tests and checks to run
Run isolated Python replay and exercise a scratch save and reopen in factory background Blender. Exercise registered loopback reconnect before and after a file change. Hub owns native Live Link, editor and CI verification. No native geometry changes or stress sections.

## Risks and edge cases
Keep decimal IDs exact and owner transforms separate. Check mirrored scale, bad indices, duplicate parts, reconnect and delayed updates.

## Documentation to update
Bridge README and changelog.d/0965-blender.md.

## Outcome
Isolated Python replay and Blender 5.2.2 factory background save and reopen passed. Legacy smoke passed after restricting duplicate-key rejection to v2. Independent testing identified zero source and moving trigger-only sets, both now rejected. Review identified whitespace before the message type delaying the size check. Both compact and spaced prefixes now have tests. The joined e38af8a5 bridge failed the same-client reopen regression. With the file-load fix, Blender 5.2.2 passed that regression, a three-connection loopback session with a fixture server and the 70-message legacy smoke. Native sender verification remains with the Hub.
