# 0933: Dimensioned Auto Colliders fixtures

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 on 2026-12-21 (Hub dispatch.md). Approved for dispatch on 2e7fbd1a. No prerequisite task.
- **Requirements:** R-01, R-02, R-03, R-08 and Q-01 in docs/requirements.md.
- **Decisions:** ADR 0196 applies. Fixture units, padding and tolerance follow the Hub reconciliation and 0932 v2.2. No new product format.
- **Implementation:** project implementer for generation and checks, independent reviewer for geometry and expected answers.
- **PR:** none. Draft #550 supplies reference context only.

## Goal

Give designers and testers one reproducible building to walk through and small scenes that explain individual failures. Let consumers identify a filled opening, missing barrier or impossible route without trusting the fitter to supply the answer.

## Scope

- In scope are synthetic, redistributable source meshes, independent reference volumes, movement constraints, repeatable mutations and a portable checker. Supply individual cases and the composed building.
- Exclude fitting, runtime controllers, registration, editor features, engine adapters, benchmarks and release work. Keep 1.2.2 verification isolated.
- Sources at 2e7fbd1a1bdaf3dc6fedb045d6b3fabfd695d345 include AGENTS.md (workflow and testing), docs/handoff/README.md (1.2.2 status), docs/handoff/METHOD.md (parallel verification), docs/tasks/TEMPLATE.md and docs/decisions/0196-compound-colliders.md (local parts, total height, transforms and refusal). See tests/test_physics.cpp under 0871 for connected doorway coverage and 0901 for the radius 0.2 m, height 1.8 m Play probe and ballistic stair hops. Neither defines walking success. Planning inputs are C:/blab/p123/plan.md and tasks.csv, row 0933 and consumer rows 0967–0968.

## Likely files

- Source and independent checks in tools/ac123/fixtures.py using the Python standard library.
- tests/fixtures/ac123/ contains README.md, independent tests and source expectations. Generate manifest.json, meshes.json and expectations.json outside the checkout per Hub dispatch. Store repeated geometry once with an instance table.
- docs/tasks/0933-fixtures.md and changelog.d/0933-fixtures.md after dispatch. Registration belongs to 0966.

### Reference conventions

Use right-handed local XYZ in integer millimetres, Y up, travel toward +Z. Convert once to metres at consumption. Coordinates below use (x,y,z), or (x,z) on the support surface. Each standalone flat route gets a separate 100 thick floor at y=0 extending 1000 beyond all geometry and endpoints in plan. Exclude this support from the fit. For valid solids use closed outward-wound boundaries with shared internal faces removed for each connected solid.

Use a vertical capsule of radius 300 and total height 1800 with horizontal safety margin 20 per side, overhead reserve 20 and allowed floor contact. Default step limit 200 and slope limit 30 degrees. Use obstacle padding p of 0 and 10 per exposed side, holding the walking support fixed. Report raw separation and reserved clearance separately. For symmetric doors the signed width surplus is W − 640 − 2p. Positive means clear, zero means contact at the reserve boundary (caution), negative means blocked under this profile. A margin failure alone need not stop an uninflated player. Record actual penetration separately. Use 0.001 mm predicate tolerance and 1 mm distance reporting tolerance only, preserving integer equality as a separate label. Apply padding once in fitting. Keep unresolved contact unknown.

For every case publish distinct required-empty and required-solid regions plus ordered routes with start, end, support, expected classification, limiting feature and reason. Use the analytic interiors below, inset 25 from material boundaries for protected empty cores, and erode each material by 5 for solid cores (2 for the thin wall). Retain exact boundary measurements independently. Never shrink the route to fit the core. Visual voids have no traversal requirement. Check full segments including bends, caps and intervening obstacles, in both directions. A missing or indeterminate answer cannot satisfy a known clear or blocked case.

### Dimensioned case register

Dimensions below define fixture v1. Unless specified, use p=0. Each row defines material and the complementary cavity to preserve. Generate named positive and negative paths separately.

| ID | Source, required solid and void | Expected paths and witnesses |
|---|---|---|
| door | Wall x ±1500, y 0–3000, z ±100. Remove centered full-depth opening from floor to 2100. For each p generate W = 640 + 2p plus offsets −1, 0, +1. Also run W=650 at both paddings. | From z −1200 to 1200 at x=0 expect blocked, caution, clear respectively. W=650 changes from +10 to −10 surplus. At x=1000 hit jamb. Keep lintel at (0,2500,0). Add W=580 for physical obstruction. |
| tunnel | Outer x ±1400, y 0–2600, z 0–6000. Bore x ±550 up to 2100. In low variant lower ceiling to 1750 only at z 2960–3040. | Center from z −800 to 6800 clears ordinary bore and hits low beam midway despite clear endpoints. At x=1000 hit sidewall. |
| arch | Door wall with opening x ±600 to spring line y=1600, topped by upper semicircle radius 600. Use 24 equal inscribed chords rounded to nearest mm, ties away from zero. | Door center path clears. At x=350 hit pier. Preserve empty (0,2100,0) and solid (550,2000,0). Check chords against ideal arc within 3 mm including rounding. |
| furniture | Table top x ±900, z ±500, y 740–800. Four 100 square legs centered at (±820,±420), floor to 740. | Keep underside empty around (0,400,0), legs and top solid. Center crossing z ±1300 blocked by top for adult, clear for height 600 radius 150. Adult bypass x=1400 clears. |
| stair | Width 1600 centered on x=0. Eight filled treads of run 400 starting z=0 with tops y=180i for i=1…8. Upper landing z 3200–4400 at 1440. Lower approach z −1200–0 at 0. | Center z −800 to 4000 requires eight legal step transitions and supported landing, with empty headroom above each tread. Raise all tops and upper landing by 60 for a 240 first rise that exceeds limit. Check support at each tread midpoint independently of controller motion. |
| ramp | Same width and approaches as stair. Filled wedge from (z,y)=(0,0) to (3200,1440), upper landing as above. Steep variant ends at 2240 with matching landing. | Same center route follows surface. Grade 0.45 passes and 0.70 exceeds slope policy. Preserve space above and solid below incline. Use tangent capsule contact along incline and around crest, never bury the lower cap at the nominal surface height. |
| thin-wall | Slab x ±1800, y 0–2600, z ±6. Cut through window x ±500, y 950–1750. | Center crossing z ±1000 blocked by sill. Preserve visual void (0,1300,0), solid (0,500,0) and clear bypass x=2300. Include a single open sheet at z=0 separately with unknown interior. |
| cave | Outer x ±2400, y 0–3200, z 0–6000. Subtract passage with sections at z=0, 2000, 4000, 6000 centered x=0, 900, −900, 0. Relative (x,y) polygon (−800,0),(800,0),(800,1700),(500,2300),(0,2500),(−500,2300),(−800,1700). Join corresponding edges linearly. | Follow section centers from (0,−800) to (0,6800) via all four centers. Clear even on steepest lateral turn (800/√1.81 > 590 lateral normal clearance). Straight x=0 hits rock at z=2000. Preserve roof and both bends. |
| prop | Extrude L footprint (0,0),(1600,0),(1600,400),(400,400),(400,1600),(0,1600) to y=1200. Rotate about origin with plan matrix rows (0.8,−0.6),(0.6,0.8). Repeat with local x reflection before rotation. | Transform routes and witnesses once. From (1000,2400) to (1000,1000) enter empty notch, continuing to (1000,−600) hits crossbar. Keep (200,600,1000) solid. |
| building-100 | Use the assembly below once and on a 10 × 10 grid with translation (16000c,0,20000r), r,c=0…9. Key by 10r+c and local feature. | Repeat all building expectations per instance. Widen only instance 37 from 650 to 900. At p=10 only its center door changes to clear. Preserve all other instance records. |

For the single building use a floor x ±6000, z −2000–13000, top 0, thickness 100. Place door W=650 at z=0 and arch at z=3000. Place four tables at x=±3000 and z=1200,4400. Start stairs at (0,6000) and ramp at (3000,6000) in plan. Join upper landings with a filled platform x 800–2200, z 9200–10400, top 1440. Walk (0,−1200) through both openings to (0,10000), cross to (3000,10000), descend to (3000,5500). At p=0 require clear with legal steps. At p=10 stop at the initial door until widened. Include the table center obstruction as a separate branch. Give the arch pier a stable manual-lock target independent of the edited door.

### Reproduction and independence

Use schema ac123-fixtures/v1. Publish case ID, variant, units, axes, indexed vertices and triangles, owner transforms, support IDs, profile, padding, seeds, reference region formulas and witnesses, paths, expected states and reasons, and SHA-256 per input and answer file. Sort by stable ID, UTF-8 LF, canonical integer JSON with rational transform coefficients, no timestamps or absolute paths. Keep answers hand-authored separately from mesh construction. Use independent section equations and segment distances to check the mesh against them. Never refresh answers from generated triangles, fitted parts, engine results or baseline output.

Use fixed seed 1230933 for triangle order and 1230934 for instance visit order. Reset per variant, use unsigned 32-bit state updated by (1664525 × state + 1013904223) mod 2^32 before each draw. Shuffle descending from n−1 to 1, swapping i with state mod (i+1). Keep canonical and shuffled variants and identical semantic answers. Index identity never depends on visitation order.

## Acceptance criteria

1. Two clean generations with different working directories produce byte-identical inventories and hashes on Windows and Linux. Reject unknown versions, duplicate IDs, missing answers, nonfinite coordinates, invalid indices and corrupt hashes. Verify all ten families and 100 distinct building transforms.
2. Independently check every named solid, void, support and route against the dimensions above. Include per-feature failures with measured signed distances. Require the six threshold rows and the shared-width padding reversal. Distinguish geometry, movement policy and runtime evidence.
3. Prove sensitivity by filling the window, deleting a leg, replacing the L by its bounds and omitting the tunnel beam in separate bad candidates. Require respectively excess fill, missing solid, lost notch and false clear. Fail a route checker that only tests endpoints or a crown ray. Insert a sill across the ordinary bore at z 1490–1510, y 0–800 and require a signed failure in both directions. A 100 mm square connector at the landing center must fail even when its center stays solid.
4. Include separate open, zero-area triangle, nested closed shell (2000 cube surrounding concentric 1000 cavity), and 1/1000 and 1000 scale prop variants. Preserve exact rational scales and scale probes with geometry. Require cavity preservation for supported hollow solids or explicit unsupported status. Invalid topology carries no inferred clear verdict.
5. Verify shuffled and canonical expectations agree. For the edit pair compare all 99 untouched instances and the locked feature in 37. Existing affected unit and stress checks must show no regressions.

## Tests and checks to run

Use Python generator options --generate with a scratch destination, --check against the generated inventory and canonical regeneration and --self-test for negative controls. Run from the tree on Windows and Linux. Have an independent tester reconstruct threshold arithmetic, cave clearance and building transforms from this spec. Record paths, hashes, counts and failures.

Coordinate with 0966 for fixture discovery. Run affected BLENDITY_TEST_FILTER groups 0871, 0901 and editor separately, then registered fixture consumers in full and dependency-free configurations. Use the full local suite if scope cannot be bounded and full CI under ADR 0134. Compare stress --only editor and curved separately for problem and overlap counts through the hub. Record unavailable Jolt or receiver runs as unverified.

## Risks and edge cases

Padding on both jambs doubles width loss. Quantized transforms, mirrored winding, unsupported hollow meshes and step contact can obscure the cause of a disagreement. Keep local measurements alongside transformed observations. A physical crossing with insufficient reserve still fails the design requirement. Avoid storing 100 copies of the same mesh.

## Documentation to update

Document reproduction, units, mutation IDs, expected classifications and limitations in the fixture README and task outcome. Add the scoped changelog fragment per ADR 0123. No direct shared documentation edits.

### Consumer handoff

Send reviewed commit, schema, hashes, one door reproduction, manifest, checker results and limitations directly to consumers and the hub for its dependency index. Pin revisions and rerun affected checks after any answer or contract change.

- 0932 and 0945–0946 reconcile conventions and boundary labels. 0934 can pin an early immutable input subset for matched comparisons without waiting for all consumers.
- 0936–0944 and 0958 receive local geometry, protected regions, transformations and bad candidates. 0947–0952 and 0954–0959 receive instance order, manual target and edit pair.
- 0953 and 0960–0965 receive profile, support, transforms and routes for independent runtime or metadata comparisons. 0966 receives discovery paths.
- 0967 receives the complete replay and negative controls. 0968 receives matched single and repeated inputs, seeds and edit order. 0969 can reuse the building walkthrough. Report gaps to 0970 through the hub.

## Outcome

Windows Python 3.14.6 generated 30 cases and 34 meshes. The --self-test command passed solid and void inset checks and five negative controls. The canonical manifest SHA-256 is 7ef45baf9458352e6335a1fe35c75cf6b61340e87c64672fe9da7e6a75efcd7d. See tests/fixtures/ac123/README.md for commands and region semantics. The Hub holds native full and reduced suites, stress, runtime replays, Linux, CI and publication. This task makes no runtime clearance claim.

Before review the independent test-engineer ran py -3 -B tests/fixtures/ac123/test_fixtures.py -v on the 2e7fbd1a worktree with this manifest. All 14 tests passed, including byte parity across two Windows scratch roots, six corrupt inventory refusals, independent ray queries, transition and clearance checks, and the instance 37 edit. Independent review and the local candidate SHA are recorded separately in the Hub handoff for 0933.

Initial review found that a low sill escaped the crown ray. The revised checker measures the moving capsule axis against obstacle triangles in both directions and checks initial containment. A fresh independent tester passed 16/16 with the same command, including +230 mm open tunnel, -320 mm sill and -720 mm enclosed plug. These checks use linear support stations and separate rise and slope policy. They do not exercise player step motion or ramp contact.

A second review demonstrated two landing gaps despite a passing center witness. The revised checker verifies complete support patches for the floor, treads, incline, connector and landings. A connector reduced to 100 by 100 now reports 1,670,000 square mm missing. Scaled notch diagnostics now report 280, 0.28 and 280000 mm at the three design scales.
The fresh support retest passed 19/19 on Windows, including the narrowed connector, stair and ramp, scaled diagnostics and enclosed-route assertion. The test-only floor uses the dimensions required for the shortened enclosed route.
The next review identified a connector translation missed by local surface checks. The verifier now pins case-frame placements and walking stations independently for all three building variants. Translating the connector by 650 mm fails even with its center probe intact.
The final independent assembly retest passed 20/20 on Windows, including the translated landing control on all three variants.
