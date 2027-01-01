## 2026-12-31 (round 1644): Decal placement and accessible controls

**Asked** Let an artist choose how to handle incompatible surfaces and use the decal tools by keyboard.

**Added** The UV decal Inspector offers Preview fallback, Pause placement and Skip incompatible. The preview outlines affected faces and lists target names. Approve fallback applies a wrapped mesh. Retargeting clears approval. The `decal policy` and `decal approve` commands match the Inspector.

**Fixed** Enter places the image at the scene pointer. Escape cancels. The Inspector image picker accepts keyboard focus and returns it after dismissal. Decal Channels and Decal Advanced remain reachable in Essentials. An outlined placement guide stays visible across light and dark surfaces.

**Checked** The focused tests cover image-plane and asset-menu placement, UV repair, fallback approval, focus return and saved settings. The task notes identify the remaining desktop and application checks.

<!-- README -->
append:
Place an image with a click or Enter, choose a UV compatibility policy per decal and review a wrapped fallback before applying it.

<!-- docs/USABILITY.md -->
append:
| Decal placement and image fields | Fixed | Reach the image list with Tab and Enter, cancel with Escape and review incompatible UV surfaces in the Inspector. |
