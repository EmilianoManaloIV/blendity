# 0869: Choose an online material or image source

- **Status:** approved for dispatch
- **Authorization:** owner-approved studio pass assigned by Hub on 0af31dcc
- **Requirements:** R-04
- **Decisions:** ADR 0189 and ADR 0195
- **Implementation:** project implementer
- **PR:** Hub integration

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
Hub runs BLENDITY_TEST_FILTER=0869, affected online materials and editor groups on Windows and Linux, editor stress and CI per ADR 0134. Use disposable projects with fake provider replies. Any live trial is separate and opt-in.

## Risks and edge cases
Untrusted metadata, changing catalog format, provider limits, low RAM, redirected folders, interrupted transfers, repeated imports, narrow panels and disabled curl.

## Documentation to update
docs/guides/online-materials.md, changelog.d/0869-material-providers.md and ADR 0195.

## Outcome
Policy references in [ADR 0195](../decisions/0195-material-providers.md). Read-only metadata checks returned native PNG paths from [concrete_floor_01](https://api.polyhaven.com/files/concrete_floor_01), a numeric Commons page from [Openverse](https://api.openverse.org/v1/images/?q=wood&license=cc0&source=wikimedia&extension=png&page_size=6) and the matching original and CC0 license from [Commons](https://commons.wikimedia.org/w/api.php?action=query&format=json&formatversion=2&prop=imageinfo&iiprop=url%7Csize%7Cmime%7Cextmetadata&pageids=80111959). No live binary or user project was accessed. tests/test_online_materials.cpp uses offline fixtures. Pending independent verification and Hub execution.
