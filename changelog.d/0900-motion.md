## 2026-12-20 (round 900): Layered motion playback

**Asked:** Reduce repeated work while scrubbing, playing and baking layered character animation.

**Changed (task 0900)**
- Layers on the same armature now share its rest mapping for one sample. A bar without a crossfade writes channels directly to its destination.

**Checked:** Full Windows passed 5354 animation assertions. Joined benchmarks remain open.
