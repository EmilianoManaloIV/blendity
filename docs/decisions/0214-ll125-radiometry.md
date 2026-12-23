# 0214: Live Link light and probe conventions

- **Status:** accepted for 1066
- **Date:** 2026-12-22
- **Requirements:** R-05, R-11, Q-03, Q-04, Q-05, Q-06

## Context
Light in src/scene/scene.h carries an intensity scalar. The panel calibration in ADR 0050
and the legacy fields in src/editor/livelink.cpp provide no general SI tag. A probe volume
can also be sent before any irradiance data exists (ADRs 0012, 0116).

## Decision
Use ll125_radiometry.h v1 as a value contract behind negotiated extensions to ADR 0055.
Preserve legacy traffic and receiver-owned overrides. Convert world coordinates once at
the destination. Follow src/core/math.h (+X right, +Y up, +Z forward, left-handed).
Positions and full dimensions are metres. Forward is the outgoing ray, up fixes roll,
right is cross(up, forward). Squared unit lengths and orthogonality tolerate 0.0001.
Remove transform scale from axes and include it in evaluated spans exactly once.
Use valid defaults on inactive fields, since validation checks the whole record.

| Emitter | Physical scalar | Geometry |
|---|---|---|
| Directional | lux perpendicular to ray | constant, ignore range |
| Point | candela or total isotropic lumens | inverse square reference |
| Spot | on-axis candela | full inner and outer degrees, 0 <= inner <= outer, 0 < outer < 180 |
| Rectangle or disc | nits (cd/m²) or total lumens | +Z side only, full local X/Y spans |

Equal cones are hard edged. Spot lumens require a separately documented beam profile.
Area is width times height for rectangles, times π/4 for elliptical discs. Under the
uniform Lambertian model flux is π times area times luminance. Preserve total flux
when that is the supplied quantity. Label unsupported shapes and unit approximations.
Range is positive local-light reach for receiver policy. The ideal reference ignores
renderer cutoffs, cookies, shadows and colour. For intensity I in cd and distance d in
metres use I/d² lux. For isotropic flux divide by 4π first (the full sphere).
At (1,2,3), +Z, 100 cd gives 100 lux at (1,2,4) and 25 lux at (1,2,5).
Reject nonpositive distances, unrepresentable targets (component error above 0.0001 d)
and area estimates. A scalar reference cannot validate a rendered image.

Keep an untagged source Unknown. Only an explicit compatible assumed_unit enables
the reference and marks it approximate. Record the assumption in receiver diagnostics.
Send nonnegative scene-linear sRGB before temperature. Apply the source blackbody tint
once (Light::final_color), 0 disables it and 1000 through 40000 K enable it.
Modes 0/1/2 are realtime/mixed/baked. Shadows 0/1/2 are none/hard/soft, with strength
0 through 1, nonnegative local radius in metres and full sun angle 0 through 90 degrees.
Check direct-light inclusion before combining live and baked contributions (ADR 0183).

Probe influence is an oriented box of full positive spans centred on frame.position.
Bind a nonzero revision to placement and lighting inputs within the owning scene.
None requires zero count and sample revision. It describes configuration only.
Irradiance records or complete reflection captures require positive count, matching
kind and the current revision. The sender and receiver must separately check ownership,
provenance, encoding, payload length and content before use. On mismatch reject the
capture, mark stale and offer native recapture. Never initiate a bake on receipt.

## Consequences
Validation reads fixed-size values without allocation, scene mutation or undo entries.
Receivers can skip unsupported records while keeping authored data. Transport, persistence,
sample decoding and native rendering need separate joined tests.
