# 1657 Successful saves in Open Recent
- **Status:** in review
- **Authorization:** Owner mouse-first workflow testing and fixes.
## Reproduction and scope
Save As GalleryDome then DomeBaked. File > Open Recent displayed neither, although Open Scene listed both. Add successful saves to the existing deduplicated list in src/editor/editor.cpp. Confirm the async destination appears first in tests/test_lighting.cpp after 1656 and the original is still available. Failed saves must not add an entry. No changes to autosave, shared copies or the recent list limit.

Windows Full and Lite focused acceptance passed (175 checks each across 1653-1657, local-build/verification/audit1650). Independent review cleared findings. Linux and desktop follow-up tracked in 1650.
