# 0918: First paint frame evidence

- **Status:** in review
- **Authorization:** 1.2.2 task 0892, measure first visible dab and committed result separately
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Goal

The full sculpt_paint run at 1d3f836c saw coverage change on all 41 stroke frames but could not sample the initial preview. A diagnostic at 9ff21732 found a busy uncached surface on hover and press. Creating the Paint layer changed the hash on press. The prior check sampled a texture captured before hover and could miss a replacement.

## Scope and checks

Preserve the immediate stroke and add an independent warm run with bounded setup separate from the measured press. Inspect the cached scene picture over the target after hover and immediately after press. Require both paint coverage and a visible change towards the brush colour. Never count a missing image or a later frame as a successful press. Keep release and cache checks separate. No editor, image thresholds in existing tests or scheduling changes. Review stress/stress_survey.inc independently. Run the quick and full sculpt_paint surveys and a negative control with a neutral brush. Report skips explicitly.

## Outcome

The previous probe sampled a texture before the hover frame. On the 100k-face fixture it had no baseline because an asynchronous evaluation was running. The first press also created a Paint layer and changed the surface hash. Requiring the original pointer to change could not tell whether a dab reached the screen.

The revised probe uses the two progress calls around MouseDown after hover. It checks a 9 by 9 patch of the cached scene below the brush, before overlays. The entire patch must belong to the target on both frames, coverage must rise, and at least five pixels must gain more than three levels of red minus blue. Missing CPU scene images are unmeasured. The measured frame excludes the observer. Release timing includes waiting for a fresh, idle surface. These observations do not measure monitor presentation.

Independent review confirmed the scene format, frame selection, separate surfaces and release check. In a quick control with a neutral brush, both routes rejected the press. With the red brush, both detected the press after the [mip fix](0919-paint-mips.md). See [the full comparison](../perf/0910-results.md#live-paint-feedback).
