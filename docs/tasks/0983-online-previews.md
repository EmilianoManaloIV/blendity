# 0983: Online material and image previews

- **Status:** in review
- **Authorization:** Owner reports of broken Poly Haven and Openverse previews assigned through Hub
- **Requirements:** R-04
- **Decisions:** ADR 0189 and 0195
- **Implementation:** project implementer

## Goal
Show available previews on both providers. The existing cards reserve their picture area for text and never draw pixels.

## Scope
In src/editor/online_materials.cpp and its header, repair the catalog grid, independent source and inspection actions, page changes and refresh state. The provider rounds own fetching and normalizing thumbnails. Leave downloading, licensing, assignment and writes unchanged.

## Acceptance criteria
1. Show a complete 128-square sample on each provider card, clipped to its grid, with a clear fallback for missing or incomplete pixels. Keep the title, source and inspection or download actions separate and readable.
2. Keep inspection and size choices bound to the correct item. Retain explicit source and license checks, including link-only results.
3. Reset scroll on successful search/page or provider change. A canceled or failed request must leave the prior results, query and page usable. A successful empty search clears old results.

## Tests and checks to run
Add offline tests in tests/test_online_materials.cpp for preview rendering, controls, clipping and page replacement. Run fragment, whitespace and isolated syntax checks. Hub owns joined online materials, editor and stress checks.

## Risks and edge cases
Narrow and scrolled docks, duplicate titles, slow requests, canceled inspections and stale selection after navigation.

## Documentation to update
Add changelog.d/0983-online-previews.md including the usability note. Correct the old text-only description in docs/guides/online-materials.md.

## Outcome
WSL g++ C++17 syntax checks passed for src/editor/online_materials.cpp and tests/test_online_materials.cpp. The fragment and whitespace checks passed. Joined execution, provider integration, review and CI are pending with the Hub.
