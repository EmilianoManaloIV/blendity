# 0997 Verify advanced collider duplication

- **Status** In review
- **Authorization** Hub requested independent verification of a possible wrong-owner rejection after duplicating grouped objects.
- **Requirements** R-01, R-09
- **Decisions** ADR 0202 and ADR 0204

## Investigation

Scene::duplicate_many clones each component and creates a new GameObject ID. The cc2 record stores geometry identity and local part IDs, while decode_compound sets ownership from its caller. installed_compound supplies owner.id. There is no serialized source owner to rewrite. Existing task 0952 tests direct copies and installation separately.

## Acceptance and files

In tests/ac123/test_save.cpp, use a synthetic nested hierarchy and the normal Duplicate command. Verify that installation resolves each object to itself, keeps parts and exclusions, survives Undo, Redo and scene reopen, and rejects a stale copied mesh independently. Preserve existing product behavior. Add a changelog fragment. Hub owns runtime execution.
