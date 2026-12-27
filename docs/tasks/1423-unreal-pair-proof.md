# 1423: Bind Unreal saved mesh refresh to the validated pair

- **Status:** in review
- **Authorization:** Hub 1423 following review1422 in the pending 125/126 merge
- **Requirements:** R-06, Q-03
- **Decisions:** Existing 1408 saved-copy authority and 126 project binding
- **Implementation:** Unreal saved proof with independent testing and review
- **PR:** Hub integration pending

## Goal

Prevent a same-scene, same-owner preview from another branch or project from refreshing a saved copy after an applier replacement.

## Scope

Only Unreal saved proof and regression controls, this spec and fragment. Leave edits unstaged. No edits to sender, pairing protocol, or merge index.

## Likely files

- BlendityLinkApplier.h/.cpp, LinkRefreshIdentity.h and LinkStaticAssets.cpp under the Unreal receiver
- Unreal receiver tests and tools/ll125/tests/1408
- changelog.d/1423-unreal-pair-proof.md

## Acceptance criteria

1. Capture the validated full project, branch and scene for paired copies. Fail closed on invalid or unbound pairing. Legacy proofs stay separate.
2. Preserve same-pair reconnect and original weak actor, revision, mesh, compound, placement and local edit checks. Refuse cross-scope refresh before writing packages and revalidate after save callbacks before mutation or proof creation.
3. Exercise the still-loaded saved owner case, same-scene project and branch changes, legacy transitions and reconnect. Refusal must leave the binding untouched.

## Tests and checks to run

Focused C++17 identity and Unreal Python controls, staged blob comparison and whitespace checks. Hub retains native editor tests. No added stress workload.

## Risks and edge cases

Scene tokens survive a branch change. Connection tokens change on legitimate reconnect. Save callbacks can change the active binding. Keep weak proof lifetime and existing unpaired copy behavior.

## Documentation to update

Round fragment and handoff.

## Outcome

Independent testing passed the portable identity controls. All 66 focused Python controls passed. A CPU harness bound the new editor fixture session and pair and decoded both GLBs. Independent static review approved. Native compilation, the disposable SavedPair1423 level round trip and a real save callback remain Hub checks. Working changes left unstaged per assignment.
