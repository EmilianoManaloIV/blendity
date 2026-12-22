## 2026-12-20 (round 858): Rig and timeline context

**Asked:** Identify what a pose or timing edit will affect, and explain unavailable animation tools.

**Changed (task 0858, ADRs 0045 and 0191)**
- Rigging and Avatar identify the rig and selected bone by name and scene number. Animation and Sequencer show the frame and playback state above their track lists. Hover there for the full target.
- Walk Cycle, Footsteps and clip physics controls explain missing inputs. Assistants turned off in Preferences stay hidden.
- Zooming a clip no longer changes the ticks on the sequence ruler.

**Checked:** Task 0858 lists the new animation cases and remaining verification.

<!-- README -->
after: - **The Learn tab**
- **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.

<!-- docs/USABILITY.md -->
after: | Nothing could be animated.
| Same-named bones and two timelines made edit targets ambiguous. | Rigging and Avatar identify the selected bone by scene number. Each timeline names its own frame and target. Clip zoom leaves the sequence ruler aligned with its lanes (task 0858). |
