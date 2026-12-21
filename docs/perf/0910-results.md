# Blendity 1.2.2 verification record

## Comparison status

The [integration index](0880-index.md) uses provisional 1.2.1 revision 1f28e7e1. These are focused development checks. The release comparison, memory soak and final package rehearsal remain open. No speedup or release decision follows from a passing functional test.

| Filter | Group | Full Windows | Reduced Windows | Reduced Linux |
| --- | --- | ---: | ---: | ---: |
| 0883 | assets | 15 | 15 | 15 |
| 0884 | editor | 37 | 37 | pending |
| 0885 | hci | pending | 133 | pending |
| 0886: | editor | 16 | 16 | 16 |
| 0890 | modeling | 16 | 16 | pending |
| 0895 | gpu | 25 | 31 | pending |
| 0898 bake | lighting | 290 | 290 | 290 |
| 0902: | assets | 38 | 38 | pending |
| 0903 | editor | 29 | 29 | pending |
| 0905 | editor | 15 | 13 | pending |
| 091 | modeling | 834 | 834 | 834 |
| Push/Pull | modeling | 44 | 44 | 44 |

Numbers are passing assertions in the named candidate runs. Filters can overlap. On a scratch project, set BLENDITY_TEST_FILTER to the first column and run blendity_tests --group followed by the second column. Use a fresh preferences directory, project, cache and trash for each process. Windows used MSVC 14.51 and disabled LTCG for development. Reduced runs used BLENDITY_NO_LIBS. Linux ran under WSL. Early checks reused unchanged objects. Rerun with clean builds at the release revision.

## Direct face editing

In Edit Mode choose Face selection. The three operations work on polygon meshes.

- **Select Surface** follows a connected flat patch across triangle edges and material slots. It keeps the authored boundaries and leaves disconnected islands alone. Use Select Coplanar when you also want disconnected matching faces.
- **Offset Face** moves a full planar cap or free patch. Drag or enter a signed distance in local units. Confirm with Enter or click. Escape cancels. Adjust Last changes the distance. On a tapered solid each corner follows the intersection of the original wall planes. A move may be refused when a wall would collapse or another surface might intersect.
- **Delete and Heal** removes one convex cap with a ring of straight perpendicular quad walls on a closed solid. Select the top of a raised detail or the floor of a pocket. The restored patch stays selected. Split walls, tapered pockets and ambiguous repairs are unsupported.

## Rollback rehearsal

Before updating, keep a complete independent copy of the prior package including shared dependencies and bridges. Launch the prior version in scratch and capture a deterministic view. Apply the candidate to a separate working copy, smoke-test the application and receivers, restore the prior package, launch it again with the same fixture and capture the same view. Keep the original backup until the review is complete.

```text
py -3 -B tools/check_rollback_122.py prior-package restored-package prior.png restored.png
```

The checker compares relative file names and SHA-256 hashes, then decoded RGB pixels. Alpha and metadata are outside its comparison. Exit 0 requires a match. Exit 1 indicates failure. Only for the 960 × 540 Blockout fixture, append `--blockout` to classify differences in the four numeric cost fields. Exit 2 still requires human review of both images. Any changed file or any pixel outside those fields fails.

The prior 0865 rehearsal retained only 120 changed files in its saved subset. Reconstructing the original from the matching package cache and saved bridges gave 231 matching files. Of 518,400 pixels, 171 differed. Visual inspection located 40 in render time, 48 in frame time, 47 in shading time and 36 in the status bar. None were outside the numeric fields. The checker returned 2. This explains the earlier capture only. Repeat the complete sequence on the actual 1.2.2 candidate.
