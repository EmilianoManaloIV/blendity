# 0843: Online materials

- **Status:** in review
- **Authorization:** owner request via Hub for royalty-free internet texture previews and downloads
- **Requirements:** R-04
- **Decisions:** ADR 0189
- **Implementation:** assigned online materials task
- **PR:** pending Hub integration

## Goal
Find CC0 textures, inspect thumbnails, save reusable local materials and assign through Materials.

## Scope
Opt-in ambientCG keyword search and paged previews, explicit 1K download, supported PNG maps and provenance. Excludes accounts, paid assets and other package formats.

## Likely files
src/editor/online_materials.*, material_window.cpp, editor.h, tests/test_online_materials.cpp and guide.

## Acceptance criteria
1. Opening the browser makes no request. Search retrieves a bounded page and previews on a worker.
2. Save imports only known maps and creates a project material plus license and source. Assignment remains explicit and undoable.
3. Invalid replies and unsafe paths fail without overwriting existing assets.

## Tests and checks to run
Offline parser and project fixtures, real search and Apply smoke, editor group on Windows and Linux, editor stress and CI via Hub.

## Risks and edge cases
Unavailable network, redirects, malformed or oversized files, stale project, canceled jobs and duplicate imports.

## Documentation to update
Guide, Learn via Hub, fragment and decision index via Hub.

## Outcome
Pending joined verification.
The public [API v3](https://docs.ambientcg.com/api/v3/) and [asset search](https://docs.ambientcg.com/api/v3/assets/) document HTTPS GET and optional credentials for supporter benefits. This integration uses the public endpoints only. The [license](https://docs.ambientcg.com/license/) covers preview renders and downloads.

A read-only curl and Python format probe returned six wood results with public 1K PNG links and checked the first thumbnail, the 302 destination, ZIP entries and PNG chunk checksums and inflation. Wood099 uses 1024 by 512 maps. An initial square-only check failed and the corrected long-edge check passed Color, NormalGL and Roughness. Ground054 had square 1024 maps. These checks exercised the provider format independently of the C++ worker. No editor builds or launches in this lane.

Hub verification should run the Online materials (0843) filter, then search for wood in a scratch project, download Wood099, inspect Source.txt and the map bindings, assign to a UV mesh, undo, and reopen the local material offline.

Joined verification. Both Windows variants passed 28 offline catalog checks after the test archive included its central index. A separate opt-in Windows editor run with BLENDITY_TEST_AMBIENTCG=download clicked Online, Search and Download and selected ambientCG_Sign027A. Its scratch project contained Color, NormalGL, Roughness, Metalness, Source.txt and the material. Review added guards against concurrent version-control writes and against switching selection on a canceled save. The live test stops at selection. Assignment and a fresh-process reopen of this downloaded sample were not exercised.
