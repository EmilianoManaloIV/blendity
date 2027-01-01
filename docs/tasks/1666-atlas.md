# 1666 Atlas order during saved mesh recovery
- **Status:** in review
- **Authorization:** Owner requested decal stress, Live Link and VRChat verification.
## Acceptance
Exercise the 1665 saved 200-wall overflow scenario with an atlas-capable persistent client, valid UV2 and a new bake pending. Check no early atlas before recovery, all changed mesh outputs and LOD before the atlas, exactly one complete delivery and quiet idle. Preserve continuous test and saved snapshot separation. Use 1563 and 1665 fixtures. No unapproved live projects, uploads or publication.
## Ownership
Test engineer owns tests/test_link_history_session.cpp only. Hub owns changelog.d/1666-atlas.md, builds and documentation. Reviewer read only. Separate discovery for UI gaps has no file edits.

## Verification
Test fixture 1666 in tests/test_link_history_session.cpp checks decoded saved positions and UV2 after a later unsaved edit, delivery ordering and quiet idle. Full and Lite each passed 1,868 checks and Linux passed 3,073 in audit1650/linux1666.log. The independent reviewer accepted the revised fixture. This is a protocol recovery test. It does not demonstrate native engine lighting parity.
