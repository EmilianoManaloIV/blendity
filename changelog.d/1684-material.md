## 2026-12-31 (round 1684): Keep Unity material ownership stable

**Fixed** Unity can clear a redundant opaque Standard shader tag during validation. Live Link now uses the native tag before recording material ownership on both initial and bulk delivery. Empty texture slots are recorded as empty. A destroyed assigned texture still counts as an edit.

**Checked** Task 1684 covers one-way material delivery, subsequent bulk replacement, cutout and transparent tags, and local texture protection. See the task for Unity results.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Unity Live Link uses the native Standard opaque tag when recording material ownership.

<!-- docs/USABILITY.md -->
append:
| Unity could report a local material edit after validating a linked opaque surface. (round 1684) | Fixed | The material snapshot uses the native Standard tag and treats unused texture slots as empty. |
