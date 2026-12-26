# 1182: Material translation

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 027 belongs to material.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** [0055](../decisions/0055-live-link.md) retains the existing wire. [0212](../decisions/0212-ll125-identity.md) governs binding ownership. [0123](../decisions/0123-changelog-fragments.md) governs the fragment.
- **Implementation:** material worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Map color, metallic, roughness, normal, emission, opacity and packed channels. Import a known sample and compare the shader inputs.

## Scope

Plan 027 covers material translation. Coordinate with 009 Image inspection, 025 Slot identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/material`, `tests/artist126/material`, `stress/artist126/material`, `tools/artist126/material_checks`. Use only the relevant subset.

## Acceptance criteria

1. Map color, metallic, roughness, normal, emission, opacity and packed channels. Import a known sample and compare the shader inputs.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1182-material-translation.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Focused verification

Use src/editor/artist126/material/a126_material_shader.h and tests/artist126/material/a126_material_shader.cpp. Translate linear factors and packed ORM, validate normals, alpha and emission. Test known texels and invalid inputs. Run the focused C++17 group. Hub owns shared registration and joined editor checks.
## Implementation and evidence

- `valid_surface_source` checks the negotiated descriptor's material fields before encoding. The Hub owns the `Link::Impl::send_surfaces` include and call site. The current slot key, texture references and wire revision carry through.
- `translate_shader` evaluates a linear sample using the existing renderer's factor rules. Packed RGB carries occlusion, roughness and metallic in order. Authored separate masks take precedence over the packed roughness and metallic channels. Invalid factors or texels leave the working shader inputs intact.
- Windows Clang 21.1.6, C++17, optimized standalone driver, `tests/artist126/material/a126_material_shader.cpp`. All 39 checks passed across three cases. The sample pins RGB, HDR emission, alpha and cutoff, tangent normal, ORM and smoothness. It also checks missing samples and rejection.
- The image inspection contract is available in the image workstream. Joining bitmap inspection at the producer's decode or delivery boundary, applying these inputs in native receivers, and running real imported-sample and rendered matrix checks remain pending. No receiver or joined Windows/Linux editor run in this focused check.

Independent test engineers extended the focused suite. The combined Windows Clang C++17 group passed 232 checks with default flags and with -O1 -ffast-math. The Hub integration request includes the shared-file patch. Joined platform and native receiver checks remain open. See the material handoff for reviewed revisions, changes requested and evidence.
