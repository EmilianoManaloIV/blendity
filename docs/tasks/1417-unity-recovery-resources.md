# 1417: Recognize built-in Unity recovery resources and report concurrent blockers

- **Status:** in review
- **Authorization:** Hub 1.2.6, Unity recovery 1417
- **Decisions:** none
- **Implementation:** recovery1417
- **PR:** Hub integration pending

## Evidence and scope
Pairunity6 ran Unity 2022.3.22f1. Under D:/blab/rooms126 the normal
first.log:5383 and comparison first.log:5378 show owner 75 rejected by
Unused. Replay saw a dirty persistent Texture2D named Font Texture in
Library/unity default resources with HideAndDontSave. The replay does not
establish that it was the sole blocker.

Edit Unity Editor/LiveLinkRecovery.cs, tools/artist126/hub/paired/unity
probe and instructions, tests/artist126/pairunity, this spec and fragment.

## Acceptance
1. Recognize only known mesh-independent built-in leaf types, exact MonoScript
   and Texture2D, with the exact default path and flags. No trust by name,
   instance ID, folder prefix or hidden status alone. Reject unknown types,
   project and package data, missing metadata and other dirty persistent objects.
2. Preserve production short circuit, loaded and serialized references, local
   edits, scene and import protections, expiry and transaction guards. Never
   clear dirty flags or resume after a rejected guard.
3. Collect multiple blockers in the private Unused replay, with bounded output
   and omitted counts, keeping loaded objects and file findings visible.
   Keep diagnostic observations separate from the authoritative result.
4. Exercise actual scan code against positive and negative editor doubles,
   mixed blockers, output limits and dependencies. Run paired tests, recovery
   bundle checks, both Unity API reference compiles, fragment and diff checks.

No native runs, heavy builds, deployment or publication. Hub owns fresh native
recovery, restart and restore. Geometry stress unrelated.
