# 1161: Settings

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 006 belongs to settings.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0223, scoped artist settings.
- **Implementation:** settings worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Define defaults and overrides for projects, repositories, workspaces, materials and objects. Reload and reset one override without losing others.

## Scope

Plan 006 covers settings. Hub owns Editor callers. Implement read_artist_settings and save_artist_settings in src/core/project_files.h and .cpp per expanded ownership. Test missing, corrupt, stale and oversized sidecars, real disk reload and one independent reset using scratch directories. Never rewrite an older project just by opening it. Serialize competing writes with a nonblocking OS guard across the byte comparison and publication. A second writer with the same prior value and a different change must fail. Implement a126_settings_store.h/.cpp and tests/artist126/settings/a126_settings_store.cpp. Verify value copies for cancellation, explicit equal overrides, identity isolation, malformed and unsupported input, deterministic reload and legacy empty payload. Use bounded single-line encoding in Blendity.settings beside the project manifest and Blendity.local.settings beside local preferences, even when directories coincide. Add trailing bool local = false to both project_files helpers. Reject mixed local/project entries in one store. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/settings`, `tests/artist126/settings`, `stress/artist126/settings`, `tools/artist126/settings_checks`. Use only the relevant subset.

## Acceptance criteria

1. Define defaults and overrides for projects, repositories, workspaces, materials and objects. Reload and reset one override without losing others.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1161-settings.md with the relevant guide changes under ADR 0123.

## Contract

### Contract consumers for plan 006, version 1, rounds 010 021 028 036 039 041 058 061 073 081 085 096
Include "editor/artist126/settings/a126_settings_store.h". Namespace bl::artist126::settings. Use Store for each project and Store(true) for local repository and workspace choices. The instance rejects all scopes from the other persistence boundary. Use stable persistent IDs and pass only an opaque local account ID. API fixture
```cpp
Store s;
s.set(Scope::Project,"","lighting","engine");
s.set(Scope::Object,"wall","lighting","hybrid");
Store t;
bool ok = t.load(s.save());
t.reset(Scope::Object,"wall","lighting");
auto value = t.get(Scope::Object,"wall","lighting"); // std::string "engine"
```
set/reset/load return bool, invalid input fails atomically. Empty payload means older data and clears the instance. save returns a deterministic v1 line with a boundary marker and required end marker. The encoded payload is capped at 4 MiB, IDs at 4096 bytes, values at 64 KiB and account IDs at 256 bytes. Project IDs are empty and other IDs are nonempty. get returns an empty string for invalid queries. has_override reports whether a choice was explicitly set, including one equal to its inherited value. reset succeeds for valid queries with no override. First choice is default.
- Project deletion protected/two_way/restore, retention_days 7 (nonnegative decimal), lighting hybrid/blendity/engine, bake_timing smart/automatic/manual, performance balanced/maximum/efficient/custom, placement blockout/free/editor
- Object lighting inherits project, preview simplified/last/full, stairs automatic/ramp/steps/hybrid/mesh, collision adaptive/continuous/manual
- Material unsupported automatic/ask/editable
- Texture resolution auto, original or positive decimal edge, format auto/png/jpeg/exr, compression auto or 0..100
- Repository commit all/project/feature, account empty by default (opaque local account ID only)
- Workspace mode simple/advanced, layout empty by default (opaque serialized layout)
Hub binds editor persistence. Preserve rejected nonempty payloads at that boundary so a newer or damaged record can still be recovered.

## Outcome

The settings store was implemented over base 727fe12adfed8370659e21271e9b94654251219c. The focused Windows Clang 21.1.6 runner executed test_a126_settings (3 tests, 74 checks, zero failures). A scratch project_files fixture passed 13 checks covering save, reopen, selective reset, stale-write rejection and preservation of an unrelated object. The fragment check passed with all shared-document anchors resolving.

Independent tests in tests/artist126/settings/a126_settings_store.cpp cover all 18 defaults and disk reload, damaged sidecars, stale writes and legacy scene preservation. Windows Clang ran six cases with 258 checks and zero failures. MSVC /std:c++17 /permissive- /Zs accepted both production translation units. No geometry stress applies. Independent code-reviewer approved tree 091f368d7a61800721f67d7ce57b7c942b927ada after the three findings below were resolved. Only this outcome entry changed after approval. Hub owns joined Windows and Linux editor checks, consumer bindings and workflow matrix evidence.

Review follow-up uses distinct sidecars and an OS-held writer guard across comparison and publication. Focused Windows Clang syntax check of src/core/project_files.cpp passed. Independent Windows Clang rerun passed all eight cases and 331 checks, including eight competing-writer trials and the shared-directory regression. Three scratch trials with four independent Windows processes each also produced exactly one winner with matching disk bytes. The Hub patch reports unavailable settings on rejected input and passed Clang syntax checks. POSIX locking still needs joined platform verification.
