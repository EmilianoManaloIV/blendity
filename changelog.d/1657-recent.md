## 2026-12-31 (round 1657): Open Recent after Save As

**Fixed** A successful scene save now places its destination at the top of Open Recent. A failed save leaves the list intact.
**Checked** Desktop Save As reproduced missing entries for GalleryDome and DomeBaked. The lighting regression covers asynchronous saves and an invalid destination.

<!-- README -->
append:
File > Open Recent includes successful Save As destinations.

<!-- docs/USABILITY.md -->
append:
| Save As destinations missing from Open Recent | Fixed | Successful scene saves refresh the list. Failed writes leave it unchanged. |
