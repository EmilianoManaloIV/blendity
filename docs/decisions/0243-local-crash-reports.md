# 0243. Private crash history and context prompts

Accepted for round 1551.

## Context
An editor that dies during a save cannot reliably draw its own report. The Hub may already have exited. Raw logs may contain scene data, machine paths and credentials.

## Decision
A final interactive session owns a unique local record. A separate invocation observes termination and publishes one report with a next-launch marker. Keep clean exits distinct from interrupted sessions. Label ambiguous exits conservatively. Save events describe observed phases only. Never attempt recovery writes from reporting code.

Pass allowlisted events to a bounded history. Keep reports and pins in user preferences, outside scenes. The Hub and editor share a viewer. Capture UI targets by identity and revalidate before copy. Compose locally and require deliberate review for disclosure of names or pixels. No upload, code execution or scene edits.

## Consequences
Missing evidence stays explicit. Readers must withstand interrupted writes, unavailable storage and concurrent editors. A failed monitor can delay reporting until startup. Test isolated process lifetimes and verify the ordinary Save operation in both packages.
