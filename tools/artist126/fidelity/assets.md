<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Two-scene asset safety capture v1

~~~sh
python -B tools/artist126/fidelity/assets.py capture.json
python -B tools/artist126/fidelity/assets.py --candidate FULL_GIT_SHA capture.json
python -B tools/artist126/fidelity/assets.py --fixture > synthetic.json
~~~

Run from the repository root. The checker reads only the capture and exits
nonzero on missing, malformed or contradictory evidence. The deterministic
`--fixture` output and importable `fixture()` support checker tests. Use
`--candidate` to require native evidence for the exact lowercase 40-character
Git SHA. Native logs and file inventories remain necessary for independent
verification. The checker cannot authenticate capture provenance.

## Envelope and row

The envelope has integer `version` 1, `kind` (`native` or `synthetic`),
`fixture` (`two-scenes`), `candidate` and `rows`. Each row has `mode`
(`independent` or `simultaneous`), `engine` (`unity`, `unreal`, `godot`,
`blender`), `scenario`, `session`, `receiver_session`, `receiver_version`,
`build` (SHA-256), `evidence` (unique native evidence locator), `scope`,
`policy` and `phases`.

Run each scenario once per engine in each mode. Use a unique sender session for
each independent row, and a common sender session for the four simultaneous
rows. Keep all four connected except for the intentional disconnection.
Replay from the same baseline inside a simultaneous run before each
receiver-local operation. Simultaneous rows agree on the source inventory,
revisions and branch at every phase, project and scene/owner IDs. Use a separate stable
destination ID for each receiver and retain the native connection log.

`scope` records stable `project`, `destination`, `branch`, `scenes` (roles
`hall` and `room`), and `owners` (`door`, `stairs`, and `floor` for the
branch addition). Values are original IDs. Keep the same IDs throughout the
run, including when a scene is closed or a native object is absent.

## Snapshot fields

Collect `before`, the intervening phases in the table, `after` when the
outcome settles, and `reopen` after saving, restarting and resyncing. Re-read
affected files, native metadata and bindings in each phase.

| Field | Observation |
| --- | --- |
| `identity` | Observed `project`, `destination`, `scenes` and `owners` |
| `branch`, `receiver_branch` | Checked-out source branch and last applied receiver branch |
| `revision`, `queued` | Source revision and sorted outstanding staircase work revisions |
| `source` | Fixture-relative source path to SHA-256 map. Start with `hall/door`, `room/ceiling` and `room/stairs`. In `legacy` add `room/placeholder`. |
| `objects` | Native inventory keyed by fixture role. Start with `door`, `stairs`, `lod`, `helper`, `collider`, `volume` and `local-child`. Each has `native_id`, `metadata` SHA-256 and sorted `bindings` of observed catalog asset IDs. |
| `link` | `linked` or `unlinked` staircase state |
| `assets` | Catalog and file inventory keyed by fixture role |
| `utc`, `retention_days` | Integer UTC seconds and actual project setting (null for default) |
| `connection`, `open_scenes`, `inventory` | `connected`, `offline` or `paused`, sorted IDs of actually open scenes, and `complete`, `partial` or `unavailable` |
| `signal`, `decision` | Event and actual policy command on `after`, or null for no command. Phases without a listed event record `complete-inventory`. |
| `local_event` | Native removal event ID from removal onward in the policy and offline cases, zero elsewhere |
| `work_revision` | Stale staircase work revision on `late`, zero elsewhere |
| `branch_ticket` | Barrier epoch from branch pause onward, zero elsewhere |
| `sync_approval` | Explicit Sync action ID on successful branch `after`, null elsewhere |
| `delta` | Observed picker lists of `additions`, `changes` and `deletions` on `preview`, null elsewhere |

Each asset has stable `id`, `origin` and `native_id`, portable `path` and
`original_path`, `root` (`content` or `recovery`), file `sha256`, native
`metadata` SHA-256, `ownership` (`generated`, `local` or `unknown`), `users`
as observed pairs of scene and owner IDs, and integer `recovered_at` (zero
in content). Hash actual native metadata, for example Unity GUID and importer
settings, Unreal package and asset identity, Godot resource UID and import
settings, or Blender datablock identity and linked or packed metadata. Keep
digest inputs alongside the capture and omit only volatile capture details
and fields measured separately.

Bind shared `oak` to both hall/door and room/stairs. Include `local` and
`ceiling` bound to the hall door, unreferenced unknown `legacy`, and generated
`stairs-mesh` used by the staircase in deletion cases. Use an unused staircase
mesh for the Recovery baselines and failed-cleanup cases. The checker compares
all native bindings with the catalog and rejects references to supposedly unused Recovery files. It also checks scene and owner bindings, including the hall/door's shared texture
after removing room/stairs. Re-open persisted files for the saved inventory
in the closed scene and offline cases.

## Scenarios

| Scenario | Intervening phase / signal | Expected outcome |
| --- | --- | --- |
| `protected-restore`, `protected-unlink` | `removed` / `local-removal` | Use `protected` with `restore` or `unlink`. Restore the receiver inventory or leave only the affected receiver unlinked. |
| `two-way-confirm`, `two-way-decline` | `removed` / `local-removal` | Use `two_way` with `confirm` or `decline`. Confirm retires the source staircase and owned objects. Decline preserves source and assets. |
| `automatic-restore` | `removed` / `local-removal` | Use `restore` with `automatic-restore`. Restore the receiver without reverse removal. |
| `source-delete`, `source-undo` | `retired` / `source-removal`, `late` / `stale-work` | Retire owned staircase parts and queued work. Preserve the unrelated child and hall reference. Recover the unused mesh with bytes and metadata intact. Undo restores path, inventory and references at a newer revision. |
| `closed-scene` | `closed` / `scene-closed` | Close room and capture the partial state. Preserve saved files and objects. |
| `partial-sync` | `partial` / `partial-inventory` | Keep files and objects intact. |
| `offline-delete` | `offline` / `offline-removal`, `reconnecting` / `partial-inventory` | Preserve source and assets, then `restore` on complete sync under `protected`. |
| `branch-sync` | `paused` / `checkout`, `preview` / `branch-diff` | Keep the receiver inventory stable while its queue drains. Observe adding floor, editing ceiling and removing stairs. Apply the exact diff only after explicit Sync. Keep prior branch asset files in content because the checkout alone supplies no independent cleanup authority. |
| `branch-rollback` | `paused` / `checkout`, `failed` / `failed-checkout` | Exercise checkout failure before source write. Verify original inventories on rollback. |
| `legacy` | `scan` / `complete-inventory` | Replace an owned blank `placeholder` (empty byte SHA-256) bound to stairs with `room/placeholder`. Preserve unknown and local files and native metadata. |
| `duplicate-name`, `duplicate-id` | `scan` / `complete-inventory` for name, `scan` / `ambiguous-ownership` for ID | Include `shadow` with the staircase filename in another directory or its native engine ID. Keep both files intact. |
| `engine-rename` | `renamed` / `native-rename` | Keep both uses, original identity and bytes after changing the actual native path. |
| `cleanup-permission`, `cleanup-interrupted` | `attempt` / `permission-denied` or `interrupted` | Attempt cleanup of the unused mesh. Preserve original path, bytes and metadata. |
| `restore`, `restore-conflict` | `attempt` / `restore-request` or `path-conflict` | Restore the unused recovered mesh to its original path and bind it. For conflict, add a local `conflict` file at that path and preserve both files. |
| `expiry-default`, `expiry-custom` | `boundary` / `retention-tick` | Check one second before and exactly at the cutoff. Use seven days by default and a different positive setting for custom. Remove only the eligible Recovery mesh. |
| `expiry-reference`, `expiry-edit` | `boundary` / `retention-tick`, `guard` / `reference-added` or `asset-edited` | Establish a real hall door reference or edited bytes immediately before cutoff. Keep the referenced or edited file through expiry and reopening. |

Use `protected` and null decision unless the scenario specifies otherwise.
The inventory checker cannot establish that a claimed prompt, denied move or
late packet happened. Verify those events against native logs. Record blocked
or unsupported operations in the Hub verification record.
