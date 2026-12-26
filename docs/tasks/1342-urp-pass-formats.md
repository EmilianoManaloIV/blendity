# 1342: Validate URP display and linear pass formats

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5 [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) on 7feddffca.
- **Requirements:** R-05, R-06, R-10, Q-03, Q-05. ADR 0216 and ADR 0134.
- **Scope:** tools/ll125/visual/urp_evidence.py and test_urp.py. Offline validation only.

## Goal
Correct the 1338 collector's shared HDR format check against 1337 RenderProfiles.cs. The producer checks each descriptor against its render target and records only the linear format separately as targetFormat.

## Acceptance criteria
1. Ingest producer-shaped nested observations with display R8G8B8A8_SRGB or B8G8R8A8_SRGB and linear R32G32B32A32_SFloat matching targetFormat. Both stay blocked diagnostics without pair.json.
2. Reject swapped formats, HDR display, wrong transfer, reduced precision linear, and inconsistent or jointly downgraded targets even after resealing. Never write output on rejection.
3. Keep all colour, camera, hash, control and lock checks intact. No qualification credit.

## Verification
Focused Python CPU tests with synthetic receipts, independent testing then review, fragment and diff checks. Hub owns joined verification and native observations. No editor performance path.

## Outcome
Independent testing passed seven URP tests including 13 incompatible format combinations. Visual discovery passed all 31 CPU tests and the fragment check passed with 190 entries. Both sRGB layouts produced blocked diagnostics in synthetic replay. Hub still needs native confirmation of the formats and applied controls on the joined build.
