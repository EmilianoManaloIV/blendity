# 0193: Session actions and authoritative job outcomes

- **Status:** accepted through the approved 0853 plan
- **Date:** 2026-12-20
- **Requirements:** R-01, R-07, U-03

## Context
A toast lives briefly. A command remembered by text can outlive its target. A job leaving the tray may have been cancelled, rejected or superseded before installation.

## Decision
Keep a bounded in-memory history inside the existing Console. Record only fixed descriptions, session-local identity and revision references, typed outcomes and approved action identifiers. Do not duplicate log messages, file paths, names, arbitrary commands, credentials or private payloads. Never persist or transmit this history.

Capture context at origin. Resolve the exact project, scene, target and revision on display and at use, including after deferral. Check the current permission, mode and operation identity. On mismatch expire the action and give a safe next step. A label or a pointer alone is insufficient. Retain ordinary command routing, owner checks and confirmations. Actions are single-use. Unknown remedies are informational only.

The owner reports success only after applying the result. Distinguish cancellation, error and supersession. Tray disappearance alone is an observed end. Keep running-job controls in the tray. Expose earlier outcomes and valid actions in Console.

## Consequences
Remedies may conservatively expire after unrelated edits. Retry from the current controls in that case. New action kinds must define their live prerequisites and bounded safe display text. Test project switches, target replacement, access loss and the interval between display and dispatch. See ADR 0192 and task 0853.
