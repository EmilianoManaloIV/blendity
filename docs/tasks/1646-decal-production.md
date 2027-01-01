# 1646-decal-production
- **Status:** in review
- **Authorization:** Owner requested remaining local decal stress, accessibility and VRChat verification. No PR or upload.
- **Decisions:** ADR 0251 and 0252
## Goal and acceptance
Production stress. Own stress/stress_decals.inc. Add real mixed interior, dense organic prop and posed animated stress workloads with unique and reused images. Measure updates, memory if feasible, saved sizes, verify actual coverage, removal, unchanged reuse and reopening. Keep existing rows.
## Dependencies and test
Independent files against 1642–45. Hub owns shared files, hardware, builds and deployment. Scratch projects only. Report actual results, repro steps and unresolved gaps.
## Evidence
stress/stress_decals.inc added an interior, a 65,536-face organic surface and a bending sleeve. All 13 workloads passed with zero repeat failures or unexpected changes. See audit1649/latest.md.
