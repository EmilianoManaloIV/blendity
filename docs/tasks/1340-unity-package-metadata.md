# 1340 Unity package metadata for the 1.2.6 receiver

Approved scope covers 033–040 and the Unity bridge on draft PR #556. All three hosted bridge jobs stopped at the deterministic Unity metadata check on 896c18df8.

Regenerate only mismatching Unity sidecars using the existing package generator. Preserve all identities shipped in 1.2.5 and all importer settings. Three new editor-only scripts have unreferenced identifiers in the first draft. Use the deterministic identifiers for those new paths after checking for existing references. Do not edit the generator, receiver behavior or unrelated files.

## Verification
Compare against the previous tree for GUID stability and non-whitespace changes. Require the package check to pass, a second generation to be a no-op and hosted verification to rerun. Generated empty YAML values follow the existing generator whitespace convention.

Independent testing confirmed 54 unique GUIDs, seven new paths and no references to the three draft identifiers. Independent review approved. Local generation and validation passed. Hosted checks pending.
