## 2026-12-28 (round 1529): Offline Hub settings and lessons

**Asked:** Let artists set defaults and read examples before opening a project.

**Added (task 1529)**
- Settings saves new-project choices and independent texture and lightmap preferences locally. Each engine profile can inherit individual fields. A stale save leaves the newer choices intact.
- Learn offers room and lighting examples, the offline lesson library and a route to New Project.

**Checked:** Added Hub mouse-event tests for local settings, inheritance, competing saves, damaged records and Learn navigation. Joined execution awaits the Hub test slot.

<!-- README -->
after: - **The Learn tab** (F1)
- **Hub Settings and Learn** let you choose project defaults and read tutorials offline.

<!-- docs/USABILITY.md -->
after: | How to do things was spread over a long README
| Choosing defaults and reading lessons before starting a project (round 1529) | Open Settings for local profiles or Learn for guided examples. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/learn.cpp`, `lessons.cpp`
| `editor/hub_settings.cpp` | Local defaults and export profiles via project_settings::Store | User preferences folder | Settings and Learn pages (round 1529) |
