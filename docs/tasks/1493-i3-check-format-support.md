# 1493: Check format support

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I3 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Check a resolved image against the active receiver and the existing in-memory encoders before I4 or I5 stages a replacement (ADR 0226).

## Scope
- In scope for I3 is the behavior below. Dependencies include C6.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/image/export_support.h, src/image/export_support.cpp and tests/test_export_support.cpp. Hub owns registration and UI wiring. C6 supplies src/core/link_capabilities.h.

## Acceptance criteria
1. Test PNG, JPEG and EXR options against actual encoders and receivers. Warn before losing alpha, HDR range or precision. Declining preserves the prior asset.
2. Preserve existing project data and unaffected behavior. Never write a destination or mutate the input. Refuse missing permissions, invalid options, malformed pixels, data JPEG and unsupported EXR. Require matching loss approval for JPEG, alpha removal, clipping and float quantization. Keep packed alpha mandatory.

## Tests and checks to run
Exercise C6 reports with restricted and capable receivers, round-trip byte formats, check ZIP FLOAT availability in Full and Lite, and verify refusal leaves prior bytes intact. Hub runs export_support, codec and editor checks on the joined revision. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1493-i3-check-format-support.md

## Review repair 2
Hub authorized the export_session and Live Link worker, panel and test changes. Require an explicit decision for each lossy final copy. Retain its immutable source, settings and peer stamp, revalidate on the editor tick and again at delivery, exclude previews from approval, and test acceptance, refusal and supersession with a paired loopback receiver.

The repair adds Link::texture_prompt and texture_answer. Link::Impl::hold_copy retains the worker snapshot, and resume_copy validates the live stamp before retry. pump_transport repeats validation before sending. tests/test_export_session.cpp checks declined, stale and approved jobs and preview isolation. Native execution awaits a Hub slot.

## Trial review follow-up
Hub approved the I3 and I8 sender repair in src/editor/livelink.cpp and tests/test_export_session.cpp. A revision-capable PNG destination must be able to review an explicit float-to-PNG conversion. Decline sends nothing. Acceptance must preserve the negotiated import mode. Automatic float output must still require ZIP FLOAT EXR. Show the current refusal when shared-owner restrictions prevent delivery. Retain the previous copy on refusal and preserve existing JPEG and import-policy checks.

Link::Impl::queue_texture now records restricted routes in the same lane evidence used by Link::texture_results. The worker resolves the final output through export_session::encode. The paired test in tests/test_export_session.cpp covers HDR decline, approved PNG, automatic EXR refusal and a shared map. The revision 3 JPEG results are asserted before advancing to revision 4. C++17 syntax checks passed for both changed translation units. The Hub still needs to execute the paired test.

## Paired worker run follow-up
Hub requested diagnosis of test-jyzj1gv1/groups8.log lines 39–49. Test the preview and final stages separately in tests/test_export_session.cpp. Verify preview dimensions, absence of import directives and matching final revision. Keep final dimensions, mode, result and loss checks. No preview may use loss approval or export-only mode.

## Outcome
Implemented in src/image/export_support.cpp. receiver consumes C6 link127::Report and mirrors the size limits in artist126/imagewire/a126_imagewire.h. check uses artist126::image::inspect and exr_available. encode calls artist126::codec::convert only after the loss decision. Approval lifetime, destination writes and the current session check belong to the caller (ADR 0226).

Clang C++17 syntax-only validation of source and tests passed against the producer C6 header using clang++ -std=c++17 -fsyntax-only -I../C6/src/image src/image/export_support.cpp tests/test_export_support.cpp. Only existing CRT deprecation warnings appeared. py -B tools/dev/changelog.py check passed for 471 fragments. Five cases in run_export_support_tests cover C6 restrictions, PNG and JPEG decode, refusal and changed permissions, HDR versus precision, EXR availability, malformed images and edge limits. Full and Lite executions, connected UI and native bridge behavior remain unverified pending hub registration and resource allocation.
