# 0929: Restore the spring chain menu click test

- **Status:** in review
- **Authorization:** owner authorized this single CI failure and its underlying cause
- **Requirements:** Q-03, Q-04, Q-06
- **PR:** #548 and #549

## Scope and acceptance

Reproduce the round 324 spring chain click failure on Linux, determine why the recorded chain control does not open its menu and correct the cause. Retain actual mouse events and the Soft, None, Ear and Hair state checks, including reinstatement after None. Verify on Linux release, sanitizer and Windows builds. Obtain independent review and keep other reviews paused.

## Outcome

The recorded Ear_Right_1 button spanned y=986 to 1006 in a Linux run where the Rigging panel ended at 978. The interface records the rectangle even when clipped. The previous click missed the list, so all four assertions failed. The existing r509_scroll_to helper sends wheel events and reads the updated rectangle. One scroll moved it to 926 through 946. Both the button and popup item still require mouse clicks. The last check also rejects a chain left ignored.

Independent review found no weakened checks. The complete physics group passed 8,111 checks on full Windows and 317 each on reduced Windows and Linux release. The targeted Linux run failed all four checks before the fix and passed all four afterwards.

The 1.2.1 Linux build passed the four clicks separately. On 1.2.2 the complete reduced Linux physics group also passed all 317 checks with AddressSanitizer and UndefinedBehaviorSanitizer, with leak detection disabled. Hosted verification remains separate.
