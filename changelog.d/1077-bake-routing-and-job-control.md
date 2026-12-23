## 2026-12-22 (round 1077): Live Link bake routing and job control

**Asked:** Recommend compatible lighting without starting expensive work on connection or losing a usable bake.

**Added (task 1077, ADRs 0106 and 0183)**
- The sender can preflight automatic, source, destination and lights-only requests per target. It reports a reason and passes through worker estimates.
- The job controller tracks progress, rejects obsolete callbacks and keeps the previous asset until a staged replacement succeeds.

**Checked:** Native group ll125_1077, editor integration and responsiveness measurements await Hub slots.

<!-- docs/ARCHITECTURE.md -->
after: | `Link::Impl::lightmaps`
| `ll125::plan_bake`, `ll125::BakeJob` | Sender route selection and staged replacement per target in `editor/ll125/ll125_routing.cpp` | ADRs 0106 and 0183 | task 1077 |
