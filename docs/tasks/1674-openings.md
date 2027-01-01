# 1674 Preserve edited opening parts across Enabled
- **Status:** in review
- **Authorization:** Owner requested broader subsystem testing and repair of discovered issues. Local only.
## Reproduction and acceptance
In Modeling Tools create a styled door, edit leaf physics, disable and enable its Blockout Piece. The branch at blockout_editor.cpp near 3119 drops the leaf and copied parts when the plan list is temporarily empty. Retain and hide all owned styled parts during that interval. Restore the same IDs, names, modifications and active states. Include copied parts and previously inactive objects. Preserve deliberate style changes, leaf deletion and user detachment rules. Check existing original frame behavior and disabled save/reload.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | src/editor/blockout_editor.cpp, tests/test_blockout_leaf.cpp, tests/test_blockout_parts.cpp, changelog.d/1674-openings.md, this task |
| Test engineer | Same tests after implementation |
| Hub | Windows and Linux builds, editor controls |
| Reviewer | Read only |
Independent of 1673 sender changes. Exercise through editor events where possible. No model or dependency changes.

## Implementation
The existing Hidden flag on BlockoutLeaf records only parts switched off by the editor. Editor::blockout_sync_door retains all owned parts while the styled opening is disabled, tracks the hidden leaves for deletion and restores active parts. The ordinary slot rules still apply on re-enable. A detached part resumes its previous active state. ADRs 0136, 0149 and 0150 cover ownership and copies.

The 1674 tests exercise the Inspector checkbox and scene text reload with a customized Physics Door, editing a hidden leaf and disabling a window with an Array. The Hub owns execution and records results here.
Independent review approved 202B4FD8. Both Windows flavors passed 66 new and 843 related checks. Linux passed 1,271 including harness. See local-build/verification/audit1650/*-1674-1676.log and linux1674-joined.log. Disabled door persistence and disabled window arrays were exercised separately.
