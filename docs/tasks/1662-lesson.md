# 1662 Blockout Learn workflow coverage
- **Status:** in review
- **Authorization:** Owner requested remaining editor checks and fixes.
## Acceptance
Linux baseline audit1650/linux-all.log:9145 reports the old count. Check all ten actions and four questions in Materials, baking and export of a Blockout, retaining warnings and scene checks. Only tests/test_blockout.cpp and changelog.d/1662-lesson.md. No runtime changes.


## Combined checks
Full and Lite passed 154 assertions each across six filters in local-build/verification/audit1650. Independent source review approved with a possible slowdown resolving disconnected paths in Open Recent. The earlier test checked the bottom UV row against the top PNG colors. The correction verifies all four quadrants. Full was rebuilt with test_editor.cpp after the earlier filter selected zero tests. Linux evidence is split between linux1661-before-sampler-correction.log and linux1662.log. This is local verification. No PR.
