## 2026-12-04 (round 711): Reuse the LightTree split prefix

**Asked:** Reduce CPU lighting rebuild time during a dense Rendered Camera Preview rig drag.

**Changed (task 0711, ADR 0121)**

- Carry the existing ascending left-bucket fold from one split to the next. Preserve the right-bucket order, split score and first-winner tie rule.

**Checked:** GCC and both MSVC Release flavors matched all eight direct tree and sampling fixtures. The fixed Camera capture matched 22 visible checkpoints and eight moves. Ordinary Linux F12 and Bake exports matched the baseline and passed the emitter and tree sensitivity controls. Both Linux builds passed 9,951 lighting, 40,721 render and 4,440 editor checks. Quick editor-render and responsiveness completed, with the same six previously over-budget operations in both arms. The dependency-free and optional Windows builds passed all named lighting, render and editor checks. In the two mirrored CPU Camera timing orders, the candidate saved 133–172 ms across seven steady frame bodies. Each move still missed the 144 FPS deadline.

<!-- docs/PERFORMANCE.md -->
append:
## Round 711 LightTree split prefix

With two CPU cores, 8 GiB and zero swap, Rendered Camera Preview's seven steady rig-drag frame bodies were 5.2–6.7% faster on the 14,988-emitter fixture. LightTree rebuild time fell by 137–154 ms in total across the seven moves. All seven frames still missed a 144 FPS deadline. Fixed-sample visual output matched exactly.
