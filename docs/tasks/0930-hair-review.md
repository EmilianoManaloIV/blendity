# 0930: Hair rig and spring chain review

- **Status:** in review
- **Authorization:** owner requested fixing and testing confirmed hair defects on the draft branch
- **PR:** #549
- **Decisions:** ADR 0123
- **Requirements:** Q-03, Q-04, Q-06

## Acceptance

The unmodified editor at ed7a14eb failed seven of thirteen checks in four new tests. Keep manual spring additions and the found list consistent. Do not overwrite existing settings or apply stale rows across scenes. Place parented rigs at the world scalp and align bone tips under nonuniform scale. Bind vertices of unusable locks to the nearest viable strand while retaining refusal when no strands can be built. Preserve Undo, Play and menu interaction coverage. Require independent review and rerun physics on Windows and Linux.

## Outcome

The first four probes reproduced seven failures in thirteen checks against the original Windows editor objects. Applying a found list reset an explicitly added Soft chain. The list could also attach a spring to an unrelated object after New Scene reused the ID. A translated, stretched parent displaced the scalp and bone tip. Two singleton sectors lost all their weights when the head skin was replaced.

Review then exposed two more failures against the first revision. Undo left a strand marked as added and a nearly vertical strand lost a lateral displacement under 100x parent scale. Both now have regression checks. The final suite also reuses the previous ID for a bone.

Independent review cleared both paths. All 17 new checks passed. The complete physics group passed 8,128 checks on full Windows and 334 each on reduced Windows and reduced Linux (WSL), using incremental release builds. New and Open share the list reset. The scene replacement probe exercises New. Sparse coverage checks weights with a single viable strand. It does not distinguish ties between multiple strands.
