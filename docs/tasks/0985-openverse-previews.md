# 0985: Show Openverse image previews

- **Status:** in review
- **Authorization:** The owner reported missing or incorrect Openverse previews.
- **Requirements:** R-07, Q-03
- **Decisions:** Follow the existing 0869 Commons verification flow.

## Scope

Request a small preview from Wikimedia Commons for a supported CC0 PNG. Derive the thumbnail path from the validated original, keeping search separate from inspecting and importing the full image. Accept both observed spellings of the English CC0 deed. Distinguish a malformed catalog response from an empty page.

## Acceptance

Check a real public listing and thumbnail. Test a non-square image, an unavailable preview, a malformed listing, license rejection, and final verification against Commons. Use the bounded decoder and display path shared with Poly Haven. Preview failures must leave source links usable.
