# 1512: Smart Combine intersections

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Smart Combine intersections as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for B6 is the behavior below. Dependencies include B4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/blockout_intersections.h and .cpp, tests/test_blockout_intersections.cpp and the fragment below, with shared registration coordinated by the hub.

## Acceptance criteria
1. Test keep, consolidate with two materials, remove, and doorway or arch per intersection. Preserve intentional partitions and preview ambiguous joins.
2. Preserve existing project data and unaffected behavior. Use B4 selection and grouping, existing editable Subtract pieces and ADR 0206 face materials. No new persistence.
3. Preview shared X/Z box room walls and default each to Keep. Mark unsupported or ambiguous contacts Keep-only. Revalidate before mutation. Refuse invalid opening dimensions, stale choices and duplicate application.
4. Use configurable width, head, offset and arch rise. Test separate contacts in one selection and inspect generated pieces and surface assignments. Hub owns editor controls, undo boundary, Learn and registration.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1512-b6-smart-combine-intersections.md

## Review repair
Finding 6 covers B4 production dispatch, bounded worker inputs and output, conservative shell bounds, indexed conflicts and stale result rejection. Retain the B4 and B6 fixtures and add an untimed blockout_join sweep.

## Outcome
Local candidate on 5e67f8624. See blockout_preview_intersections and blockout_smart_combine in src/scene/blockout_intersections.cpp. Translated box rooms support per-contact edits. Other transforms, competing contacts, overlapping interiors and obstructions default to manual review. Tests in tests_blockout_intersections include kernel builds and scene_raycast checks. The fragment audit passed with 471 fragments. Production dispatch uses the B4 worker and blockout wait. Joined native tests, stress and independent verification await the Hub.
