# 0869: Choose an online material or image source

- **Status:** in review
- **Authorization:** owner-approved studio pass assigned by Hub on 0af31dcc
- **Requirements:** R-04
- **Decisions:** ADR 0189 and ADR 0195
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Search a named provider deliberately. Save Poly Haven PBR materials and separately identified Commons images only with source evidence.

## Scope
Keep ambientCG intact. Add credited Poly Haven textures and Openverse discovery of Wikimedia CC0 PNGs. Exclude arbitrary image hosts, scraping, automatic downloads and automatic scene assignment.

## Likely files
- src/editor/online_materials.cpp and online_materials.h
- tests/test_online_materials.cpp and docs/guides/online-materials.md

## Acceptance criteria
1. Changing provider or opening the pane issues no request. Searches use bounded API calls with a named user agent and stop on throttling.
2. Require exact trusted map paths and Commons page, original URL, type and CC0 metadata. Uncertain entries allow source inspection only.
3. Persist provenance with offline files. Image results remain separate from material assets. Cancel, failed requests and changed metadata leave no partial import.

## Tests and checks to run
- Exercise the real Source Page button from a simulated Poly Haven result. Locate the recorded label, verify the tooltip and drive pointer press and release. Check the destination before the OS launch boundary. No live website or provider request.
- Run the coverage map with --check --widget-baseline (ADR 0166). Keep the scanner unchanged. Retire only the three stale baseline labels Preview, Save... and Stop after their render toolbar moved to computed cells. Check that Source Page and Write Files have named UI witnesses and that standalone strict checks still flag the remaining gaps.
- Hub runs BLENDITY_TEST_FILTER=0869, affected online materials and editor groups on Windows and Linux, editor stress and CI per ADR 0134. Use disposable projects with fake provider replies. Any live trial is separate and opt-in.

## Risks and edge cases
Untrusted metadata, changing catalog format, provider limits, low RAM, redirected folders, interrupted transfers, repeated imports, narrow panels and disabled curl.

## Documentation to update
docs/guides/online-materials.md, changelog.d/0869-material-providers.md and ADR 0195.

## Outcome
Policy references in [ADR 0195](../decisions/0195-material-providers.md). Read-only metadata checks returned native PNG paths from [concrete_floor_01](https://api.polyhaven.com/files/concrete_floor_01), a numeric Commons page from [Openverse](https://api.openverse.org/v1/images/?q=wood&license=cc0&source=wikimedia&extension=png&page_size=6) and the matching original and CC0 license from [Commons](https://commons.wikimedia.org/w/api.php?action=query&format=json&formatversion=2&prop=imageinfo&iiprop=url%7Csize%7Cmime%7Cextmetadata&pageids=80111959). No live binary or user project was accessed. tests/test_online_materials.cpp uses offline fixtures. Pending independent verification and Hub execution.

### Widget audit on the 7f4c6417 candidate with this correction

`py -3 -B tools/test_coverage_map.py --check --widget-baseline` passed with 400 required routes, none empty, 220 widget labels and 169 tracked gaps across 4,286 indexed tests. It found one named test each for Source Page and Write Files. The separate `--check --widgets` run returned 1 for the remaining gaps as expected. The scanner is unchanged. Preview, Stop and Save... now use computed cells in [the Render panel](../../src/editor/panels.cpp). Their departure from the literal-rectangle inventory is an enumeration change. The [0863 HCI fixture](../../tests/test_hci.cpp) checks these buttons separately. Native reruns remain pending.
